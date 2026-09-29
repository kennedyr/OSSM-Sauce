#pragma once

#include <Preferences.h>
#include "types/LEDStatus.h"

#define CONFIG_TIMEOUT_MS 5000

// Global variables
const bool enablePreferences = false;
extern Preferences preferences;

// Configuration and connection functions
void initializeConfiguration();
bool checkForConfigMode();

// Configuration menu functions
void handleConfigMenu();
