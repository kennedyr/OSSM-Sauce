#include <Arduino.h>

#include "secrets.h"
#include "types/defines.h"
#include "types/LEDStatus.h"

#include "Configuration.h"
#include "Homing.h"
#include "LEDStatus.h"
#include "MotorMovement.h"
#include "WebSocketClient.h"
#include "WifiClient.h"

Preferences preferences;

void initializeConfiguration() {
  // Initialize RGB LED first
  initializeLED();

  if (enablePreferences) {
    Serial.println("initialize Preferences");
    preferences.begin("ossm_sauce");

    // Set sensorless homing sensitivity
    powerAvgRangeMultiplier = preferences.getFloat("homing_trigger", POWER_AVG_RANGE_MULTIPLIER);
    ssid = preferences.getString("wifi_ssid", WIFI_SSID);
    password = preferences.getString("wifi_pass", WIFI_PASSWORD);
  }

  Serial.println("");
  Serial.println("=== OSSM Configuration ===");
}

String addDefaultPortIfMissing(String address) {
  if (address.indexOf(':') != -1) {
    return address;  // Port already specified, return as-is
  }

  // Add default port
  return address + ":8008";
}

String getSerialInput(String prompt) {
  Serial.println(prompt);
  while (!Serial.available()) {
    delay(100);
    updateLED();
  }
  String input = Serial.readString();
  input.trim();
  return input;
}


void showConfigMenu() {
  setLEDStatus(LEDStatus::LED_CONFIG_MODE);

  Serial.println("");
  Serial.println("=================================");
  Serial.println("       CONFIGURATION MENU");
  Serial.println("=================================");
  Serial.println("");

  Serial.println("Current Settings:");
  Serial.println("WiFi SSID: " + preferences.getString("wifi_ssid", "Not set"));
  Serial.println("WebSocket Server: " + preferences.getString("ws_server", "Not set"));
  Serial.println("Homing Sensitivity: " + String(powerAvgRangeMultiplier));
  Serial.println("");

  Serial.println("Options:");
  Serial.println("1. Show system information");
  Serial.println("2. Update WebSocket server address");
  Serial.println("3. Update WiFi credentials");
  Serial.println("4. Update sensorless homing sensitivity");
  Serial.println("5. Reverse motor direction");
  Serial.println("6. Reset all settings");
  Serial.println("7. Continue with current settings");
  Serial.println("");
  Serial.println("Enter your choice (1-7):");
}


