#pragma once

#include "CommandType.h"

struct Response {
  CommandType commandType = CommandType::RESPONSE;
  CommandType responseType;
};