#include <Arduino.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "MotorMovement.h"
#include "Configuration.h"
#include "Homing.h"
#include "types/CommandType.h"
#include "types/Response.h"
#include "types/RangeType.h"
#include "LEDStatus.h"
#include "WifiClient.h"

unsigned long playStartTime;
unsigned long playTimeMs;

StrokeCommand activeMove;

StrokeCommand loopPush;
StrokeCommand loopPull;

QueueHandle_t moveQueue;
const char moveQueueSize = 50;
bool moveQueueIsEmpty = true;

int previousTargetPosition;

StrokeCommand smoothMoveCommand;
unsigned long smoothMoveStartTime;
bool smoothMoveActive = false;

void startNextMove() {
  // deactivate previous move
  activeMove.active = false;
  short lastTargetDepth = activeMove.depth;
  // get next move
  if (!xQueueReceive(moveQueue, &activeMove, (TickType_t)10)) {
    Serial.println("ERROR: Queue empty.");
    return;
  }

  // start of next path
  if (activeMove.endTimeMs == 0 && uxQueueSpacesAvailable(moveQueue) < moveQueueSize) {
    playTimeMs = 0;
    playStartTime = millis();
  } else if (activeMove.endTimeMs == 0 || activeMove.depth == lastTargetDepth) {
    return;
  }

  // if activeMove has already expired, recurse
  if (playTimeMs >= activeMove.endTimeMs) {
    Serial.println("WARN: Queued move already expired.");
    startNextMove();
  }

  short constrainedPosition = constrain(activeMove.depth, 0, 10000);
  activeMove.targetPosition = map(constrainedPosition, 0, 10000, rangeLimitUserMin, rangeLimitUserMax);
  activeMove.playTimeStartedMs = playTimeMs;
  u32_t durationMs = activeMove.endTimeMs - activeMove.playTimeStartedMs;
  activeMove.durationReciprocal = 1.0 / durationMs;
  activeMove.baseSpeedHz = getMoveBaseSpeedHz(activeMove, durationMs);
  activeMove.active = true;
}


void sendResponse(CommandType responseCommand) {
  Response responseMessage;
  int messageSize = sizeof(responseMessage);
  responseMessage.responseType = responseCommand;
  char message[messageSize];
  memcpy(message, (char*)&responseMessage, messageSize);
  esp_websocket_client_send_bin(wsClient, message, messageSize, portMAX_DELAY);
}

void sendTextResponse(char* message, int messageSize) {
  esp_websocket_client_send_text(wsClient, message, messageSize, portMAX_DELAY);
}


