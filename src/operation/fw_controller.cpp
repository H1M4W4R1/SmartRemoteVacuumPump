#include <operation/fw_controller.h>

#include <assert.h>

#include <operation/fw_controller_common.h>
#include <operation/fw_controller_common_adaptive.h>
#include <operation/fw_controller_modes.h>
#include <operation/fw_controller_time.h>
#include <operation/fw_config.h>
#include <systems/sys_pressure.h>


static bool fwControllerModeIsCurrent(FwMode mode)
{
    assert(mode >= FW_MODE_MANUAL);
    assert(mode <= FW_MODE_CURRENT_ADAPTIVE);
    return (mode == FW_MODE_CURRENT_HYSTERESIS) || (mode == FW_MODE_CURRENT_ADAPTIVE);
}

static bool fwControllerModeIsVirtualActive(FwMode mode)
{
    assert(mode >= FW_MODE_MANUAL);
    assert(mode <= FW_MODE_CURRENT_ADAPTIVE);
    return (mode == FW_MODE_TARGET_HYSTERESIS) || (mode == FW_MODE_TARGET_ADAPTIVE);
}

bool fwControllerTargetInRange(int32_t pressureHpa)
{
    assert(FW_MIN_TARGET_HPA <= 0);
    assert(FW_MAX_TARGET_HPA > FW_MIN_TARGET_HPA);
    return pressureHpa >= FW_MIN_TARGET_HPA && pressureHpa <= FW_MAX_TARGET_HPA;
}

bool fwControllerCaptureCurrentPressure(FwSession *session)
{
    assert(session != nullptr);
    assert((session == nullptr) || (session->currentPressureHpa > -2000L));
    if ((session == nullptr) || !session->pressureValid || session->faultLatched) {
        return false;
    }
    if (!fwControllerTargetInRange(session->currentPressureHpa)) {
        return false;
    }
    fwControllerCommonAdaptiveInvalidate();
    session->currentPreloadActive = false;
    session->currentHoldPressureHpa = session->currentPressureHpa;
    session->currentHoldPressureValid = true;
    Serial.printf("CTRL: current hold captured pressure_hPa=%ld\n", session->currentHoldPressureHpa);
    return true;
}

bool fwControllerSetPump(FwSession *session, bool active, bool manual)
{
    bool ok = false;
    assert(session != nullptr);
    assert((active == true) || (active == false));
    if (session == nullptr) {
        return false;
    }
    if (active && (session->faultLatched || !session->pressureValid || session->pumpLimitReached)) {
        return false;
    }
    session->pumpActive = active;
    ok = fwControllerCommonSetPumpDutyX1000(active ? 1000L : 0L);
    if (!ok) {
        return false;
    }
    if (manual && !active) {
        session->temporaryPumpDisabled = true;
    }
    if (manual && active) {
        session->temporaryPumpDisabled = false;
    }
    Serial.printf("CTRL: pump=%u manual=%u temporary_disabled=%u\n",
        active ? 1U : 0U, manual ? 1U : 0U, session->temporaryPumpDisabled ? 1U : 0U);
    return fwControllerCommonApplyOutputs(session);
}

bool fwControllerSetTargetPressure(FwConfig *config, FwSession *session, int32_t targetHpa)
{
    assert(config != nullptr);
    assert(session != nullptr);
    if ((config == nullptr) || (session == nullptr) || !fwControllerTargetInRange(targetHpa)) {
        return false;
    }
    if (fwControllerModeIsCurrent(config->mode)) {
        if (session->pumpActive && !fwControllerSetPump(session, false, false)) {
            return false;
        }
        fwControllerCommonAdaptiveInvalidate();
        session->currentPreloadActive = false;
        session->currentHoldPressureHpa = targetHpa;
        session->currentHoldPressureValid = true;
    }
    config->targetPressureHpa = targetHpa;
    return true;
}

