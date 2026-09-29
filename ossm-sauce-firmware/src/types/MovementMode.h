#pragma once

typedef unsigned char byte;

enum MovementMode: byte {
  MODE_IDLE,
  MODE_HOMING,
  MODE_MOVE,
  MODE_POSITION,
  MODE_LOOP,
  MODE_VIBRATE,
  MODE_SMOOTH_MOVE,
};
