#include <operation/fw_state.h>

#include <Preferences.h>
#include <assert.h>

#include <operation/fw_config.h>

static Preferences g_prefs;

static bool fwConfigApplyDefaults(FwConfig *config)
{
    assert(config != nullptr);
    assert(FW_DEFAULT_MAX_SESSION_SECONDS > 0UL);
    if (config == nullptr) {
        return false;
    }
    config->maxSessionSeconds = FW_DEFAULT_MAX_SESSION_SECONDS;
    config->maxPumpingSeconds = FW_DEFAULT_MAX_PUMPING_SECONDS;
    config->pumpTimeoutLatch = true;
    config->mode = FW_MODE_MANUAL;
    config->pumpRemoteDisabled = false;
    config->valveRemoteDisabled = false;
    config->rfDebounceMs = FW_DEFAULT_RF_DEBOUNCE_MS;
    config->targetPressureHpa = -500L;
    config->defaultOn = false;
    config->calibrationActive = false;
    config->pressureDeadzoneHpa = FW_DEFAULT_PRESSURE_DEADZONE_HPA;
    config->dividerMultiplierX1000 = FW_DEFAULT_DIVIDER_MULTIPLIER_X1000;
    config->calibrated = false;
    config->savePending = false;
    return true;
}

bool fwStateInit(FwConfig *config, FwSession *session)
{
    bool ok = false;
    assert(config != nullptr);
    assert(session != nullptr);
    if ((config == nullptr) || (session == nullptr)) {
        return false;
    }
    ok = fwConfigLoad(config);
    if (!ok) {
        return false;
    }
    *session = {};
    session->pumpActive = false;
    session->valveActive = false;
    session->temporaryPumpDisabled = false;
    session->currentSessionSeconds = 0UL;
    session->currentPumpingSeconds = 0UL;
    session->lastSessionSeconds = 0UL;
    session->totalSessionSeconds = 0UL;
    session->currentPressureHpa = 0L;
    session->minPressureHpa = 0L;
    session->maxPressureHpa = 0L;
    session->currentHoldPressureHpa = 0L;
    session->currentHoldPressureValid = false;
    return true;
}

bool fwConfigLoad(FwConfig *config)
{
    bool ok = false;
    assert(config != nullptr);
    assert(FW_DEFAULT_PRESSURE_DEADZONE_HPA > 0L);
    if (config == nullptr) {
        return false;
    }
    ok = fwConfigApplyDefaults(config);
    if (!ok) {
        return false;
    }
    ok = g_prefs.begin("ost-rsp", true);
    if (!ok) {
        Serial.println("NVS: read namespace open failed, using defaults");
        return true;
    }
    config->defaultOn = g_prefs.getBool("default_on", config->defaultOn);
    const uint32_t debounceMs = g_prefs.getUInt("rf_debounce_ms", config->rfDebounceMs);
    if ((debounceMs >= FW_MIN_RF_DEBOUNCE_MS) && (debounceMs <= FW_MAX_RF_DEBOUNCE_MS)) {
        config->rfDebounceMs = debounceMs;
    }
    config->pressureDeadzoneHpa = g_prefs.getInt("deadzone", config->pressureDeadzoneHpa);
    config->dividerMultiplierX1000 = g_prefs.getInt("div_x1000", config->dividerMultiplierX1000);
    config->calibrated = g_prefs.getBool("cal_ok", false)
        && (g_prefs.getUInt("cal_rev", 0U) == 1U);
    config->savePending = false;
    g_prefs.end();
    if ((config->pressureDeadzoneHpa < FW_MIN_PRESSURE_DEADZONE_HPA)
        || (config->pressureDeadzoneHpa > FW_MAX_PRESSURE_DEADZONE_HPA)
        || (config->dividerMultiplierX1000 < FW_MIN_DIVIDER_X1000)
        || (config->dividerMultiplierX1000 > FW_MAX_DIVIDER_X1000)) {
        Serial.println("NVS: invalid stored configuration, startup blocked");
        return false;
    }
    return true;
}

bool fwConfigSetRfDebounce(FwConfig *config, uint32_t debounceMs)
{
    assert(config != nullptr);
    assert(FW_MIN_RF_DEBOUNCE_MS <= FW_MAX_RF_DEBOUNCE_MS);
    if ((config == nullptr) || (debounceMs < FW_MIN_RF_DEBOUNCE_MS)
        || (debounceMs > FW_MAX_RF_DEBOUNCE_MS)) {
        return false;
    }
    if (config->rfDebounceMs == debounceMs) {
        return true;
    }
    if (!g_prefs.begin("ost-rsp", false)) {
        return false;
    }
    const bool saved = g_prefs.putUInt("rf_debounce_ms", debounceMs) == sizeof(debounceMs);
    g_prefs.end();
    if (saved) {
        config->rfDebounceMs = debounceMs;
    }
    return saved;
}

