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

static void testManualValveEndsSession()
{
    fixture();
    config.maxPumpingSeconds = 2U;
    assert(fwControllerSetPumpCommand(&config, &session, true));
    tick(1100U);
    assert(fwControllerSetValve(&config, &session, false));
    assert(!session.pumpActive && mock::duty == 0U && !mock::valve);
    assert(session.currentPumpingSeconds == 0U && !session.pumpLimitReached);
    tick(1000U);
    assert(!session.pumpActive && mock::duty == 0U && !mock::valve);
    assert(session.lastSessionSeconds == 1U);
    ++tests;
}

static void testTimeouts()
{
    for (int mode = FW_MODE_MANUAL; mode <= FW_MODE_CURRENT_ADAPTIVE; ++mode) {
        fixture((FwMode)mode);
        config.maxPumpingSeconds = 2;
        session.temporaryPumpDisabled = true;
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
        session.temporaryPumpDisabled = true;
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
        assert(fwControllerSetTargetPressure(&config, &session, -400));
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

static void testPressureDirections()
{
    for (FwMode mode : {FW_MODE_TARGET_ONESHOT, FW_MODE_TARGET_HYSTERESIS,
                        FW_MODE_CURRENT_HYSTERESIS, FW_MODE_TARGET_ADAPTIVE,
                        FW_MODE_CURRENT_ADAPTIVE}) {
        for (int32_t target : {-500, 0, 500}) {
            fixture(mode);
            config.dividerMultiplierX1000 = 2000; // 1 ADC mV per hPa.
            const int32_t atTarget = 1250 + target;
            const int32_t offset = target > 0 ? -1 : 1;
            assert(fwControllerSetValve(&config, &session, true));
            if (mode == FW_MODE_CURRENT_HYSTERESIS || mode == FW_MODE_CURRENT_ADAPTIVE) {
                config.targetPressureHpa = target > 0 ? -500 : 500;
                assert(fwControllerSetPumpCommand(&config, &session, true));
                mock::mv = atTarget;
                tick();
                assert(fwControllerSetTargetPressure(&config, &session, target));
                config.targetPressureHpa = target > 0 ? -500 : 500;
                assert(session.currentHoldPressureHpa == target);
            } else {
                config.targetPressureHpa = target;
                mock::mv = atTarget + offset * 200;
                tick();
                assert(fwControllerSetPumpCommand(&config, &session, true));
            }
            mock::mv = atTarget + offset * 200;
            tick();
            assert(session.pumpActive && mock::duty > 0U);
            mock::mv = atTarget;
            tick();
            assert(!session.pumpActive && mock::duty == 0U);
            mock::mv = atTarget - offset * 10;
            tick();
            assert(!session.pumpActive);
            if (mode == FW_MODE_TARGET_HYSTERESIS || mode == FW_MODE_CURRENT_HYSTERESIS) {
                mock::mv = atTarget + offset * config.pressureDeadzoneHpa;
                tick();
                assert(!session.pumpActive);
            }
            mock::mv = atTarget + offset * (config.pressureDeadzoneHpa + 1);
            tick();
            assert(session.pumpActive == (mode != FW_MODE_TARGET_ONESHOT));
            ++tests;
        }
    }
}

static void testStartAtTarget()
{
    for (FwMode mode : {FW_MODE_TARGET_ONESHOT, FW_MODE_TARGET_HYSTERESIS, FW_MODE_TARGET_ADAPTIVE}) {
        for (int32_t target : {-500, 0, 500}) {
            fixture(mode);
            config.dividerMultiplierX1000 = 2000;
            config.targetPressureHpa = target;
            const int32_t direction = target > 0 ? 1 : -1;
            mock::mv = 1250 + target;
            tick();
            const unsigned writes = mock::motorWrites;
            assert(fwControllerSetPumpCommand(&config, &session, true));
            assert(mock::valve && !session.pumpActive && !session.temporaryPumpDisabled);
            mock::mv = 1250 + target + direction * 100;
            tick();
            assert(fwControllerSetPumpCommand(&config, &session, true));
            tick();
            assert(mock::motorWrites == writes && mock::duty == 0U);
            mock::mv = 1250 + target - direction * 200;
            tick();
            assert(session.pumpActive == (mode != FW_MODE_TARGET_ONESHOT));
            ++tests;
        }
    }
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
        {SYS_RF_BUTTON_B, "Valve:0;", false, false},
        {SYS_RF_BUTTON_B, "Valve:1;", false, true},
        {SYS_RF_BUTTON_A, "Pump:1;", true, true},
        {SYS_RF_BUTTON_A, "Pump:0;", false, true},
        {SYS_RF_BUTTON_B, "Valve:0;", false, false}
    };
    assert(!session.pumpActive && !session.valveActive);
    for (const Step &step : steps) {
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

static void testTargetOpenValveStart(const char *mode)
{
    assert(mode != nullptr);
    assert(command(mode) == "OK;");
    assert(!session.valveActive && !session.pumpActive);
    const uint32_t limit = config.maxPumpingSeconds;
    config.maxPumpingSeconds = 0U;
    assert(!fwControllerSetPumpCommand(&config, &session, true));
    assert(!session.valveActive && !mock::valve && mock::duty == 0U);
    config.maxPumpingSeconds = limit;
    assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
    tick();
    assert(session.pumpActive && mock::valve && mock::duty > 0U);
    assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_B));
    tick();
    assert(!session.pumpActive && !mock::valve && mock::duty == 0U);
    if (config.mode != FW_MODE_TARGET_ONESHOT) {
        assert(session.temporaryPumpDisabled);
        assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_B));
        tick();
        assert(mock::valve && !session.pumpActive && mock::duty == 0U);
        assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_B));
        assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
        tick();
        assert(mock::valve && session.pumpActive && !session.temporaryPumpDisabled);
        pressure(-600);
        tick();
        assert(!session.pumpActive && !session.temporaryPumpDisabled);
        assert(command("Valve:0;") == "OK;");
        assert(session.temporaryPumpDisabled && !mock::valve);
        pressure(0);
        tick();
    }
    assert(command("Pump:1;") == "OK;");
    tick();
    assert(session.pumpActive && mock::valve && mock::duty > 0U);
    assert(command("Valve:0;") == "OK;");
    assert(!session.pumpActive && !mock::valve && mock::duty == 0U);
    pressure(-600);
    tick();
    const unsigned writes = mock::motorWrites;
    assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
    assert(command("Pump:1;") == "OK;");
    assert(mock::motorWrites == writes && mock::valve && !session.pumpActive);
    assert(command("Valve:0;") == "OK;");
    pressure(0);
    tick();
    assert(command("Mode:manual;") == "OK;");
    ++tests;
}

