#!/usr/bin/env python3
"""Stand-in for the lights' web server, for working on web/index.html without a board.

    python3 tools/mock_server.py [--port 8080]

then open http://localhost:8080 (or this computer's address from a phone on the same
Wi-Fi). It serves the page exactly as the firmware does (built by tools/embed_web.py,
with the QR library inline) and answers the same API as src/web/WebApi.cpp, keeping
state in memory. Edits to web/ show up on reload. POST /api/update applies the same
checks as the firmware to an uploaded file, then pretends to restart (no answers for 3 s).
Apple/Google Home pairing is simulated; POST /__pair (field app) pretends an app paired.
The strip setup (LEDs in use, bass end) follows the firmware's rules. GET /__requests lists the requests received (used by the
browser tests).
"""
import argparse
import json
import re
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import parse_qs, urlparse

sys.path.insert(0, str(Path(__file__).resolve().parent))
from embed_web import build_page  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
MARKER = re.search(r'kText\[\] = "([^"]+)"',
                   (ROOT / "firmware/SpectrumAnalyzer/src/update/FirmwareMarker.h").read_text()).group(1).encode()
UPDATE_MAX_BYTES = 0x330000   # app slot of the "Matter 8MB with spiffs" scheme
WHICH = ("Choose SpectrumAnalyzer.ino.esp32s3.bin from the sketch folder (Sketch > Export Compiled "
         "Binary in the Arduino IDE).")
MODES = ["spectrum-snappy", "spectrum-smooth", "solid", "gradient", "rainbow", "twinkle", "scanner"]
NAME_MAX_BYTES = 24


def tidy_name(name, slot):
    """Same rules as tidyPresetName in the firmware."""
    name = "".join(c for c in (name or "") if ord(c) >= 0x20 and ord(c) != 0x7F)
    out = ""
    for c in name:
        if len((out + c).encode("utf-8")) > NAME_MAX_BYTES:
            break
        out += c
    out = out.strip(" ")
    return out or f"Preset {slot + 1}"


