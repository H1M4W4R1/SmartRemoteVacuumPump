#include <Arduino.h>
#include <Preferences.h>
#include <BluetoothCommandAPI.h>
#include <RCSwitch.h>
#include <cstdio>
#include <esp_system.h>
void setup();
void loop();
#include <operation/fw_config.h>
#include <operation/fw_controller.h>
#include <operation/fw_controller_common.h>
#include <operation/fw_controller_time.h>
#include <systems/sys_pressure.h>
#include <systems/sys_outputs.h>
#include <systems/sys_ble.h>
#include <systems/sys_rf.h>
#include <systems/sys_watchdog.h>

static FwConfig config;
static FwSession session;
static unsigned tests = 0;

static void fixture(FwMode mode = FW_MODE_MANUAL)
{
    mock::raw = 2048;
    mock::mv = 1650;
    mock::writeOk = true;
    mock::attachOk = true;
    mock::storedDivider = 1515;
    mock::storedDeadzone = 50;
    mock::prefsWrite = true;
    mock::prefsOpen = true;
    assert(fwStateInit(&config, &session));
    assert(sysOutputsInit());
    assert(sysPressureInit());
    assert(fwControllerInit(&config, &session));
    assert(fwControllerPoll(&config, &session));
    config.mode = mode;
}

static void tick(uint32_t ms = 50U)
{
    mock::now += ms;
    assert(fwControllerPoll(&config, &session));
}

static void pressure(int32_t hpa)
{
    mock::mv = (uint32_t)((hpa * 2 + 2500) * 1000 / 1515);
}

static void testOpenValveTimeout()
{
    fixture();
    config.maxPumpingSeconds = 2U;
    assert(fwControllerSetPumpCommand(&config, &session, true));
    tick(1100U);
    mock::expectOpenValvePumping = true;
    assert(fwControllerSetValve(&config, &session, false));
    assert(session.pumpActive && !mock::valve);
    tick(1000U);
    mock::expectOpenValvePumping = false;
    assert(!session.pumpActive && mock::duty == 0U && !mock::valve);
    assert(session.lastSessionSeconds == 2U);
    ++tests;
}

static void testTimeouts()
{
    for (int mode = FW_MODE_MANUAL; mode <= FW_MODE_CURRENT_ADAPTIVE; ++mode) {
        fixture((FwMode)mode);
        config.maxPumpingSeconds = 2;
        assert(fwControllerSetValve(&config, &session, true));
        assert(fwControllerSetPumpCommand(&config, &session, true));
        tick(2100);
        assert(!session.pumpActive && session.valveActive && session.pumpLimitReached);
        assert(mock::duty == 0U && mock::valve);
        tick(1000);
        assert(!session.pumpActive && session.pumpLimitReached);
        assert(!fwControllerSetPumpCommand(&config, &session, true));
        assert(fwControllerSetValve(&config, &session, false));
        assert(!session.pumpLimitReached && session.currentPumpingSeconds == 0U);
        assert(fwControllerSetValve(&config, &session, true));
        assert(fwControllerSetPumpCommand(&config, &session, true));
        ++tests;
    }
}

static void testTimeoutOptOut()
{
    for (int mode = FW_MODE_MANUAL; mode <= FW_MODE_CURRENT_ADAPTIVE; ++mode) {
        fixture((FwMode)mode);
        config.pumpTimeoutLatch = false;
        config.maxPumpingSeconds = 1U;
        assert(fwControllerSetValve(&config, &session, true));
        assert(fwControllerSetPumpCommand(&config, &session, true));
        tick(1100U);
        assert(!session.pumpActive && session.valveActive);
        assert(!session.pumpLimitReached && session.currentPumpingSeconds == 0U);
        assert(fwControllerSetPumpCommand(&config, &session, true));
        tick(500U);
        assert(fwControllerSetPumpCommand(&config, &session, false));
        assert(session.currentPumpingSeconds == 0U);
        ++tests;
    }
    for (FwMode mode : {FW_MODE_TARGET_HYSTERESIS, FW_MODE_TARGET_ADAPTIVE,
                       FW_MODE_CURRENT_HYSTERESIS, FW_MODE_CURRENT_ADAPTIVE}) {
        fixture(mode);
        config.pumpTimeoutLatch = false;
        config.maxPumpingSeconds = 1U;
        assert(fwControllerSetValve(&config, &session, true));
        session.currentHoldPressureValid = true;
        session.currentHoldPressureHpa = -500;
        tick();
        assert(session.pumpActive);
        tick(1100U);
        assert(!session.pumpActive && session.currentPumpingSeconds == 0U);
        tick();
        assert(session.pumpActive && mock::duty > 0U);
        ++tests;
    }
}

