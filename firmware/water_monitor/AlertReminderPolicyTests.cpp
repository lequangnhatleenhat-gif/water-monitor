#include "AlertReminderPolicy.h"

constexpr bool reminderTests() {
  AlertReminderPolicy p;
  if (!p.due(2,true,0)) return false;
  p.sent(0);
  if (p.due(2,true,59999) || p.due(3,true,5000)) return false;
  if (!p.due(3,true,60000)) return false;
  p.sent(60000);
  if (!p.due(1,true,120000)) return false;
  p.sent(120000);
  if (p.due(2,true,180000)) return false;
  if (p.due(4,true,180000) || p.sentCount != 3) return false;
  if (p.due(0,true,180001) || p.sentCount != 0) return false;
  if (p.due(2,false,180002)) return false;
  if (!p.due(2,true,180003)) return false;
  p.sent(180003);
  p.due(0,true,180004);
  if (p.due(2,true,185002) || !p.due(2,true,185003)) return false;
  return true;
}

constexpr bool rolloverTests() {
  AlertReminderPolicy p;
  p.sent(UINT32_MAX - 30000U);
  return !p.due(1,true,29998U) && p.due(1,true,29999U);
}

static_assert(reminderTests(), "Blynk reminders must stop after 3 and reset only when safe");
static_assert(rolloverTests(), "Reminder timing must survive millis rollover");
