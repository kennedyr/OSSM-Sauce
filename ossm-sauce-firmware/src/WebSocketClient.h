#pragma once

#include <Arduino.h>
#include "esp_websocket_client.h"
#include "types/WebSocketStatus.h"

extern String websocketAddress;
extern esp_websocket_client_handle_t wsClient;

WebSocketStatus getWebSocketStatus();
bool connectToWebSocketServer(esp_event_handler_t websocket_event_handler);
bool isValidWebSocketAddress(String address);