static void testCurrentRfIdlePause()
{
    for (FwMode mode : {FW_MODE_CURRENT_HYSTERESIS, FW_MODE_CURRENT_ADAPTIVE}) {
        fixture(mode);
        assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
        assert(session.currentPreloadActive && mock::valve);
        pressure(-400);
        tick();
        assert(fwControllerSetTargetPressure(&config, &session, -400));
        const int32_t target = session.currentHoldPressureHpa;
        assert(session.currentHoldPressureValid && !session.currentPreloadActive);
        pressure(-100);
        tick();
        assert(session.pumpActive);
        pressure(-500);
        tick();
        assert(!session.pumpActive && !session.temporaryPumpDisabled);
        assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
        assert(session.temporaryPumpDisabled && !session.currentPreloadActive);
        assert(mock::valve && mock::duty == 0U);
        pressure(-100);
        tick();
        assert(!session.pumpActive && mock::duty == 0U);
        assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
        assert(!session.temporaryPumpDisabled && !session.currentPreloadActive);
        tick();
        assert(session.pumpActive && session.currentHoldPressureValid);
        assert(session.currentHoldPressureHpa == target);
        ++tests;
    }
}

static void testCurrentStop(bool ble)
{
    assert(session.currentPreloadActive && session.pumpActive);
    pressure(-400);
    tick();
    const int32_t target = session.currentPressureHpa;
    if (ble) {
        assert(command("Pump:0;") == "OK;");
    } else {
        assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
    }
    assert(!session.temporaryPumpDisabled);
    assert(command("TargetPressure;") == "TargetPressure:" + std::to_string(target) + ";");
    tick();
    assert(session.currentHoldPressureValid && !session.currentPreloadActive);
    assert(session.currentHoldPressureHpa == target && !session.pumpActive);
    pressure(-100);
    tick();
    assert(session.pumpActive && !session.currentPreloadActive);
    if (ble) {
        assert(command("Pump:0;") == "OK;");
    } else {
        assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
    }
    assert(!session.pumpActive && mock::duty == 0U);
    assert(session.currentHoldPressureValid && session.currentHoldPressureHpa == target);
    assert(command("Pump:0;") == "OK;");
    assert(command("TargetPressure;") == "TargetPressure:" + std::to_string(target) + ";");
    assert(session.currentHoldPressureValid && session.currentHoldPressureHpa == target);
    tick();
    assert(session.temporaryPumpDisabled && !session.pumpActive);
    pressure(-500);
    tick();
    if (ble) {
        assert(command("Pump:1;") == "OK;");
    } else {
        assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
    }
    assert(!session.temporaryPumpDisabled && !session.currentPreloadActive);
    assert(!session.pumpActive && mock::duty == 0U);
    tick();
    assert(!session.pumpActive);
    assert(command("Pump:1;") == "OK;");
    assert(!session.currentPreloadActive && !session.pumpActive && mock::duty == 0U);
    assert(session.currentHoldPressureValid && session.currentHoldPressureHpa == target);
    pressure(-100);
    tick();
    assert(session.pumpActive && !session.currentPreloadActive);
    assert(session.currentHoldPressureHpa == target);
    const uint32_t duty = mock::duty;
    assert(command("Pump:1;") == "OK;");
    assert(!session.currentPreloadActive && mock::duty == duty);
    assert(command("Pump:0;") == "OK;");
    ++tests;
}

