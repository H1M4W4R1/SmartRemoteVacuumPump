#pragma once
namespace mock { inline unsigned long rfCode = 0; inline bool rfAvailable = false; }
class RCSwitch {
public:
 void enableReceive(int) {}
 bool available() { return mock::rfAvailable; }
 unsigned long getReceivedValue() { return mock::rfCode; }
 unsigned getReceivedBitlength() { return 24; }
 unsigned getReceivedProtocol() { return 1; }
 unsigned getReceivedDelay() { return 350; }
 void resetAvailable() { mock::rfAvailable = false; }
};
