#pragma once

#include <Arduino.h>
#include "esp_websocket_client.h"

#include "types/WebSocketStatus.h"
#include "types/CommandType.h"

extern String websocketAddress;

WebSocketStatus getWebSocketStatus();
bool connectToWebSocketServer(esp_event_handler_t websocket_event_handler);
bool isValidWebSocketAddress(String address);

void sendResponse(CommandType responseCommand);
void sendTextResponse(const char* message, int messageSize);