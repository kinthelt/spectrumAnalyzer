// Sends one all-dark frame to the strip, first thing at start-up, before Wi-Fi.
//
// The LEDs keep showing their last frame through an ESP32 reset. After a reset
// from a power dip (or a crash, watchdog or update), the strip can still be
// lit and drawing amps when Wi-Fi starts, and Wi-Fi's start-up current then
// dips the supply again: a reset loop that only switching off at the plug
// ended. Starting dark, as after a power-up, breaks it.
//
// Uses the core's RMT functions on the LED pin, then releases them, well
// before FastLED takes the pin over when the lights start.
#pragma once

// Returns false if the frame couldn't be sent (the reason is logged).
bool blankStrip(int pin, int ledCount);
