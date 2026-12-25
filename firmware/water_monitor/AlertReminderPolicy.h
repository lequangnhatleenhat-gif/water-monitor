#pragma once
#include <stdint.h>

// Counts one continuous dangerous episode, even if FLOOD/LANDSLIDE/BOTH change.
struct AlertReminderPolicy {
  uint8_t sentCount = 0;
  bool hasSent = false;
  uint32_t lastSentAt = 0;

  constexpr bool due(int state, bool connected, uint32_t now) {
    if (state == 0) { sentCount = 0; return false; }
    if (state < 1 || state > 3 || !connected || sentCount >= 3) return false;
    if (!hasSent) return true;
    const uint32_t elapsed = now - lastSentAt;
    return elapsed >= (sentCount == 0 ? 5000UL : 60000UL);
  }
  constexpr void sent(uint32_t now) {
    ++sentCount;
    hasSent = true;
    lastSentAt = now;
  }
};
