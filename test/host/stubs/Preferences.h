#pragma once
#include <Arduino.h>
namespace mock {
inline bool prefsOpen = true;
inline bool prefsWrite = true;
inline int32_t storedDivider = 1515;
inline int32_t storedDeadzone = 50;
inline bool storedCalibrated = true;
inline bool storedDefaultOn = false;
}
class Preferences {
public:
 bool begin(const char *, bool) { return mock::prefsOpen; }
 void end() {}
 unsigned getUInt(const char *, unsigned) { return 1U; }
 size_t putUInt(const char *, unsigned) { return mock::prefsWrite ? 4U : 0U; }
 bool getBool(const char *key, bool fallback) {
  if (!strcmp(key, "cal_ok")) { return mock::storedCalibrated; }
  if (!strcmp(key, "default_on")) { return mock::storedDefaultOn; }
  return fallback;
 }
 int32_t getInt(const char *key, int32_t fallback) {
  if (!strcmp(key, "div_x1000")) { return mock::storedDivider; }
  if (!strcmp(key, "deadzone")) { return mock::storedDeadzone; }
  return fallback;
 }
 size_t putBool(const char *, bool) { return mock::prefsWrite ? 1U : 0U; }
 size_t putInt(const char *, int32_t) { return mock::prefsWrite ? 4U : 0U; }
};
