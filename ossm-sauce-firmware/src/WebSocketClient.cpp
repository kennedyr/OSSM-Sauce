#include "LEDStatus.h"
#include "WebsocketClient.h"
#include "secrets.h"

// Global variables
esp_websocket_client_handle_t wsClient;
String websocketAddress = WS_SERVER;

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

  esp_websocket_client_start(wsClient);
  esp_websocket_register_events(wsClient, WEBSOCKET_EVENT_ANY, websocket_event_handler, (void*)wsClient);

  // Wait for connection with LED feedback
  int attempts = 50;  // 5 seconds
  while (attempts > 0 && !esp_websocket_client_is_connected(wsClient)) {
    delay(100);
    updateLED();
    attempts--;
  }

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