bool fwConfigSave(const FwConfig *config)
{
    bool ok = false;
    assert(config != nullptr);
    assert(FW_DEFAULT_MAX_PUMPING_SECONDS > 0UL);
    if (config == nullptr) {
        return false;
    }
    ok = g_prefs.begin("ost-rsp", false);
    if (!ok) {
        Serial.println("NVS: write namespace open failed");
        return false;
    }
    // Invalidate the calibration first; an interrupted multi-key save must not
    // leave a new multiplier paired with an old valid flag.
    ok = g_prefs.putBool("cal_ok", false) > 0U;
    ok = (g_prefs.putBool("default_on", config->defaultOn) > 0U) && ok;
    ok = (g_prefs.putInt("deadzone", config->pressureDeadzoneHpa) > 0U) && ok;
    ok = (g_prefs.putInt("div_x1000", config->dividerMultiplierX1000) > 0U) && ok;
    ok = (g_prefs.putUInt("cal_rev", 1U) > 0U) && ok;
    if (ok) {
        ok = g_prefs.putBool("cal_ok", config->calibrated) > 0U;
    }
    g_prefs.end();
    return ok;
}

bool fwConfigRequestSave(FwConfig *config)
{
    assert(config != nullptr);
    assert(FW_DEFAULT_PRESSURE_DEADZONE_HPA > 0L);
    if (config == nullptr) {
        return false;
    }
    config->savePending = true;
    return true;
}

bool fwConfigSaveIfPending(FwConfig *config)
{
    bool ok = false;
    assert(config != nullptr);
    assert(FW_DEFAULT_MAX_SESSION_SECONDS > 0UL);
    if (config == nullptr) {
        return false;
    }
    if (!config->savePending) {
        return true;
    }
    ok = fwConfigSave(config);
    if (ok) {
        config->savePending = false;
        Serial.println("NVS: pending config saved");
    }
    return ok;
}

bool fwPressureCalibrationSave(FwConfig *config, int32_t dividerMultiplierX1000)
{
    bool ok = false;
    assert(config != nullptr);
    assert(dividerMultiplierX1000 > 0L);
    if ((config == nullptr) || (dividerMultiplierX1000 <= 0L)) {
        return false;
    }
    if ((dividerMultiplierX1000 < FW_MIN_DIVIDER_X1000)
        || (dividerMultiplierX1000 > FW_MAX_DIVIDER_X1000)) {
        return false;
    }
    FwConfig candidate = *config;
    candidate.dividerMultiplierX1000 = dividerMultiplierX1000;
    candidate.calibrated = true;
    ok = fwConfigSave(&candidate);
    if (ok) {
        *config = candidate;
    }
    return ok;
}

const char *fwModeToText(FwMode mode)
{
    assert(mode >= FW_MODE_MANUAL);
    assert(mode <= FW_MODE_CURRENT_ADAPTIVE);
    if (mode == FW_MODE_TARGET_HYSTERESIS) {
        return "target_hysteresis";
    }
    if (mode == FW_MODE_TARGET_ONESHOT) {
        return "target_oneshot";
    }
    if (mode == FW_MODE_TARGET_ADAPTIVE) {
        return "target_adaptive";
    }
    if (mode == FW_MODE_CURRENT_HYSTERESIS) {
        return "current_hysteresis";
    }
    if (mode == FW_MODE_CURRENT_ADAPTIVE) {
        return "current_adaptive";
    }
    return "manual";
}

bool fwModeFromText(const char *text, FwMode *mode)
{
    assert(text != nullptr);
    assert(mode != nullptr);
    if ((text == nullptr) || (mode == nullptr)) {
        return false;
    }
    if (strcmp(text, "manual") == 0) {
        *mode = FW_MODE_MANUAL;
        return true;
    }
    if ((strcmp(text, "target_hysteresis") == 0) || (strcmp(text, "automatic") == 0)) {
        *mode = FW_MODE_TARGET_HYSTERESIS;
        return true;
    }
    if (strcmp(text, "target_oneshot") == 0) {
        *mode = FW_MODE_TARGET_ONESHOT;
        return true;
    }
    if (strcmp(text, "target_adaptive") == 0) {
        *mode = FW_MODE_TARGET_ADAPTIVE;
        return true;
    }
    if (strcmp(text, "current_hysteresis") == 0) {
        *mode = FW_MODE_CURRENT_HYSTERESIS;
        return true;
    }
    if (strcmp(text, "current_adaptive") == 0) {
        *mode = FW_MODE_CURRENT_ADAPTIVE;
        return true;
    }
    return false;
}