bool fwControllerSetPumpCommand(const FwConfig *config, FwSession *session, bool active)
{
    assert(config != nullptr);
    assert(session != nullptr);
    if ((config == nullptr) || (session == nullptr)) {
        return false;
    }
    fwControllerTimeAccount(session);
    if (active && (config->calibrationActive || session->faultLatched || !session->pressureValid
        || session->pumpLimitReached || (session->currentSessionSeconds >= config->maxSessionSeconds)
        || (session->currentPumpingSeconds >= config->maxPumpingSeconds))) {
        return false;
    }
    const bool currentMode = fwControllerModeIsCurrent(config->mode);
    if (currentMode && active && session->currentHoldPressureValid) {
        if (!session->valveActive) {
            return false;
        }
        session->temporaryPumpDisabled = false;
        return true;
    }
    // Keep the hysteresis state, PWM and PID history on duplicate starts.
    if (active && fwControllerModeIsVirtualActive(config->mode) && session->valveActive
        && !session->temporaryPumpDisabled) {
        if (session->pumpActive && fwControllerCommonPressureReached(config, session->currentPressureHpa)) {
            return fwControllerSetPump(session, false, false);
        }
        return true;
    }
    if (currentMode && !active && session->currentPreloadActive && session->pumpActive) {
        if (!fwControllerCaptureCurrentPressure(session)) {
            return false;
        }
        session->temporaryPumpDisabled = false;
        return fwControllerSetPump(session, false, false);
    }
    fwControllerCommonAdaptiveInvalidate();
    if (active && !session->valveActive) {
        session->valveActive = true;
    }
    if (currentMode) {
        session->currentPreloadActive = active;
    }
    if (active && !currentMode && (config->mode != FW_MODE_MANUAL)
        && fwControllerCommonPressureReached(config, session->currentPressureHpa)) {
        // Arm maintenance without pulsing the motor. One-shot is already complete.
        session->temporaryPumpDisabled = false;
        return fwControllerSetPump(session, false, false);
    }
    return fwControllerSetPump(session, active, true);
}

bool fwControllerSetValve(const FwConfig *config, FwSession *session, bool active)
{
    bool ok = false;
    assert(session != nullptr);
    assert((active == true) || (active == false));
    if ((config == nullptr) || (session == nullptr)) {
        return false;
    }
    fwControllerTimeAccount(session);
    fwControllerCommonAdaptiveInvalidate();
    if (active && (config->calibrationActive || session->faultLatched || !session->pressureValid
        || (session->currentSessionSeconds >= config->maxSessionSeconds))) {
        return false;
    }
    session->valveActive = active;
    if (!active) {
        session->temporaryPumpDisabled = fwControllerModeIsVirtualActive(config->mode);
        session->currentPreloadActive = false;
        session->currentHoldPressureValid = false;
    }
    if (!active && session->pumpActive) {
        session->pumpActive = false;
        ok = fwControllerCommonSetPumpDutyX1000(0L);
        if (!ok) {
            return false;
        }
        Serial.println("CTRL: pump hold, valve unlocked");
    }
    Serial.printf("CTRL: valve=%u\n", active ? 1U : 0U);
    return fwControllerCommonApplyOutputs(session);
}

static bool fwControllerUpdatePressureStats(FwSession *session, int32_t pressureHpa)
{
    bool active = false;
    assert(session != nullptr);
    assert(pressureHpa > -2000L);
    if (session == nullptr) {
        return false;
    }
    session->currentPressureHpa = pressureHpa;
    active = session->pumpActive || session->valveActive;
    if (!active) {
        session->minPressureHpa = pressureHpa;
        session->maxPressureHpa = pressureHpa;
        return true;
    }
    if (pressureHpa < session->minPressureHpa) {
        session->minPressureHpa = pressureHpa;
    }
    if (pressureHpa > session->maxPressureHpa) {
        session->maxPressureHpa = pressureHpa;
    }
    return true;
}

static bool fwControllerAutomatic(FwConfig *config, FwSession *session, int32_t pressureHpa)
{
    assert(config != nullptr);
    assert(session != nullptr);
    if ((config == nullptr) || (session == nullptr)) {
        return false;
    }
    if (config->mode == FW_MODE_TARGET_ADAPTIVE) {
        return fwControllerTargetAdaptivePoll(config, session, pressureHpa);
    }
    if (config->mode == FW_MODE_CURRENT_ADAPTIVE) {
        return fwControllerCurrentAdaptivePoll(config, session, pressureHpa);
    }
    if (config->mode == FW_MODE_TARGET_HYSTERESIS) {
        return fwControllerTargetHysteresisPoll(config, session, pressureHpa);
    }
    if (config->mode == FW_MODE_CURRENT_HYSTERESIS) {
        return fwControllerCurrentHysteresisPoll(config, session, pressureHpa);
    }
    if (config->mode == FW_MODE_TARGET_ONESHOT) {
        return fwControllerTargetOneshotPoll(config, session, pressureHpa);
    }
    return true;
}

bool fwControllerCheckLimits(const FwConfig *config, FwSession *session)
{
    assert(config != nullptr);
    assert(session != nullptr);
    if ((config == nullptr) || (session == nullptr)) {
        return false;
    }
    fwControllerTimeAccount(session);
    if ((session->valveActive || session->pumpActive)
        && (session->currentSessionSeconds >= config->maxSessionSeconds)) {
        const bool ok = fwControllerCommonShutdown(session, "max session time");
        session->temporaryPumpDisabled = fwControllerModeIsVirtualActive(config->mode);
        return ok;
    }
    if ((session->pumpActive || (session->currentPumpingSeconds > 0U))
        && !session->pumpLimitReached && (session->currentPumpingSeconds >= config->maxPumpingSeconds)) {
        session->pumpLimitReached = config->pumpTimeoutLatch;
        session->currentPreloadActive = false;
        // The timeout latch blocks starts independently of an operator pause.
        return fwControllerSetPump(session, false, false);
    }
    return true;
}