class Lights:
    def __init__(self):
        self.lock = threading.Lock()
        self.revision = 1
        self.s = dict(on=True, mode="spectrum-smooth", brightness=64, colourA="#FFA03C",
                      colourB="#2850FF", spectrumColour="rainbow", rainbowShift="all",
                      rainbowSeconds=60, scannerTenths=30, scannerMotion="swing", scannerMusic=False)
        self.presets = [None] * 8
        self.names = [f"Preset {i + 1}" for i in range(8)]
        self.started = time.time()
        self.learning_until = 0
        self.version = "mock"
        self.down_until = 0
        self.uploads = 0
        self.homes = []
        # Kept by "Reset settings" (which re-runs __init__), as in the firmware.
        self.strip = getattr(self, "strip", None) or dict(ledCount=150, bassEnd="left")
        self.running_leds = getattr(self, "running_leds", 150)
        self.colour = getattr(self, "colour", None) or dict(red=100, green=100, blue=100)
        self.pairing_until = time.time() + 900   # unpaired at start: pairing open
        self.home_paused = False
        self.startup_problem = ""
        self.power_dips = {"count": 0, "thisStart": False}
        self.requests = []

    def state(self):
        presets = []
        for i in range(8):
            p = {"slot": i + 1, "name": self.names[i], "used": self.presets[i] is not None}
            if self.presets[i]:
                p.update({k: self.presets[i][k] for k in ("mode", "colourA", "colourB", "spectrumColour")})
            presets.append(p)
        return {
            "revision": self.revision, **self.s, "modes": MODES, "presets": presets,
            "strip": {**self.strip, "runningLedCount": self.running_leds, "minLeds": 1, "maxLeds": 150},
            "colourCorrection": {**self.colour, "min": 20, "max": 100},
            "status": {
                "version": self.version, "uptime": int(time.time() - self.started),
                "wifi": {"connected": True, "ssid": "Home Wi-Fi", "rssi": -58, "ip": "192.168.3.234",
                         "url": "http://192.168.3.234/", "localUrl": "http://spectrum.local/"},
                "audio": {"ok": True, "silent": False, "learningNoise": time.time() < self.learning_until,
                          "loadPercent": round(43 * self.running_leds / 150)},
                "memory": {"free": 76000, "lowest": 70000},
                "startupProblem": self.startup_problem,
                "powerDips": self.power_dips,
                "update": {"maxBytes": UPDATE_MAX_BYTES, "onTrial": False, "lastUndone": False},
                "smartHome": self.smart_home(),
            },
        }

    def apply_state(self, f):
        nxt = dict(self.s)
        if "on" in f:
            if f["on"] not in ("1", "0", "true", "false"):
                return "'on' must be 1 or 0"
            nxt["on"] = f["on"] in ("1", "true")
        if "mode" in f:
            if f["mode"] not in MODES:
                return f"unknown mode '{f['mode']}'"
            nxt["mode"] = f["mode"]
        if "brightness" in f:
            if not re.fullmatch(r"\d+", f["brightness"]) or int(f["brightness"]) > 255:
                return "'brightness' must be 0-255"
            nxt["brightness"] = int(f["brightness"])
        for k in ("colourA", "colourB"):
            if k in f:
                if not re.fullmatch(r"#?[0-9a-fA-F]{6}", f[k]):
                    return f"'{k}' must be #RRGGBB"
                nxt[k] = "#" + f[k].lstrip("#").upper()
        if "rainbowShift" in f:
            if f["rainbowShift"] not in ("all", "sweep"):
                return "'rainbowShift' must be all or sweep"
            nxt["rainbowShift"] = f["rainbowShift"]
        if "rainbowSeconds" in f:
            if not re.fullmatch(r"\d+", f["rainbowSeconds"]) or not 5 <= int(f["rainbowSeconds"]) <= 300:
                return "'rainbowSeconds' must be 5-300"
            nxt["rainbowSeconds"] = int(f["rainbowSeconds"])
        if "scannerTenths" in f:
            if not re.fullmatch(r"\d+", f["scannerTenths"]) or not 10 <= int(f["scannerTenths"]) <= 100:
                return "'scannerTenths' must be 10-100"
            nxt["scannerTenths"] = int(f["scannerTenths"])
        if "scannerMotion" in f:
            if f["scannerMotion"] not in ("bounce", "swing"):
                return "'scannerMotion' must be bounce or swing"
            nxt["scannerMotion"] = f["scannerMotion"]
        if "scannerMusic" in f:
            if f["scannerMusic"] not in ("1", "0", "true", "false"):
                return "'scannerMusic' must be 1 or 0"
            nxt["scannerMusic"] = f["scannerMusic"] in ("1", "true")
        if "spectrumColour" in f:
            if f["spectrumColour"] not in ("rainbow", "fixed"):
                return "'spectrumColour' must be rainbow or fixed"
            nxt["spectrumColour"] = f["spectrumColour"]
        if nxt != self.s:
            self.s = nxt
            self.revision += 1
        return ""

    def preset(self, action, f):
        slot = f.get("slot", "")
        if not re.fullmatch(r"[1-8]", slot):
            return "'slot' must be 1-8"
        i = int(slot) - 1
        if action == "save":
            self.presets[i] = dict(self.s)
            if "name" in f:
                self.names[i] = tidy_name(f["name"], i)
        elif action == "recall":
            if not self.presets[i]:
                return "that preset is empty"
            on = self.s["on"]
            self.s = dict(self.presets[i], on=on)
        elif action == "rename":
            if "name" not in f:
                return "'name' is required"
            if not self.presets[i]:
                return "that preset is empty"
            self.names[i] = tidy_name(f["name"], i)
        elif action == "delete":
            self.presets[i] = None
            self.names[i] = f"Preset {i + 1}"
        else:
            return f"unknown preset action '{action}'"
        self.revision += 1
        return ""

    def update(self, data):
        """Same checks and messages as UpdateSession (firmware)."""
        self.uploads += 1
        if len(data) > UPDATE_MAX_BYTES:
            return ("That file is too big to be a firmware update (the .merged.bin is the whole "
                    "flash). " + WHICH)
        if not data:
            return "The file was empty."
        if data[0] != 0xE9:
            return "That isn't a firmware file. " + WHICH
        if MARKER not in data:
            return ("That isn't firmware for these lights: it's from another sketch, or it's another "
                    "of the exported files. " + WHICH)
        # "Restart" into the new version: silent for 3 s, uptime starts over.
        self.version = "mock-%d" % self.uploads
        self.down_until = time.time() + 3
        self.started = self.down_until
        return ""

    def apply_strip(self, f):
        """Same rules as web_api::applyStrip / StripSetup::validate (firmware)."""
        nxt = dict(self.strip)
        if "ledCount" in f:
            if not re.fullmatch(r"\d{1,4}", f["ledCount"]) or not 1 <= int(f["ledCount"]) <= 150:
                return "The number of LEDs must be 1 to 150."
            nxt["ledCount"] = int(f["ledCount"])
        if "bassEnd" in f:
            if f["bassEnd"] not in ("left", "right"):
                return "'bassEnd' must be left or right"
            nxt["bassEnd"] = f["bassEnd"]
        restart = nxt["ledCount"] != self.running_leds
        self.strip = nxt
        self.revision += 1
        if restart:   # "restart": silent for 3 s, then running the new length
            self.running_leds = nxt["ledCount"]
            self.down_until = time.time() + 3
            self.started = self.down_until
        return ""

    def apply_colour(self, f):
        """Same rules as web_api::applyColourCorrection (firmware)."""
        nxt = dict(self.colour)
        for ch in ("red", "green", "blue"):
            if ch in f:
                if not re.fullmatch(r"\d{1,3}", f[ch]) or not 20 <= int(f[ch]) <= 100:
                    return f"'{ch}' must be 20-100"
                nxt[ch] = int(f[ch])
        self.colour = nxt
        self.revision += 1
        return ""

    def smart_home(self):
        open_ = time.time() < self.pairing_until
        if self.home_paused:
            return {"started": False, "paused": True, "homes": [], "pairingOpen": False, "code": "", "qr": ""}
        return {"started": True, "paused": False, "homes": list(self.homes), "pairingOpen": open_,
                "code": "34970112332" if open_ else "", "qr": "MT:Y.K9042C00KA0648G00" if open_ else ""}

    def action(self, name):
        if name == "home-resume":   # "restart": silent for 3 s, Home back on
            self.home_paused = False
            self.down_until = time.time() + 3
            self.started = self.down_until
        elif name == "home-pair":
            self.pairing_until = time.time() + 900
        elif name == "home-unpair":
            self.homes = []
            self.pairing_until = time.time() + 900
        elif name == "learn-noise":
            self.learning_until = time.time() + 10
        elif name == "forget-wifi":
            pass
        elif name == "reset-settings":
            self.__init__()
        else:
            return f"unknown action '{name}'"
        self.revision += 1
        return ""


