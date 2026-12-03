#include <Arduino.h>
#include "esp_websocket_client.h"

#include "secrets.h"
#include "types/Response.h"

#include "LEDStatus.h"
#include "WebsocketClient.h"

String websocketAddress = WS_SERVER;

esp_websocket_client_handle_t wsClient;

WebSocketStatus getWebSocketStatus() {
  if (wsClient != nullptr && esp_websocket_client_is_connected(wsClient)) {
    return WS_CONNECTED;
  }
  if (wsClient != nullptr) {
    return WS_DISCONNECTED;
  }

  return WS_NOT_INITIALIZED;
}

bool isValidWebSocketAddress(String address) {
  // Check if port is provided
  int colonIndex = address.indexOf(':');

  // No port specified - add default port later
  if (colonIndex == -1) {
    address.trim();
    return address.length() > 0;
  }

  // Port specified - validate format
  if (colonIndex == 0 || colonIndex == address.length() - 1) {
    return false;  // Invalid format like ":port" or "host:"
  }

  String host = address.substring(0, colonIndex);
  String portStr = address.substring(colonIndex + 1);

  // Check if port is numeric and within registered range
  int port = portStr.toInt();
  if (port < 1024 || port > 49151) {
    Serial.println("Invalid port number!");
    Serial.println("Port must be within range (1024 - 49151)");
    return false;
  }

  // Basic host validation
  if (host.length() == 0) {
    return false;
  }

  return true;
}

bool connectToWebSocketServer(esp_event_handler_t websocket_event_handler) {
  setLEDStatus(LEDStatus::LED_CONNECTING);
  Serial.println("Connecting to: " + websocketAddress);

  esp_websocket_client_config_t wsConfig = { .uri = websocketAddress.c_str() };
  wsClient = esp_websocket_client_init(&wsConfig);

  if (wsClient) {
    Serial.println("WebSocket client initialized");
  } else {
    Serial.println("Failed to initialize WebSocket client");
    setLEDStatus(LEDStatus::LED_ERROR);
    return false;
  }

  Serial.println("");
  Serial.println("-- CONNECTING TO WEBSOCKET --");
  Serial.println("--       PLEASE WAIT       --");

  esp_websocket_client_start(wsClient);
  esp_websocket_register_events(wsClient, WEBSOCKET_EVENT_ANY, websocket_event_handler, (void*)wsClient);

  // Wait for connection with LED feedback
  int attempts = 50;  // 5 seconds
  while (attempts > 0 && !esp_websocket_client_is_connected(wsClient)) {
    Serial.print(".");
    updateLED();
    delay(100);
    attempts--;
  }
  Serial.println("");

  if (esp_websocket_client_is_connected(wsClient)) {
    Serial.println("WebSocket client connected successfully");
    setLEDStatus(LEDStatus::LED_CONNECTED);
    esp_websocket_client_send_text(wsClient, "Hello WebSocket", strlen("Hello WebSocket"), portMAX_DELAY);
    return true;
  }

  Serial.println("Failed to connect to WebSocket server");
  setLEDStatus(LEDStatus::LED_ERROR);
  return false;
}

void sendResponse(CommandType responseCommand) {
  Response responseMessage;
  int messageSize = sizeof(responseMessage);
  responseMessage.responseType = responseCommand;
  char message[messageSize];
  memcpy(message, (char*)&responseMessage, messageSize);
  esp_websocket_client_send_bin(wsClient, message, messageSize, portMAX_DELAY);
}

void sendTextResponse(const char* message, int messageSize) {
  esp_websocket_client_send_text(wsClient, message, messageSize, portMAX_DELAY);
}