static void testSessionTime()
{
    fixture();
    config.maxSessionSeconds = 3;
    assert(fwControllerSetPumpCommand(&config, &session, true));
    tick(3500);
    assert(!session.pumpActive && !session.valveActive);
    assert(session.lastSessionSeconds == 3U && session.currentSessionSeconds == 0U);
    ++tests;
    fixture();
    config.maxPumpingSeconds = 2;
    assert(fwControllerSetPumpCommand(&config, &session, true));
    tick(600);
    assert(fwControllerSetPumpCommand(&config, &session, false));
    tick(1000);
    assert(fwControllerSetPumpCommand(&config, &session, true));
    tick(1450);
    assert(session.pumpLimitReached && session.currentPumpingSeconds == 2U);
    ++tests;
    mock::now = UINT32_MAX - 500U;
    fixture();
    assert(fwControllerSetPumpCommand(&config, &session, true));
    tick(1500);
    assert(session.currentSessionSeconds == 1U && session.currentPumpingSeconds == 1U);
    ++tests;
    fixture();
    config.maxPumpingSeconds = 0;
    assert(!fwControllerSetPumpCommand(&config, &session, true));
    config.maxSessionSeconds = 0;
    assert(!fwControllerSetValve(&config, &session, true));
    ++tests;
}

static void testModes()
{
    fixture(FW_MODE_TARGET_HYSTERESIS);
    assert(fwControllerSetValve(&config, &session, true));
    tick();
    assert(session.pumpActive && mock::duty == 1023U);
    pressure(-550);
    tick();
    assert(!session.pumpActive && mock::duty == 0U);
    pressure(-400);
    tick();
    assert(session.pumpActive && mock::duty == 1023U);
    assert(fwControllerSetPumpCommand(&config, &session, false));
    tick();
    assert(!session.pumpActive);
    ++tests;
    for (FwMode mode : {FW_MODE_CURRENT_HYSTERESIS, FW_MODE_CURRENT_ADAPTIVE}) {
        fixture(mode);
        assert(fwControllerSetValve(&config, &session, true));
        assert(fwControllerSetPumpCommand(&config, &session, true));
        tick();
        assert(session.currentPreloadActive && session.pumpActive && mock::duty == 1023U);
        pressure(-400);
        tick();
        assert(fwControllerSetPumpCommand(&config, &session, false));
        assert(session.currentHoldPressureValid && !session.currentPreloadActive);
        pressure(-100);
        tick();
        assert(session.pumpActive && mock::duty > 0U);
        assert(fwControllerSetValve(&config, &session, false));
        assert(!session.pumpActive && !session.currentHoldPressureValid);
        ++tests;
    }
    fixture(FW_MODE_TARGET_ADAPTIVE);
    config.targetPressureHpa = 0;
    pressure(-200);
    assert(fwControllerSetValve(&config, &session, true));
    tick();
    assert(!session.pumpActive); // Vacuum pump must never deepen vacuum to chase zero.
    ++tests;
}

