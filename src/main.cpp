#include <Arduino.h>

#include <assert.h>
#include <esp_system.h>

#include <operation/fw_config.h>
#include <operation/fw_controller.h>
#include <operation/fw_controller_common.h>
#include <operation/fw_state.h>
#include <systems/sys_ble.h>
#include <systems/sys_outputs.h>
#include <systems/sys_pressure.h>
#include <systems/sys_rf.h>
#include <systems/sys_watchdog.h>

static FwConfig g_config;
static FwSession g_session;
static bool g_ready = false;

static bool appInit(void)
{
    bool ok = true;
    assert(FW_LOOP_PERIOD_MS > 0UL);
    assert(strlen(FW_DEVICE_NAME) > 0U);
    ok = sysWatchdogInit();
    ok = ok && fwStateInit(&g_config, &g_session);
    ok = ok && sysPressureInit();
    ok = ok && sysRfInit();
    ok = ok && fwControllerInit(&g_config, &g_session);
    ok = ok && fwControllerPoll(&g_config, &g_session);
    ok = ok && sysBleInit(&g_config, &g_session);
    if (ok && g_config.defaultOn && (esp_reset_reason() == ESP_RST_POWERON)) {
        ok = fwControllerSetPumpCommand(&g_config, &g_session, true);
    }
    return ok;
}

void setup()
{
    bool ok = false;
    ok = sysOutputsInit();
    Serial.begin(115200);
    delay(250);
    Serial.printf("\n%s firmware %s boot, author=H1M4W4R1\n", FW_DEVICE_NAME, FW_VERSION);
    ok = ok && appInit();
    g_ready = ok;
    if (!ok) {
        Serial.println("APP: init failed, outputs forced inactive");
        g_session.faultLatched = true;
        if (!fwControllerCommonShutdown(&g_session, "startup failed")) {
            Serial.println("APP: shutdown output failure");
        }
    }
}

void loop()
{
    bool ok = false;
    SysRfButton button = SYS_RF_BUTTON_NONE;
    if (!g_ready) {
        delay(FW_LOOP_PERIOD_MS);
        return;
    }
    // Validate feedback and elapsed limits before accepting new actuator commands.
    ok = fwControllerPoll(&g_config, &g_session);
    ok = ok && sysRfPoll(&button, g_config.rfDebounceMs);
    if (ok && (button != SYS_RF_BUTTON_NONE)) {
        const bool accepted = fwControllerHandleRf(&g_config, &g_session, button);
        if (!accepted) { Serial.println("RF: command rejected"); }
    }
    if (ok && !fwConfigSaveIfPending(&g_config)) {
        Serial.println("NVS: save failed, outputs disabled");
        ok = false;
    }
    if (ok && !sysBlePoll(&g_config, &g_session)) {
        Serial.println("BLE: event queue full");
    }
    ok = ok && !g_session.faultLatched;
    if (ok) {
        ok = sysWatchdogFeed();
    }
    if (!ok) {
        g_ready = false;
        g_session.faultLatched = true;
        if (!fwControllerCommonShutdown(&g_session, "subsystem failure")) {
            Serial.println("APP: shutdown output failure");
        }
    }
    delay(FW_LOOP_PERIOD_MS);
}
