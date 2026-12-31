#pragma once
#include <stdbool.h>
/* Decide where A goes once per press, so dragging can never jump to the hand. */
static inline bool pointer_press(bool active,bool down,bool was_down,bool visible){
  return down && (was_down?active:visible);
}
