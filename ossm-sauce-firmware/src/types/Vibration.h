#pragma once

#include <Arduino.h>

#include "Direction.h"

struct Vibration {
  int32_t duration;
  uint32_t halfPeriodMs;
  uint16_t position;
  uint8_t rangePercent;
  uint8_t speedScaling;
  int32_t origin;
  int32_t crest;
  Direction direction;
  float movementSpeed;
  bool timed;
  uint32_t endMs;
  uint32_t currentMs;
  int32_t targetPosition;
};