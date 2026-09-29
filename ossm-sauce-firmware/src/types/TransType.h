#pragma once

typedef unsigned char byte;

enum TransType: byte {
  TRANS_LINEAR,
  TRANS_SINE,
  TRANS_CIRC,
  TRANS_EXPO,
  TRANS_QUAD,
  TRANS_CUBIC,
  TRANS_QUART,
  TRANS_QUINT
};