static void testCurrentOpenValveStart()
{
    for (const char *mode : {"Mode:current_hysteresis;", "Mode:current_adaptive;"}) {
        pressure(-200);
        tick();
        assert(command(mode) == "OK;");
        assert(command("TargetPressure;") == "TargetPressure:" + std::to_string(session.currentPressureHpa) + ";");
        assert(session.currentHoldPressureValid && !session.valveActive);
        assert(!fwControllerSetPumpCommand(&config, &session, true));
        assert(!session.currentPreloadActive && !mock::valve && mock::duty == 0U);
        assert(command("Valve:0;") == "OK;");
        assert(!session.currentHoldPressureValid);
        for (bool ble : {false, true}) {
            assert(command("Pump:0;") == "OK;");
            assert(!session.currentHoldPressureValid && !mock::valve);
            if (ble) {
                assert(command("Pump:1;") == "OK;");
            } else {
                assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
            }
            tick();
            assert(session.currentPreloadActive && !session.currentHoldPressureValid);
            assert(session.pumpActive && session.valveActive && mock::valve);
            assert(mock::duty == FW_PUMP_PWM_MAX_DUTY);
            testCurrentStop(ble);
            assert(!session.currentPreloadActive && session.currentHoldPressureValid);
            assert(!session.pumpActive && mock::valve && mock::duty == 0U);
            assert(command("TargetPressure:300;") == "OK;");
            assert(command("TargetPressure;") == "TargetPressure:300;");
            tick();
            assert(session.temporaryPumpDisabled && !session.pumpActive);
            assert(session.currentHoldPressureHpa == 300 && !session.currentPreloadActive);
            assert(command("Valve:0;") == "OK;");
            assert(command("TargetPressure;") == "ERR:no_target;");
            assert(!session.temporaryPumpDisabled);
            assert(command("TargetPressure:-500;Valve:1;") == "OK;OK;");
            pressure(0);
            tick();
            assert(session.pumpActive && !session.currentPreloadActive);
            assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
            assert(session.temporaryPumpDisabled);
            assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_B));
            assert(!session.temporaryPumpDisabled);
            assert(!mock::valve && !session.currentHoldPressureValid);
            ++tests;
        }
        assert(command("Pump:1;") == "OK;");
        assert(session.currentPreloadActive && session.pumpActive);
        assert(command("TargetPressure:0;") == "OK;");
        assert(command("TargetPressure;") == "TargetPressure:0;");
        assert(!session.currentPreloadActive && !session.temporaryPumpDisabled);
        assert(session.currentHoldPressureValid && session.currentHoldPressureHpa == 0);
        tick();
        assert(!session.pumpActive && mock::duty == 0U);
        assert(command("Valve:0;") == "OK;");
        ++tests;
    }
    assert(command("Mode:manual;") == "OK;");
}