static void testPressureAndStorage()
{
    fixture();
    assert(fwControllerSetPumpCommand(&config, &session, true));
    mock::raw = 0;
    assert(!fwControllerPoll(&config, &session));
    assert(session.faultLatched && !session.pumpActive && !session.valveActive);
    assert(mock::duty == 0U && !mock::valve);
    mock::raw = 2048;
    assert(!fwControllerSetPumpCommand(&config, &session, true));
    ++tests;
    fixture();
    int32_t hpa = 0;
    mock::raw = 4095;
    assert(!sysPressureReadHpa(&config, &hpa, nullptr));
    mock::raw = 2048;
    mock::mv = 100;
    assert(!sysPressureReadHpa(&config, &hpa, nullptr));
    assert(!sysPressureCalibrate(&config));
    ++tests;
    fixture();
    const int32_t divider = config.dividerMultiplierX1000;
    mock::prefsWrite = false;
    assert(!fwPressureCalibrationSave(&config, 1600));
    assert(config.dividerMultiplierX1000 == divider);
    mock::storedDivider = INT32_MAX;
    assert(!fwConfigLoad(&config));
    ++tests;
    fixture();
    assert(fwControllerSetPumpCommand(&config, &session, true));
    mock::writeOk = false;
    assert(!fwControllerSetPumpCommand(&config, &session, false));
    assert(session.faultLatched && !session.pumpActive && !session.valveActive);
    assert(mock::duty == 0U && !mock::valve);
    ++tests;
}

static void writeBle(const std::string &value)
{
    BLECharacteristic &tx = BLEDevice::server.service.chars[0];
    tx.value = value;
    tx.callbacks->onWrite(&tx);
}

static std::string command(const std::string &value)
{
    BLECharacteristic &rx = BLEDevice::server.service.chars[1];
    rx.notifications.clear();
    writeBle(value);
    mock::now += 50U;
    for (unsigned poll = 0U; poll < 10U; ++poll) {
        BluetoothCommandAPI::loop();
        mock::now += 50U;
    }
    return rx.notifications;
}

static void testManualTransitions(bool ble)
{
    struct Step { SysRfButton button; const char *packet; bool pump; bool closed; };
    const Step steps[] = {
        {SYS_RF_BUTTON_A, "Pump:1;", true, true},
        {SYS_RF_BUTTON_B, "Valve:0;", true, false},
        {SYS_RF_BUTTON_B, "Valve:1;", true, true},
        {SYS_RF_BUTTON_A, "Pump:0;", false, true},
        {SYS_RF_BUTTON_B, "Valve:0;", false, false},
        {SYS_RF_BUTTON_B, "Valve:1;", false, true},
        {SYS_RF_BUTTON_A, "Pump:1;", true, true},
        {SYS_RF_BUTTON_B, "Valve:0;", true, false},
        {SYS_RF_BUTTON_A, "Pump:0;", false, false}
    };
    assert(!session.pumpActive && !session.valveActive);
    for (const Step &step : steps) {
        mock::expectOpenValvePumping = step.pump && !step.closed;
        if (ble) {
            assert(command(step.packet) == "OK;");
        } else {
            assert(fwControllerHandleRf(&config, &session, step.button));
        }
        tick();
        assert(session.pumpActive == step.pump && session.valveActive == step.closed);
        assert(mock::duty == (step.pump ? FW_PUMP_PWM_MAX_DUTY : 0U));
        assert(mock::valve == step.closed);
    }
    ++tests;
}

