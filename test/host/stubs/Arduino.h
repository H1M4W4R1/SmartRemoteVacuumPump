#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include <string>
#include <cassert>
#define HIGH 1
#define LOW 0
#define INPUT 0
#define OUTPUT 1
#define ADC_11db 3
namespace mock {
inline uint32_t now = 0;
inline int raw = 2048;
inline uint32_t mv = 1650;
inline uint32_t duty = 0;
inline unsigned motorWrites = 0;
inline bool valve = false;
inline bool attachOk = true;
inline bool writeOk = true;
inline bool calibrationOk = true;
inline unsigned watchdogFeeds = 0;
}
struct SerialMock {
 void begin(int) {}
 void println(const char *) {}
 template <typename... Args> void printf(const char *, Args...) {}
};
inline SerialMock Serial;
inline uint32_t millis() { return mock::now; }
inline void delay(uint32_t ms) { mock::now += ms; }
inline void pinMode(int, int) {}
inline void digitalWrite(int pin, int level) {
 if (pin == 17) {
    assert(level == HIGH || mock::duty == 0U);
    mock::valve = level == HIGH;
 }
 if (pin == 25) { mock::duty = level == HIGH ? 1023U : 0U; }
}
inline bool ledcAttach(int, unsigned long, int) { return mock::attachOk; }
inline bool ledcDetach(int) { return true; }
inline bool ledcWrite(int, uint32_t duty) {
 if (duty > 0U) { ++mock::motorWrites; }
 assert((duty == 0U) || mock::valve);
 if (mock::writeOk) { mock::duty = duty; }
 return mock::writeOk;
}
inline int analogRead(int) { return mock::raw; }
inline uint32_t analogReadMilliVolts(int) { return mock::mv; }
inline void analogReadResolution(int) {}
inline void analogSetPinAttenuation(int, int) {}
inline int digitalPinToInterrupt(int pin) { return pin; }
