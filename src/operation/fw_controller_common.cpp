#include <operation/fw_controller_common.h>

#include <assert.h>

#include <systems/sys_outputs.h>
#include <operation/fw_controller_time.h>

static int32_t g_pumpDutyX1000 = 1000L;

bool fwControllerCommonSetPumpDutyX1000(int32_t dutyX1000)
{
    assert(dutyX1000 >= 0L);
    assert(dutyX1000 <= 1000L);
    if ((dutyX1000 < 0L) || (dutyX1000 > 1000L)) {
        return false;
    }
    g_pumpDutyX1000 = dutyX1000;
    return true;
}

int32_t fwControllerCommonPumpDutyX1000(void)
{
    assert(g_pumpDutyX1000 >= 0L);
    assert(g_pumpDutyX1000 <= 1000L);
    return g_pumpDutyX1000;
}

bool fwControllerCommonApplyOutputs(FwSession *session)
{
    bool ok = false;
    assert(session != nullptr);
    assert(g_pumpDutyX1000 >= 0L);
    assert(g_pumpDutyX1000 <= 1000L);
    if (session == nullptr) {
        return false;
    }
    if (session->faultLatched) {
        session->pumpActive = false;
        session->valveActive = false;
    }
    if (!session->valveActive || session->pumpLimitReached) {
        session->pumpActive = false;
    }
    // Close before driving the motor and stop PWM before opening.
    if (session->pumpActive) {
        ok = sysOutputsSetValve(true);
        ok = sysOutputsSetPumpDutyX1000(ok ? g_pumpDutyX1000 : 0L) && ok;
    } else {
        ok = sysOutputsSetPumpDutyX1000(0L);
        ok = sysOutputsSetValve(session->valveActive) && ok;
    }
    if (!ok) {
        session->faultLatched = true;
        session->pumpActive = false;
        session->valveActive = false;
        const bool pumpStopped = sysOutputsSetPump(false);
        const bool valveOpened = sysOutputsSetValve(false);
        if (!pumpStopped || !valveOpened) {
            Serial.println("CTRL: emergency output failure");
        }
    }
    fwControllerTimeOutputsChanged(session);
    return ok;
}

bool fwControllerCommonHoldIfValveUnlocked(FwSession *session)
{
    bool ok = false;
    assert(session != nullptr);
    assert(fwControllerCommonPumpDutyX1000() >= 0L);
    if (session == nullptr) {
        return false;
    }
    if (session->valveActive) {
        return true;
    }
    if (session->pumpActive) {
        Serial.println("CTRL: pump hold, valve unlocked");
    }
    session->pumpActive = false;
    ok = fwControllerCommonSetPumpDutyX1000(0L);
    return fwControllerCommonApplyOutputs(session) && ok;
}

bool fwControllerCommonShutdown(FwSession *session, const char *reason)
{
    bool ok = false;
    assert(session != nullptr);
    assert(reason != nullptr);
    if ((session == nullptr) || (reason == nullptr)) {
        return false;
    }
    Serial.printf("CTRL: shutdown, reason=%s\n", reason);
    session->pumpActive = false;
    session->valveActive = false;
    session->temporaryPumpDisabled = true;
    session->currentPreloadActive = false;
    session->currentHoldPressureValid = false;
    ok = fwControllerCommonSetPumpDutyX1000(0L);
    return fwControllerCommonApplyOutputs(session) && ok;
}

int32_t fwControllerCommonClampInt32(int32_t value, int32_t minimum, int32_t maximum)
{
    assert(minimum <= maximum);
    assert(maximum > -2147483000L);
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

int32_t fwControllerCommonPressureError(int32_t pressureHpa, int32_t targetHpa)
{
    assert((pressureHpa > -2000L) && (pressureHpa < 2000L));
    assert((targetHpa > -2000L) && (targetHpa < 2000L));
    // Positive error requests pumping. A zero target uses the vacuum port.
    return (targetHpa > 0L) ? (targetHpa - pressureHpa) : (pressureHpa - targetHpa);
}

bool fwControllerCommonPressureReached(const FwConfig *config, int32_t pressureHpa)
{
    assert(config != nullptr);
    assert(pressureHpa > -2000L);
    if (config == nullptr) {
        return false;
    }
    return fwControllerCommonPressureReachedAt(config, pressureHpa, config->targetPressureHpa);
}

bool fwControllerCommonPressureBelowRestart(const FwConfig *config, int32_t pressureHpa)
{
    assert(config != nullptr);
    assert(pressureHpa < 2000L);
    if (config == nullptr) {
        return false;
    }
    return fwControllerCommonPressureBelowRestartAt(config, pressureHpa, config->targetPressureHpa);
}

bool fwControllerCommonPressureReachedAt(const FwConfig *config, int32_t pressureHpa, int32_t targetHpa)
{
    assert(config != nullptr);
    assert(pressureHpa > -2000L);
    if (config == nullptr) {
        return false;
    }
    assert(config->pressureDeadzoneHpa >= 0L);
    return fwControllerCommonPressureError(pressureHpa, targetHpa) <= 0L;
}

bool fwControllerCommonPressureBelowRestartAt(const FwConfig *config, int32_t pressureHpa, int32_t targetHpa)
{
    assert(config != nullptr);
    assert(pressureHpa < 2000L);
    if (config == nullptr) {
        return false;
    }
    assert(config->pressureDeadzoneHpa >= 0L);
    return fwControllerCommonPressureError(pressureHpa, targetHpa) > config->pressureDeadzoneHpa;
}