static void testBle()
{
    fixture();
    assert(sysBleInit(&config, &session));
    BLEDevice::server.callbacks->onConnect(&BLEDevice::server);
    BluetoothCommandAPI::loop();
    testManualTransitions(false);
    testManualTransitions(true);
    mock::expectOpenValvePumping = true;
    assert(command("Pump:1;Valve:0;CalibrationActive:1;") == "OK;OK;OK;");
    mock::expectOpenValvePumping = false;
    assert(!session.pumpActive && !mock::valve && mock::duty == 0U);
    assert(command("CalibrationActive:0;") == "OK;");
    writeBle("Pump:1;");
    assert(!session.pumpActive); // A BLE callback may not execute a controller command.
    mock::now += 50U;
    BluetoothCommandAPI::loop();
    assert(session.pumpActive);
    assert(command("Pump:0;") == "OK;");
    assert(command("CurrentPressure:-50000;") == "ERR:invalid_arguments;");
    assert(command("TargetPressure:2147483648;") == "ERR:invalid_value;");
    assert(command("TargetPressure:-50000;") == "ERR:out_of_range;");
    assert(command("TargetPressure:1000;") == "OK;");
    assert(config.targetPressureHpa == 1000);
    assert(command("TargetPressure:1001;") == "ERR:out_of_range;");
    assert(command("TargetPressure:-500;") == "OK;");
    assert(command("PumpTimeoutLatch;") == "PumpTimeoutLatch:1;");
    assert(command("PumpTimeoutLatch:0;") == "OK;");
    assert(!config.pumpTimeoutLatch);
    assert(command("PumpTimeoutLatch:1;") == "OK;");
    assert(command("Mode:target_hysteresis;") == "OK;");
    assert(!session.pumpActive && session.temporaryPumpDisabled);
    ++tests;
    assert(command("Pump:").empty());
    BLEDevice::server.callbacks->onDisconnect(&BLEDevice::server);
    const unsigned starts = BLEDevice::advertising.starts;
    BluetoothCommandAPI::loop();
    assert(BLEDevice::advertising.starts == starts + 1U);
    BLEDevice::server.callbacks->onConnect(&BLEDevice::server);
    assert(command("1;") == "ERR:unknown_command;");
    assert(!session.pumpActive);
    ++tests;
    assert(command(std::string("Pump:1\0garbage;", 15)) == "ERR:packet_too_long;");
    assert(!session.pumpActive);
    assert(command(std::string(256, 'x') + ";") == "ERR:packet_too_long;");
    assert(command("Pump:0;Valve:0;") == "OK;OK;");
    assert(command(std::string(1100, 'x')).find("input_overflow") != std::string::npos);
    assert(command("Pump:1;") == "ERR:packet_too_long;");
    assert(!session.pumpActive);
    assert(command("Pump;") == "Pump:0;");
    assert(BLEDevice::server.service.chars[1].largestNotification <= 20U);
    ++tests;
}

static void testRfAndWatchdog()
{
    fixture();
    assert(sysRfInit());
    SysRfButton button = SYS_RF_BUTTON_NONE;
    mock::now += 2000U;
    for (unsigned i = 0; i < 12; ++i) {
        mock::rfCode = FW_RF_BUTTON_A_CODES[0];
        mock::rfAvailable = true;
        mock::now += 200U;
        assert(sysRfPoll(&button));
        assert(button == (i == 0U ? SYS_RF_BUTTON_A : SYS_RF_BUTTON_NONE));
    }
    mock::rfCode = 12345UL;
    mock::rfAvailable = true;
    assert(sysRfPoll(&button) && button == SYS_RF_BUTTON_NONE);
    mock::rfCode = FW_RF_BUTTON_A_CODES[0];
    mock::rfAvailable = true;
    assert(sysRfPoll(&button) && button == SYS_RF_BUTTON_NONE);
    mock::now += 1100U;
    mock::rfAvailable = true;
    assert(sysRfPoll(&button) && button == SYS_RF_BUTTON_A);
    assert(sysWatchdogInit() && sysWatchdogFeed());
    assert(mock::watchdogFeeds > 0U);
    ++tests;
}

static void testStartup(const char *scenario)
{
    mock::storedDefaultOn = true;
    if (strcmp(scenario, "startup-failure") == 0) { mock::attachOk = false; }
    if (strcmp(scenario, "sensor-failure") == 0) { mock::raw = 0; }
    if (strcmp(scenario, "watchdog-reboot") == 0) { mock::resetReason = 7; }
    setup();
    const bool expectedOn = strcmp(scenario, "power-on") == 0;
    assert((mock::duty > 0U) == expectedOn);
    for (unsigned i = 0U; i < 10U; ++i) { loop(); }
    assert((mock::duty > 0U) == expectedOn);
    std::printf("PASS: application %s\n", scenario);
}

int main(int argc, char **argv)
{
    if (argc == 2) { testStartup(argv[1]); return 0; }
    testOpenValveTimeout();
    testTimeouts();
    testTimeoutOptOut();
    testSessionTime();
    testModes();
    testPressureAndStorage();
    testBle();
    testRfAndWatchdog();
    std::printf("PASS: %u firmware regression scenarios\n", tests);
    return 0;
}