void parseBinaryMessage(esp_websocket_event_data_t* data) {
  byte* message = (byte*)data->data_ptr;
  size_t messageLength = data->data_len;

  if (movementMode == MovementMode::MODE_HOMING)
    return;

  auto now = millis();
  CommandType commandType = static_cast<CommandType>(message[0]);
  switch (commandType) {
    case CommandType::RESPONSE:
      break;

    case CommandType::MOVE: {
      if (messageLength != 10)
        break;

      if (!xQueueSend(moveQueue, &(message[1]), (TickType_t)10)) {
        Serial.println("ERROR: Failed to add move command to queue. Is queue full?");
        break;
      }

      if (moveQueueIsEmpty) {
        startNextMove();
      }
      moveQueueIsEmpty = false;
      break;
    }

    case CommandType::LOOP: {
      if (messageLength != 19)
        break;

      memcpy(&loopPush, message + 1, 9);
      memcpy(&loopPull, message + 10, 9);

      if (loopPush.endTimeMs != 0) {
        short constrainedPosition = constrain(loopPush.depth, 0, 10000);
        //loopPush.targetPosition = map(constrainedPosition, 0, 10000, rangeLimitUserMin, rangeLimitUserMax);
        loopPush.targetPosition = rangeLimitUserMax;
        loopPush.durationReciprocal = 1.0 / loopPush.endTimeMs;
        loopPush.baseSpeedHz = getMoveBaseSpeedHz(loopPush, loopPush.endTimeMs, true);
      }
      if (loopPull.endTimeMs != 0) {
        short constrainedPosition = constrain(loopPull.depth, 0, 10000);
        //loopPull.targetPosition = map(constrainedPosition, 0, 10000, rangeLimitUserMin, rangeLimitUserMax);
        loopPull.targetPosition = rangeLimitUserMin;
        loopPull.durationReciprocal = 1.0 / loopPull.endTimeMs;
        loopPull.baseSpeedHz = getMoveBaseSpeedHz(loopPull, loopPull.endTimeMs, true);
      }
      movementMode = MovementMode::MODE_LOOP;
      break;
    }

    case CommandType::POSITION: {
      // if (movementMode != MovementMode::MODE_POSITION)
        // break;
      u32_t inputPosition;
      memcpy(&inputPosition, message + 1, 4);
      int constrainedPosition = constrain(inputPosition, 0, 10000);
      int targetPosition = map(constrainedPosition, 0, 10000, rangeLimitUserMin, rangeLimitUserMax);
      int positionDelta = targetPosition - previousTargetPosition;
      int currentPosition = stepper->getCurrentPosition();
      bool lockedMin = targetPosition < currentPosition && positionDelta > 0;
      bool lockedMax = targetPosition > currentPosition && positionDelta < 0;
      previousTargetPosition = targetPosition;
      if (lockedMin || lockedMax)
        break;
      u32_t speed = abs(positionDelta) * 50;
      stepper->setSpeedInHz(min(speed, globalSpeedLimitHz));
      stepper->moveTo(targetPosition);
      processSafeAccel();
      break;
    }

    case CommandType::VIBRATE: {
      if (messageLength != 13)
        break;
      memcpy(&vibration, message + 1, 12);

      int constrainedPosition = constrain(vibration.position, 0, 10000);
      vibration.origin = map(constrainedPosition, 0, 10000, rangeLimitUserMin, rangeLimitUserMax);
      uint32_t totalRange = abs(rangeLimitUserMax - rangeLimitUserMin);
      uint32_t vibrationRange = vibration.rangePercent * 0.01 * totalRange;
      long vibrationEndpoint = vibration.origin + vibrationRange;
      vibration.crest = constrain(vibrationEndpoint, rangeLimitUserMin, rangeLimitUserMax);

      float halfPeriodReciprocal = 1 / float(vibration.halfPeriodMs);
      uint32_t duration = 1000 * halfPeriodReciprocal;
      float waveformSpeedScaling = vibration.speedScaling * 0.01;
      uint32_t newSpeed = vibrationRange * duration * waveformSpeedScaling;
      stepper->setSpeedInHz(min(newSpeed, globalSpeedLimitHz));

      if (vibration.duration > 0) {
        vibration.timed = true;
        vibration.endMs = now + vibration.duration;
      } else if (vibration.duration < 0) {
        vibration.timed = false;
      } else {
        movementMode = MovementMode::MODE_IDLE;
        break;
      }

      processSafeAccel();
      movementMode = MovementMode::MODE_VIBRATE;
      break;
    }

    case CommandType::PLAY: {
      memcpy(&movementMode, message + 1, 1);
      if (messageLength == 6) {
        memcpy(&playTimeMs, message + 2, 4);
      }
      playStartTime = now - playTimeMs;
      break;
    }

    case CommandType::PAUSE: {
      movementMode = MovementMode::MODE_IDLE;
      stepper->stopMove();
      break;
    }

    case CommandType::RESET: {
      movementMode = MovementMode::MODE_IDLE;
      playTimeMs = 0;
      xQueueReset(moveQueue);
      moveQueueIsEmpty = true;
      break;
    }

    case CommandType::HOMING: {
      u32_t inputPosition;
      memcpy(&inputPosition, message + 1, 4);
      int constrainedPosition = constrain(inputPosition, 0, 10000);
      homingTargetPosition = map(constrainedPosition, 0, 10000, rangeLimitUserMin, rangeLimitUserMax);
      movementMode = MovementMode::MODE_HOMING;
      break;
    }

    case CommandType::CONNECTION: {
      sendResponse(CommandType::CONNECTION);
      break;
    }

    case CommandType::SET_SPEED_LIMIT: {
      int speedLimit;
      memcpy(&speedLimit, message + 1, 4);
      globalSpeedLimitHz = max(speedLimit, 0);
      break;
    }

    case CommandType::SET_GLOBAL_ACCELERATION: {
      int acceleration;
      memcpy(&acceleration, message + 1, 4);
      globalAcceleration = max(acceleration, 0);
      break;
    }

    case CommandType::SET_RANGE_LIMIT: {
      short rangeLimitInput;
      memcpy(&rangeLimitInput, message + 2, 2);
      rangeLimitInput = constrain(rangeLimitInput, 0, 10000);
      rangeLimitInput = map(rangeLimitInput, 0, 10000, rangeLimitHardMin, rangeLimitHardMax);
      byte selectedRange = message[1];
      switch (selectedRange) {
        case RangeType::MIN_RANGE:
          rangeLimitUserMin = rangeLimitInput;
          break;
        case RangeType::MAX_RANGE:
          rangeLimitUserMax = rangeLimitInput;
          break;
      }
      if (movementMode == MovementMode::MODE_LOOP) {
        if (loopPush.endTimeMs != 0) {
          loopPush.targetPosition = rangeLimitUserMax;
          loopPush.baseSpeedHz = getMoveBaseSpeedHz(loopPush, loopPush.endTimeMs, true);
        }
        if (loopPull.endTimeMs != 0) {
          loopPull.targetPosition = rangeLimitUserMin;
          loopPull.baseSpeedHz = getMoveBaseSpeedHz(loopPull, loopPull.endTimeMs, true);
        }
      }
      break;
    }

    case CommandType::SET_HOMING_SPEED: {
      u32_t homingSpeedInputHz;
      memcpy(&homingSpeedInputHz, message + 1, 4);
      homingSpeedHz = min(globalSpeedLimitHz, homingSpeedInputHz);
      break;
    }

    case CommandType::SET_HOMING_TRIGGER: {
      float homingTriggerInput;
      memcpy(&homingTriggerInput, message + 1, 4);
      powerAvgRangeMultiplier = constrain(homingTriggerInput, 0.1, 10);
      if (enablePreferences) {
        preferences.putFloat("homing_trigger", powerAvgRangeMultiplier);
      }
      break;
    }

    case CommandType::SMOOTH_MOVE: {
      if (messageLength != 10)
        break;
      memcpy(&smoothMoveCommand, message + 1, 9);
      short constrainedPosition = constrain(smoothMoveCommand.depth, 0, 10000);
      smoothMoveCommand.targetPosition = map(constrainedPosition, 0, 10000, rangeLimitUserMin, rangeLimitUserMax);
      smoothMoveCommand.endTimeMs = constrain(smoothMoveCommand.endTimeMs, 20, 3600000);
      smoothMoveCommand.durationReciprocal = 1.0 / smoothMoveCommand.endTimeMs;
      smoothMoveCommand.baseSpeedHz = getMoveBaseSpeedHz(smoothMoveCommand, smoothMoveCommand.endTimeMs);
      smoothMoveStartTime = now;
      smoothMoveActive = true;
      movementMode = MovementMode::MODE_SMOOTH_MOVE;
      break;
    }
  }
}

