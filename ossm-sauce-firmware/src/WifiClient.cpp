#include <Arduino.h>
#include <WiFi.h>

#include "secrets.h"

#include "LEDStatus.h"
#include "WifiClient.h"

String ssid = WIFI_SSID;
String password = WIFI_PASSWORD;

bool connectToWiFi() {
  WiFi.mode(WIFI_STA);
  setLEDStatus(LEDStatus::LED_CONNECTING);

  Serial.println("");
  Serial.println("-- CONNECTING TO WIFI --");
  Serial.println("--     PLEASE WAIT    --");
  Serial.println("");

  WiFi.begin(ssid.c_str(), password.c_str());

  for (int i = 0; i < 10 && WiFi.status() != WL_CONNECTED; i++) {
    Serial.print(".");
    updateLED();
    delay(1000);
  }

  if (WiFi.status() != WL_CONNECTED) {
    setLEDStatus(LEDStatus::LED_ERROR);
    Serial.println("");
    Serial.println("No WiFi connection.");
    Serial.println(WiFi.status());
    Serial.println("");
    return false;
  }

  setLEDStatus(LEDStatus::LED_CONNECTED);
  Serial.println("");
  Serial.println("");
  Serial.println("-- WiFi connected! --");
  Serial.println("");
  delay(500);
  setLEDStatus(LEDStatus::LED_OFF);

  return true;
}

void printWiFiDetails() {
  Serial.println("WiFi Network:");
  Serial.println("  SSID: " + WiFi.SSID());

  int rssi = WiFi.RSSI();
  Serial.println("  Signal Strength: " + String(rssi) + " dBm");
  if (rssi > -50) {
    Serial.println("    (Excellent signal)");
  } else if (rssi > -60) {
    Serial.println("    (Good signal)");
  } else if (rssi > -70) {
    Serial.println("    (Fair signal)");
  } else {
    Serial.println("    (Weak signal)");
  }

  Serial.println("  IP Address: " + WiFi.localIP().toString());
  Serial.println("  Gateway: " + WiFi.gatewayIP().toString());
  Serial.println("  Subnet Mask: " + WiFi.subnetMask().toString());
  Serial.println("  DNS Server: " + WiFi.dnsIP().toString());
  Serial.println("  MAC Address: " + WiFi.macAddress());
  Serial.println("  Channel: " + String(WiFi.channel()));
  Serial.println("");
}
