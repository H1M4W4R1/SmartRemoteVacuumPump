#pragma once
#include <Arduino.h>
namespace mock {
inline bool prefsOpen = true;
inline bool prefsWrite = true;
inline int32_t storedDivider = 1515;
inline int32_t storedDeadzone = 50;
inline bool storedCalibrated = true;
inline bool storedDefaultOn = false;
inline unsigned storedDebounce = 0U;
inline unsigned debounceWrites = 0U;
}
class Preferences {
public:
 bool begin(const char *, bool) { return mock::prefsOpen; }
 void end() {}
 unsigned getUInt(const char *key, unsigned fallback) {
  if (!strcmp(key, "cal_rev")) { return 1U; }
  if (!strcmp(key, "rf_debounce_ms") && mock::storedDebounce) { return mock::storedDebounce; }
  return fallback;
 }
 size_t putUInt(const char *key, unsigned value) {
  if (!mock::prefsWrite) { return 0U; }
  if (!strcmp(key, "rf_debounce_ms")) {
   mock::storedDebounce = value;
   ++mock::debounceWrites;
  }
  return sizeof(value);
 }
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