LIGHTS = Lights()


def multipart_file(content_type, body, field):
    """The bytes of the named file field in a multipart/form-data body, or None."""
    m = re.search(r'boundary="?([^";]+)"?', content_type)
    if not m:
        return None
    for part in body.split(b"--" + m.group(1).encode()):
        head, sep, rest = part.partition(b"\r\n\r\n")
        if sep and f'name="{field}"'.encode() in head:
            return rest[:-2] if rest.endswith(b"\r\n") else rest
    return None


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def send(self, code, body, ctype="application/json"):
        data = body.encode("utf-8") if isinstance(body, str) else body
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(data)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        self.wfile.write(data)

    def restarting(self):
        """While 'restarting', drop the connection without answering, like the board."""
        if time.time() < LIGHTS.down_until:
            self.close_connection = True
            return True
        return False

    def do_GET(self):
        path = urlparse(self.path).path
        if self.restarting():
            return
        with LIGHTS.lock:
            LIGHTS.requests.append({"method": "GET", "path": path, "t": time.time()})
            if path == "/api/state":
                return self.send(200, json.dumps(LIGHTS.state()))
            if path == "/__requests":
                return self.send(200, json.dumps(LIGHTS.requests))
        if path in ("/", "/index.html"):
            return self.send(200, build_page(), "text/html; charset=utf-8")
        self.send(404, json.dumps({"error": "not found"}))

    def do_POST(self):
        path = urlparse(self.path).path
        length = int(self.headers.get("Content-Length", 0))
        if self.restarting():
            return
        if path == "/api/update":
            body = self.rfile.read(length)
            data = multipart_file(self.headers.get("Content-Type", ""), body, "firmware")
            with LIGHTS.lock:
                LIGHTS.requests.append({"method": "POST", "path": path, "fields": {}, "bytes": len(body),
                                        "t": time.time()})
                if data is None:
                    return self.send(400, json.dumps({"error": "No file was sent."}))
                err = LIGHTS.update(data)
                if err:
                    return self.send(400, json.dumps({"error": err}))
                return self.send(200, json.dumps(LIGHTS.state()))
        fields = {k: v[0] for k, v in parse_qs(self.rfile.read(length).decode("utf-8"),
                                               keep_blank_values=True).items()}
        with LIGHTS.lock:
            LIGHTS.requests.append({"method": "POST", "path": path, "fields": fields, "t": time.time()})
            if path == "/__startup-problem":   # test hook: the previous start-up didn't finish
                LIGHTS.startup_problem = fields.get("text", "")
                LIGHTS.revision += 1
                err = ""
            elif path == "/__power-dips":   # test hook: restarts from power dips
                LIGHTS.power_dips = {"count": int(fields.get("count", "0")),
                                     "thisStart": fields.get("thisStart") == "1"}
                LIGHTS.revision += 1
                err = ""
            elif path == "/__home-paused":   # test hook: the crash guard paused Home
                LIGHTS.home_paused = True
                LIGHTS.revision += 1
                err = ""
            elif path == "/__pair":   # test hook: an app paired, which closes pairing
                LIGHTS.homes.append(fields.get("app", "Apple Home"))
                LIGHTS.pairing_until = 0
                LIGHTS.revision += 1
                err = ""
            elif path == "/api/state":
                err = LIGHTS.apply_state(fields)
            elif path == "/api/strip":
                err = LIGHTS.apply_strip(fields)
            elif path == "/api/colour":
                err = LIGHTS.apply_colour(fields)
            elif path.startswith("/api/preset/"):
                err = LIGHTS.preset(path.rsplit("/", 1)[1], fields)
            elif path.startswith("/api/action/"):
                err = LIGHTS.action(path.rsplit("/", 1)[1])
            else:
                err = "not found"
            if err:
                return self.send(400, json.dumps({"error": err}))
            return self.send(200, json.dumps(LIGHTS.state()))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--port", type=int, default=8080)
    args = parser.parse_args()
    server = ThreadingHTTPServer(("0.0.0.0", args.port), Handler)
    print(f"Mock lights at http://localhost:{args.port}  (Ctrl+C to stop)")
    server.serve_forever()


if __name__ == "__main__":
    main()