static void testLiveZeroLimits()
{
    for (bool sessionLimit : {false, true}) {
        for (bool latch : {false, true}) {
            assert(command(latch ? "PumpTimeoutLatch:1;" : "PumpTimeoutLatch:0;") == "OK;");
            assert(command("Mode:target_hysteresis;Pump:1;") == "OK;OK;");
            tick();
            assert(session.pumpActive && mock::duty > 0U);
            assert(command(sessionLimit ? "MaxSession:0;" : "MaxPumping:0;") == "OK;");
            assert(!session.pumpActive && mock::duty == 0U && mock::valve == !sessionLimit);
            assert(session.pumpLimitReached == (!sessionLimit && latch));
            assert(!fwControllerSetPumpCommand(&config, &session, true));
            tick();
            assert(!session.pumpActive && mock::duty == 0U);
            assert(command("Valve:0;MaxSession:28800;MaxPumping:1500;") == "OK;OK;OK;");
            ++tests;
        }
    }
    assert(command("Mode:manual;") == "OK;");
}

static void testRegulatorCommands()
{
    for (const char *mode : {"Mode:target_hysteresis;", "Mode:automatic;", "Mode:target_adaptive;",
                             "Mode:current_hysteresis;", "Mode:current_adaptive;"}) {
        pressure(-500);
        tick();
        assert(command(mode) == "OK;");
        assert(command("Valve:1;TargetPressure:-500;Pump:1;") == "OK;OK;OK;");
        pressure(-510);
        tick();
        pressure(-475);
        tick();
        tick();
        const unsigned duty = mock::duty;
        const unsigned writes = mock::motorWrites;
        assert(command("Pump:1;Pump:1;") == "OK;OK;");
        assert(mock::duty == duty && mock::motorWrites == writes);
        assert(!session.currentPreloadActive && !session.temporaryPumpDisabled);
        for (int stop = 0; stop < 3; ++stop) {
            assert(command("MaxPumping:3;PumpTimeoutLatch:1;Pump:1;") == "OK;OK;OK;");
            pressure(0);
            tick();
            assert(session.pumpActive);
            tick(3100U);
            assert(!session.pumpActive && session.pumpLimitReached && !session.temporaryPumpDisabled);
            if (stop == 1) {
                assert(command("Pump:0;") == "OK;");
            } else if (stop == 2) {
                assert(fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
            }
            assert(command("PumpTimeoutLatch:0;") == "OK;");
            tick();
            assert(!session.pumpLimitReached && session.temporaryPumpDisabled == (stop != 0));
            assert(session.pumpActive == (stop == 0));
            assert(command("Pump:0;MaxPumping:1500;") == "OK;OK;");
            ++tests;
        }
        assert(command("Valve:0;PumpTimeoutLatch:1;") == "OK;OK;");
    }
}

static void testCaptureBounds()
{
    config.dividerMultiplierX1000 = 2000;
    for (const char *mode : {"Mode:current_hysteresis;", "Mode:current_adaptive;"}) {
        for (int p : {-1050, -1001, -1000, 0, 1000, 1001, 1050}) {
            mock::mv = 1250;
            tick();
            assert(command(mode) == "OK;");
            assert(command("Valve:0;Pump:1;") == "OK;OK;");
            mock::mv = 1250 + p;
            tick();
            const bool valid = p >= -1000 && p <= 1000;
            const std::string expected = valid ? "OK;" : "ERR:out_of_range;";
            const std::string query = valid ? "TargetPressure:" + std::to_string(p) + ";" : "ERR:no_target;";
            assert(session.currentPreloadActive && session.pumpActive);
            if (!valid) {
                const FwMode before = config.mode;
                const unsigned writes = mock::motorWrites;
                assert(command(before == FW_MODE_CURRENT_ADAPTIVE ?
                    "Mode:current_hysteresis;" : "Mode:current_adaptive;") == expected);
                assert(config.mode == before);
                assert(!fwControllerHandleRf(&config, &session, SYS_RF_BUTTON_A));
                assert(command("TargetPressure:" + std::to_string(p) + ";") == expected);
                assert(mock::motorWrites == writes && mock::duty == FW_PUMP_PWM_MAX_DUTY);
            }
            assert(command("Pump:0;") == expected);
            assert(command("TargetPressure;") == query);
            tick();
            assert(session.currentPreloadActive == !valid && session.pumpActive == !valid);
            assert(mock::valve && mock::duty == (valid ? 0U : FW_PUMP_PWM_MAX_DUTY));
            assert(session.currentHoldPressureValid == valid && !session.temporaryPumpDisabled);
            if (valid) { assert(command(query) == "OK;"); }
            assert(command("Valve:0;") == "OK;");
            assert(!mock::valve && !mock::duty);
            ++tests;
        }
    }
    config.dividerMultiplierX1000 = 1515;
    pressure(0);
    tick();
    assert(command("Mode:manual;TargetPressure:-500;") == "OK;OK;");
}

static void testBleRfDebounce()
{
    assert(command("RfDebounce;") == "RfDebounce:250;");
    assert(command("RfDebounce:49;") == "ERR:out_of_range;");
    assert(command("RfDebounce:5001;") == "ERR:out_of_range;");
    assert(command("RfDebounce:-1;") == "ERR:out_of_range;");
    assert(command("RfDebounce:abc;") == "ERR:invalid_value;");
    assert(command("RfDebounce:50;") == "OK;");
    assert(command("RfDebounce:5000;") == "OK;");
    assert(command("rfdebounce:150;") == "OK;");
    assert(command("RfDebounce:150;") == "OK;");
    assert(mock::debounceWrites == 3U && mock::storedDebounce == 150U);
    assert(sysRfInit());
    SysRfButton button = SYS_RF_BUTTON_NONE;
    for (unsigned gap : {5000U, 149U, 150U}) {
        mock::rfCode = FW_RF_BUTTON_A_CODES[0];
        mock::rfAvailable = true;
        mock::now += gap;
        assert(sysRfPoll(&button, config.rfDebounceMs));
        assert(button == (gap == 149U ? SYS_RF_BUTTON_NONE : SYS_RF_BUTTON_A));
    }
    FwConfig loaded{};
    assert(fwConfigLoad(&loaded) && loaded.rfDebounceMs == 150U);
    mock::prefsWrite = false;
    assert(command("RfDebounce:400;") == "ERR:operation_failed;");
    mock::prefsWrite = true;
    assert(command("RfDebounce;") == "RfDebounce:150;");
    assert(mock::storedDebounce == 150U);
    mock::storedDebounce = 5001U;
    assert(fwConfigLoad(&loaded) && loaded.rfDebounceMs == 250U);
    assert(command("RfDebounce:250;") == "OK;");
    ++tests;
}

static void testBle()
{
    fixture();
    assert(sysBleInit(&config, &session));
    BLEDevice::server.callbacks->onConnect(&BLEDevice::server);
    BluetoothCommandAPI::loop();
    testBleRfDebounce();
    testManualTransitions(false);
    testManualTransitions(true);
    testLiveZeroLimits();
    testTargetOpenValveStart("Mode:target_oneshot;");
    testTargetOpenValveStart("Mode:target_hysteresis;");
    testTargetOpenValveStart("Mode:automatic;");
    testTargetOpenValveStart("Mode:target_adaptive;");
    testCurrentOpenValveStart();
    testRegulatorCommands();
    testCaptureBounds();
    assert(command("Pump:1;Valve:0;CalibrationActive:1;") == "OK;OK;OK;");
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

static void testManualRfRepeat()
{
    fixture();
    assert(sysRfInit());
    struct Frame { unsigned long code; uint32_t gap; SysRfButton button; bool pump; bool closed; };
    const unsigned long a = FW_RF_BUTTON_A_CODES[0];
    const unsigned long b = FW_RF_BUTTON_B_CODES[0];
    const Frame frames[] = {
        {a, 1100U, SYS_RF_BUTTON_A, true, true},
        {a, 200U, SYS_RF_BUTTON_NONE, true, true},
        {a, 249U, SYS_RF_BUTTON_NONE, true, true},
        {a, 250U, SYS_RF_BUTTON_A, false, true},
        {a, 300U, SYS_RF_BUTTON_A, true, true},
        {b, 50U, SYS_RF_BUTTON_B, false, false},
        {b, 249U, SYS_RF_BUTTON_NONE, false, false},
        {b, 250U, SYS_RF_BUTTON_B, false, true}
    };
    for (const Frame &frame : frames) {
        mock::now += frame.gap;
        mock::rfCode = frame.code;
        mock::rfAvailable = true;
        SysRfButton button = SYS_RF_BUTTON_NONE;
        assert(sysRfPoll(&button, config.rfDebounceMs) && button == frame.button);
        if (button != SYS_RF_BUTTON_NONE) {
            assert(fwControllerHandleRf(&config, &session, button));
        }
        assert(session.pumpActive == frame.pump && session.valveActive == frame.closed);
        assert((mock::duty > 0U) == frame.pump && mock::valve == frame.closed);
    }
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
        assert(sysRfPoll(&button, config.rfDebounceMs));
        assert(button == (i == 0U ? SYS_RF_BUTTON_A : SYS_RF_BUTTON_NONE));
    }
    mock::rfCode = 12345UL;
    mock::rfAvailable = true;
    assert(sysRfPoll(&button, config.rfDebounceMs) && button == SYS_RF_BUTTON_NONE);
    mock::rfCode = FW_RF_BUTTON_A_CODES[0];
    mock::rfAvailable = true;
    assert(sysRfPoll(&button, config.rfDebounceMs) && button == SYS_RF_BUTTON_NONE);
    mock::now += 1100U;
    mock::rfAvailable = true;
    assert(sysRfPoll(&button, config.rfDebounceMs) && button == SYS_RF_BUTTON_A);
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
    testManualValveEndsSession();
    testTimeouts();
    testTimeoutOptOut();
    testSessionTime();
    testModes();
    testPressureDirections();
    testStartAtTarget();
    testPressureAndStorage();
    testCurrentRfIdlePause();
    testBle();
    testManualRfRepeat();
    testRfAndWatchdog();
    std::printf("PASS: %u firmware regression scenarios\n", tests);
    return 0;
}
