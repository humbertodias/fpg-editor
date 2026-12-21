#pragma once
#include <stdint.h>

// Private, file-backed mailbox shared with one bundled desktop interpreter.
// Producer publishes ready=1 after writing pixels, reader resets it after copy.
#define PLAYER_PIXELS (4096 * 2160)
typedef struct {
  int32_t ready, width, height;
  int32_t x, y, buttons;
  uint8_t keys[512];
  uint32_t pixels[PLAYER_PIXELS];
} PlayerBuffer;
