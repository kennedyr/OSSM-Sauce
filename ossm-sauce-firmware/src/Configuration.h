#pragma once

#include <WiFi.h>
#include <Preferences.h>
#include <FastLED.h>
#include "esp_websocket_client.h"
#include "types/LEDStatus.h"

#define CONFIG_TIMEOUT_MS 5000

// Global variables
extern esp_websocket_client_config_t wsConfig;
extern esp_websocket_client_handle_t wsClient;
const bool enablePreferences = false;
extern Preferences preferences;

// Configuration and connection functions
void initializeConfiguration();
bool checkForConfigMode();
void connectToWiFi();
void connectToWebSocketServer();

// Configuration menu functions
void handleConfigMenu();
bool isValidWebSocketAddress(String address);
