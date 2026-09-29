#pragma once

#include <Arduino.h>

#include "EaseType.h"
#include "TransType.h"

struct StrokeCommand {
  uint32_t endTimeMs;
  short depth;
  TransType transType;
  EaseType easeType;
  byte auxiliary;
  long targetPosition;
  uint32_t playTimeStartedMs;
  float durationReciprocal;
  uint32_t baseSpeedHz;
  bool active;
};