void parseTextMessage(esp_websocket_event_data_t* data) {
  char* message = (char*)data->data_ptr;
  size_t messageLength = data->data_len;
  if (strncmp(message, "PING", strlen("PING")) == 0) {
    char buf[messageLength + 1];
    strcpy(buf, message);
    buf[1] = 'O';
    sendTextResponse(buf, data->data_len);
  }
}

static void websocket_event_handler(void* arg, esp_event_base_t event_base, int32_t event_id, void* event_data) {
  esp_websocket_event_data_t* data = (esp_websocket_event_data_t*)event_data;
  switch (event_id) {
    case WEBSOCKET_EVENT_CONNECTED:
      Serial.println("Connected to WebSocket Server");
      setLEDStatus(LEDStatus::LED_CONNECTED);
      sendResponse(CommandType::CONNECTION);
      break;
    case WEBSOCKET_EVENT_DISCONNECTED:
      Serial.println("Disconnected from WebSocket Server");
      setLEDStatus(LEDStatus::LED_ERROR);
      break;
    case WEBSOCKET_EVENT_DATA:
      if (data->op_code == 1) {
        parseTextMessage(data);
      } else if (data->op_code == 2) {
        parseBinaryMessage(data);
      }
      break;
  }
}


void setup() {
  Serial.begin(115200);
  Serial.flush();

  initializeConfiguration();
  checkForConfigMode();

  connectToWiFi();
  delay(1000);
  connectToWebSocketServer();

  esp_websocket_register_events(wsClient, WEBSOCKET_EVENT_ANY, websocket_event_handler, (void*)wsClient);

  initializeMotor();

  Serial.println("");
  Serial.println("");
  Serial.println(" _____  ___  ___  __  __          ");
  Serial.println("(  _  )/ __)/ __)(  \\/  )        ");
  Serial.println(" )(_)( \\__ \\\\__ \\ )    (      ");
  Serial.println("(_____)(___/(___/(_/\\/\\_)  ____ ");
  Serial.println("/ __)  /__\\  (  )(  )/ __)( ___) ");
  Serial.println("\\__ \\ /(__)\\  )(__)(( (__  )__)");
  Serial.println("(___/(__)(__)(______)\\___)(____) ");
  Serial.println(" Firmware v1.4.3");
  Serial.println("");

  moveQueue = xQueueCreate(moveQueueSize, 9);

  sensorlessHoming();

  stepper->setAcceleration(globalAcceleration);

  delay(400);

  Serial.println("-- OSSM Ready! --");
  sendResponse(CommandType::CONNECTION);
}


