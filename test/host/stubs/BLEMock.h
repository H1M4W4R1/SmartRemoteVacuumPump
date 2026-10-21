#pragma once
#include <Arduino.h>
#include <vector>
class BLEServer;
class BLECharacteristic;
class BLEServerCallbacks {
public:
 virtual ~BLEServerCallbacks() = default;
 virtual void onConnect(BLEServer *) {}
 virtual void onDisconnect(BLEServer *) {}
};
class BLECharacteristicCallbacks {
public:
 virtual ~BLECharacteristicCallbacks() = default;
 virtual void onWrite(BLECharacteristic *) {}
};
class BLEUUID { public: explicit BLEUUID(uint16_t) {} };
class BLEDescriptor {
public:
 explicit BLEDescriptor(BLEUUID) {}
 void setValue(const char *) {}
};
class BLE2902 : public BLEDescriptor { public: BLE2902() : BLEDescriptor(BLEUUID(0)) {} };
class BLECharacteristic {
public:
 static constexpr uint32_t PROPERTY_WRITE = 1, PROPERTY_WRITE_NR = 2, PROPERTY_READ = 4, PROPERTY_NOTIFY = 8;
 BLECharacteristicCallbacks *callbacks = nullptr;
 std::string value;
 std::string notifications;
 size_t largestNotification = 0;
 void setCallbacks(BLECharacteristicCallbacks *cb) { callbacks = cb; }
 void addDescriptor(BLEDescriptor *) {}
 void setValue(const char *text) { value = text; }
 void setValue(uint8_t *data, size_t length) { value.assign(reinterpret_cast<char *>(data), length); }
 void notify() { notifications += value; if (value.size() > largestNotification) { largestNotification = value.size(); } }
 uint8_t *getData() { return reinterpret_cast<uint8_t *>(&value[0]); }
 size_t getLength() const { return value.size(); }
};
class BLEService {
public:
 BLECharacteristic chars[4];
 size_t count = 0;
 BLECharacteristic *createCharacteristic(const char *, uint32_t) { return &chars[count++]; }
 BLECharacteristic *createCharacteristic(BLEUUID, uint32_t) { return &chars[count++]; }
 void start() {}
};
class BLEAdvertising {
public:
 void addServiceUUID(const char *) {}
 unsigned starts = 0;
 void start() { ++starts; }
};
class BLEServer {
public:
 BLEServerCallbacks *callbacks = nullptr;
 BLEService service;
 void setCallbacks(BLEServerCallbacks *cb) { callbacks = cb; }
 BLEService *createService(const char *) { return &service; }
};
class BLEDevice {
public:
 static inline BLEServer server;
 static inline BLEAdvertising advertising;
 static void init(const char *) {}
 static BLEServer *createServer() { return &server; }
 static BLEAdvertising *getAdvertising() { return &advertising; }
};