void handleConfigMenu() {
  if (!enablePreferences) {
    return;
  }

  showConfigMenu();

  while (true) {
    while (!Serial.available()) {
      delay(100);
      updateLED();
    }

    String choice = Serial.readString();
    choice.trim();

    if (choice == "1") {
      // Display system information
      Serial.println("");
      Serial.println("=================================");
      Serial.println("       SYSTEM INFORMATION");
      Serial.println("=================================");
      Serial.println("");

      printWiFiDetails();

      Serial.println("WebSocket Connection:");
      String currentServer = preferences.getString("ws_server", "Not configured");
      Serial.println("  Configured Server: " + currentServer);

      switch (getWebSocketStatus()) {
        case WebSocketStatus::WS_CONNECTED:
          Serial.println("  Status: ✓ Connected");
          setLEDStatus(LEDStatus::LED_CONNECTED);
          break;
        case WebSocketStatus::WS_DISCONNECTED:
          Serial.println("  Status: ✗ Disconnected");
          setLEDStatus(LEDStatus::LED_ERROR);
          break;
        case WebSocketStatus::WS_NOT_INITIALIZED:
          Serial.println("  Status: Not initialized");
          setLEDStatus(LEDStatus::LED_ERROR);
          break;
      }
      Serial.println("");

      Serial.println("System Information:");
      Serial.println("  Uptime: " + String(millis() / 1000) + " seconds");
      Serial.println("  Free Heap: " + String(ESP.getFreeHeap()) + " bytes");
      Serial.println("  Chip Model: " + String(ESP.getChipModel()));
      Serial.println("  CPU Frequency: " + String(ESP.getCpuFreqMHz()) + " MHz");
      Serial.println("");

      delay(2000);
      setLEDStatus(LEDStatus::LED_CONFIG_MODE);

      Serial.println("Press any key to return to menu...");
      while (!Serial.available()) {
        delay(100);
        updateLED();
      }
      Serial.readString(); // Clear the input buffer

    } else if (choice == "2") {
      // Update WebSocket server
      String newServer = getSerialInput("Enter WebSocket server address (IP or hostname, port optional):");

      if (isValidWebSocketAddress(newServer)) {
        Serial.println("Validating address format... ✓");

        String serverWithPort = addDefaultPortIfMissing(newServer);

        if (serverWithPort != newServer) {
          Serial.println("No port specified, using default port 8008");
          Serial.println("Final address: " + serverWithPort);
        } else {
          Serial.println("Address format is valid!");
        }

        preferences.putString("ws_server", serverWithPort);
        Serial.println("WebSocket server address saved!");
        Serial.println("Device will restart to apply new WebSocket settings...");

        setLEDStatus(LEDStatus::LED_CONNECTED);
        delay(1500);

        ESP.restart();
      } else {
        Serial.println("Invalid address format!");
        Serial.println("Examples:");
        Serial.println("  192.168.1.100        (will use port 8008)");
        Serial.println("  192.168.1.100:8080   (custom port)");
        Serial.println("  myserver.local       (will use port 8008)");
        Serial.println("  myserver.local:3000  (custom port)");

        setLEDStatus(LEDStatus::LED_ERROR);
        delay(1000);
      }

    } else if (choice == "3") {
      // Update WiFi credentials
      String newSSID = getSerialInput("Enter WiFi SSID:");
      String newPassword = getSerialInput("Enter WiFi password:");

      preferences.putString("wifi_ssid", newSSID);
      preferences.putString("wifi_pass", newPassword);
      Serial.println("WiFi credentials updated! Device will restart to apply changes.");
      delay(2000);
      ESP.restart();

    } else if (choice == "4") {
      // Update sensorless homing sensitivity
      Serial.println("");
      Serial.println("Current homing sensitivity: " + String(powerAvgRangeMultiplier));
      Serial.println("Higher values = less sensitive (default: 1.5)");
      Serial.println("Lower values = more sensitive");
      Serial.println("Recommended range: 1.0 - 2.0");
      Serial.println("SETTING THIS VALUE HIGHER THAN NECESSARY CAN DAMAGE YOUR OSSM");
      Serial.println("");

      String newSensitivity = getSerialInput("Enter new sensitivity value:");
      float sensitivityValue = newSensitivity.toFloat();

      if (sensitivityValue >= 0.1 && sensitivityValue <= 10.0) {
        powerAvgRangeMultiplier = sensitivityValue;
        preferences.putFloat("homing_trigger", powerAvgRangeMultiplier);

        Serial.println("Homing sensitivity updated to: " + String(powerAvgRangeMultiplier));
        Serial.println("Changes will take effect on next homing cycle.");

        setLEDStatus(LEDStatus::LED_CONNECTED);
        delay(1500);
      } else {
        Serial.println("Invalid sensitivity value! Please enter a value between 0.1 and 10.0");
        setLEDStatus(LEDStatus::LED_ERROR);
        delay(1000);
      }

    } else if (choice == "5") {
      // Reverse motor direction
      bool motorDirectionReversed = preferences.getBool("motor_reversed", false);
      Serial.println("");
      Serial.println("Current motor direction: " + String(motorDirectionReversed ? "Reversed" : "Normal"));
      Serial.println("");
      Serial.println("Options:");
      Serial.println("1. Normal direction");
      Serial.println("2. Reversed direction");
      Serial.println("3. Cancel");
      Serial.println("");

      String directionChoice = getSerialInput("Enter your choice (1-3):");

      if (directionChoice == "1") {
        preferences.putBool("motor_reversed", false);
        Serial.println("Motor direction set to: Normal");
        Serial.println("Changes will take effect during next homing cycle.");

        setLEDStatus(LEDStatus::LED_CONNECTED);
        delay(1500);

      } else if (directionChoice == "2") {
        preferences.putBool("motor_reversed", true);
        Serial.println("Motor direction set to: Reversed");
        Serial.println("Changes will take effect during next homing cycle.");

        setLEDStatus(LEDStatus::LED_CONNECTED);
        delay(1500);

      } else if (directionChoice == "3") {
        Serial.println("Motor direction unchanged.");

      } else {
        Serial.println("Invalid choice! Motor direction unchanged.");
        setLEDStatus(LEDStatus::LED_ERROR);
        delay(1000);
      }

    } else if (choice == "6") {
      // Reset all settings
      Serial.println("Are you sure you want to reset ALL settings? (y/n)");
      String confirm = getSerialInput("");
      confirm.toLowerCase();
      if (confirm == "y") {
        preferences.clear();
        Serial.println("All settings cleared! Device will restart.");
        delay(2000);
        ESP.restart();
      }

    } else if (choice == "7") {
      // Continue with current settings
      Serial.println("Continuing with current settings...");
      break;

    } else {
      Serial.println("Invalid choice! Please enter 1-6.");
      continue;
    }

    showConfigMenu();  // Show menu again after most operations
  }

  setLEDStatus(LEDStatus::LED_OFF);
}


bool checkForConfigMode() {
  if (FAST_BOOT) {
    Serial.println("Skipping config mode...");
    return false;
  }

  setLEDStatus(LEDStatus::LED_WAITING_CONFIG);

  Serial.println("");
  Serial.println("Press 'c' within 5 seconds to enter configuration mode...");

  auto startTime = millis();
  while (millis() - startTime < CONFIG_TIMEOUT_MS) {
    updateLED();

    if (Serial.available()) {
      String input = Serial.readString();
      input.trim();
      input.toLowerCase();

      if (input == "c") {
        handleConfigMenu();
        return true;
      }
    }
    delay(50);
  }

  setLEDStatus(LEDStatus::LED_OFF);
  Serial.println("Continuing with startup...");
  return false;
}
