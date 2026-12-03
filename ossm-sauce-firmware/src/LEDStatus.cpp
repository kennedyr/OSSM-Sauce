#include <Arduino.h>
#include <FastLED.h>

#include "types/defines.h"

#include "LEDStatus.h"

namespace {
  const CRGB COLOR_OFF = CRGB::Black;
  const CRGB COLOR_WAITING = CRGB::Blue;      // Waiting for config input
  const CRGB COLOR_CONFIG = CRGB::Purple;     // In configuration mode
  const CRGB COLOR_CONNECTING = CRGB::Orange; // Connecting to WiFi/WebSocket
  const CRGB COLOR_CONNECTED = CRGB::Green;   // Successfully connected
  const CRGB COLOR_ERROR = CRGB::Red;         // Error/connection failed

  CRGB leds[NUM_LEDS];
  unsigned long lastLEDUpdate = 0;
  byte breatheValue = 0;
  bool breatheDirection = true;
  // 0-255, adjust as needed
  byte ledBrightness = LED_BRIGHTNESS;
  // LED status tracking
  LEDStatus currentLEDStatus = LED_OFF;

  CRGB getLEDColor() {
    return leds[0];
  }

  void setLEDColor(CRGB color) {
    if (leds[0] != color) {
      leds[0] = color;
      FastLED.show();
    }
  }

  void resetBreatheValues() {
    breatheValue = 0;
    breatheDirection = true;
  }

  // Breathing effect
  byte updateBreatheValue(int breatheMs = 20) {
    unsigned long now = millis();
    auto elapsed = now - lastLEDUpdate;
    // Update every 20ms for smooth breathing
    if (elapsed >= breatheMs) {
      if (breatheDirection) {
        breatheValue += 2;
        if (breatheValue >= 255) {
          breatheValue = 255;
          breatheDirection = false;
        }
      } else {
        breatheValue -= 2;
        // Don't go completely dark
        if (breatheValue <= 30) {
          breatheValue = 30;
          breatheDirection = true;
        }
      }
      lastLEDUpdate = now;
    }
    return breatheValue;
  }

  // Quick green flash sequence then off
  void flashSequence(CRGB color, int flashMs = 200) {
    unsigned long now = millis();
    auto elapsed = now - lastLEDUpdate;
    if (elapsed < flashMs) {
      setLEDColor(COLOR_CONNECTED);
    } else if (elapsed < 2 * flashMs) {
      setLEDColor(COLOR_OFF);
    } else if (elapsed < 3 * flashMs) {
      setLEDColor(COLOR_CONNECTED);
    } else if (elapsed < 10 * flashMs) {
      setLEDColor(COLOR_OFF);
    } else {
      // Reset for next cycle
      lastLEDUpdate = now;
    }
  }

  void flashing(CRGB color, int flashMs = 300) {
    unsigned long now = millis();
    auto elapsed = now - lastLEDUpdate;
    if (elapsed >= flashMs) {
      bool isOn = getLEDColor() == color;
      setLEDColor(isOn ? COLOR_OFF : color);
      lastLEDUpdate = now;
    }
  }

  void updateLEDTask() {
    switch (currentLEDStatus) {
    case LEDStatus::LED_OFF:
      setLEDColor(COLOR_OFF);
      break;

    case LEDStatus::LED_WAITING_CONFIG:
      updateBreatheValue();
      setLEDColor(CRGB(0, 0, breatheValue));
      break;

    case LEDStatus::LED_CONFIG_MODE:
      flashing(COLOR_CONFIG, 500);
      break;

    case LEDStatus::LED_CONNECTING:
      setLEDColor(COLOR_CONNECTING);
      break;

    case LEDStatus::LED_CONNECTED:
      flashSequence(COLOR_CONNECTED);

    case LEDStatus::LED_ERROR:
      flashing(COLOR_ERROR);
      break;
    }
  }
}

void initializeLED() {
  Serial.println("initialize LED");
  FastLED.addLeds<LED_TYPE, LED_PIN, COLOR_ORDER>(leds, NUM_LEDS);
  FastLED.setBrightness(ledBrightness);
  setLEDColor(COLOR_OFF);
}

void updateLED() {
  updateLEDTask();
}

void setLEDStatus(LEDStatus status) {
  if (currentLEDStatus != status) {
    currentLEDStatus = status;
    // Reset timing for new status
    lastLEDUpdate = millis();
    resetBreatheValues();
  }
}