void loop() {
  auto now = millis();
  updateLED();

  switch (movementMode) {
    case MovementMode::MODE_MOVE: {
      playTimeMs = now - playStartTime;
      if (playTimeMs >= activeMove.endTimeMs) {
        startNextMove();
      }
      if (activeMove.active) {
        processStroke(&activeMove, playTimeMs - activeMove.playTimeStartedMs);
      }
      break;
    }

    case MovementMode::MODE_LOOP: {
      playTimeMs = now - playStartTime;
      StrokeCommand* loopPhase = (activeLoopPhase == LoopPhase::PUSH) ? &loopPush : &loopPull;
      if (playTimeMs <= loopPhase->endTimeMs) {
        processStroke(loopPhase, playTimeMs);
      } else {
        activeLoopPhase = (activeLoopPhase == LoopPhase::PUSH) ? LoopPhase::PULL : LoopPhase::PUSH;
        playStartTime = now;
      }
      break;
    }

    case MovementMode::MODE_VIBRATE: {
      if (now - vibration.currentMs >= vibration.halfPeriodMs) {
        vibration.currentMs = now;
        vibration.direction = (vibration.direction == Direction::IN) ? Direction::OUT : Direction::IN;
        stepper->moveTo((vibration.direction == Direction::IN) ? vibration.origin : vibration.crest);
      }
      if (vibration.timed && now >= vibration.endMs) {
        movementMode = MovementMode::MODE_IDLE;
      }
      break;
    }

    case MovementMode::MODE_HOMING: {
      if (stepper->getCurrentPosition() == homingTargetPosition) {
        movementMode = MovementMode::MODE_IDLE;
        sendResponse(CommandType::HOMING);
      } else {
        stepper->setSpeedInHz(min(homingSpeedHz, globalSpeedLimitHz));
        stepper->moveTo(homingTargetPosition);
      }
      break;
    }

    case MovementMode::MODE_SMOOTH_MOVE: {
      if (smoothMoveActive) {
        auto elapsed = now - smoothMoveStartTime;
        if (elapsed >= smoothMoveCommand.endTimeMs) {
          smoothMoveActive = false;
          movementMode = MovementMode::MODE_IDLE;
          sendResponse(CommandType::SMOOTH_MOVE);
        } else {
          processStroke(&smoothMoveCommand, elapsed);
        }
      }
      break;
    }
  }

  delay(1);
}