static bool fwControllerRemotePumpActive(const FwConfig *config, const FwSession *session)
{
    assert(config != nullptr);
    assert(session != nullptr);
    if ((config == nullptr) || (session == nullptr)) {
        return false;
    }
    // A maintained target remains active between automatic motor runs.
    const bool maintainingCurrent = fwControllerModeIsCurrent(config->mode)
        && session->valveActive && session->currentHoldPressureValid && !session->currentPreloadActive;
    if (maintainingCurrent || fwControllerModeIsVirtualActive(config->mode)) {
        return !session->temporaryPumpDisabled;
    }
    return fwControllerManualRemotePumpActive(session);
}

bool fwControllerHandleRf(FwConfig *config, FwSession *session, SysRfButton button)
{
    bool ok = true;
    bool remotePumpActive = false;
    assert(config != nullptr);
    assert(session != nullptr);
    if ((config == nullptr) || (session == nullptr)) {
        return false;
    }
    if ((button == SYS_RF_BUTTON_A) && !config->pumpRemoteDisabled) {
        remotePumpActive = fwControllerRemotePumpActive(config, session);
        if (remotePumpActive) {
            ok = fwControllerSetPumpCommand(config, session, false);
            if (ok) { Serial.println("RF: button A accepted, motor stopped"); }
            return ok;
        }
        ok = fwControllerSetPumpCommand(config, session, true);
        if (ok) {
            Serial.println("RF: button A accepted, start or resume");
        }
    }
    if ((button == SYS_RF_BUTTON_B) && !config->valveRemoteDisabled) {
        ok = fwControllerSetValve(config, session, !session->valveActive) && ok;
        Serial.println("RF: button B accepted, valve toggle");
    }
    if ((button != SYS_RF_BUTTON_NONE) && !ok) {
        Serial.println("RF: command output apply failed");
    }
    return ok;
}

bool fwControllerRunCalibration(FwConfig *config, FwSession *session)
{
    bool ok = false;
    assert(config != nullptr);
    assert(session != nullptr);
    if ((config == nullptr) || (session == nullptr)) {
        return false;
    }
    ok = fwControllerCommonShutdown(session, "calibration");
    session->temporaryPumpDisabled = fwControllerModeIsVirtualActive(config->mode);
    if (!ok) {
        return false;
    }
    delay(2000);
    ok = sysPressureCalibrate(config);
    config->calibrationActive = false;
    return ok;
}

bool fwControllerInit(FwConfig *config, FwSession *session)
{
    bool ok = false;
    assert(config != nullptr);
    assert(session != nullptr);
    if ((config == nullptr) || (session == nullptr)) {
        return false;
    }
    fwControllerTimeInit(config);
    if (!config->calibrated) {
        Serial.println("CTRL: no calibration found, auto-calibrating with valve open");
        ok = fwControllerRunCalibration(config, session);
        if (!ok) {
            Serial.println("CTRL: auto-calibration failed, startup blocked");
            return false;
        }
    }
    return fwControllerCommonApplyOutputs(session);
}

bool fwControllerPoll(FwConfig *config, FwSession *session)
{
    bool ok = false;
    int32_t pressureHpa = 0L;
    int32_t adcMv = 0L;
    assert(config != nullptr);
    assert(session != nullptr);
    if ((config == nullptr) || (session == nullptr)) {
        return false;
    }
    if (session->faultLatched) {
        if (!fwControllerCommonShutdown(session, "fault latched")) {
            Serial.println("CTRL: shutdown output failure");
        }
        return false;
    }
    if (config->calibrationActive) {
        ok = fwControllerRunCalibration(config, session);
        if (!ok) {
            session->faultLatched = true;
            return false;
        }
    }
    ok = sysPressureReadHpa(config, &pressureHpa, &adcMv);
    session->pressureValid = ok;
    if (!ok) {
        session->faultLatched = true;
        const bool stopped = fwControllerCommonShutdown(session, "invalid pressure sensor");
        if (!stopped) { Serial.println("CTRL: shutdown output failure"); }
        return false;
    }
    ok = fwControllerUpdatePressureStats(session, pressureHpa);
    fwControllerTimeAccount(session);
    const bool limitReached = (session->currentSessionSeconds >= config->maxSessionSeconds)
        || (session->currentPumpingSeconds >= config->maxPumpingSeconds);
    ok = fwControllerCheckLimits(config, session) && ok;
    if (ok && !limitReached && !session->pumpLimitReached && (config->mode != FW_MODE_MANUAL)) {
        if (session->currentPreloadActive && session->valveActive) {
            ok = fwControllerSetPump(session, true, false);
        } else {
            ok = fwControllerAutomatic(config, session, pressureHpa);
        }
    }
    return ok;
}
