#include <operation/fw_controller_time.h>

#include <assert.h>
#include <stdint.h>

static const FwConfig *g_timeConfig = nullptr;
static uint32_t g_lastMs = 0U;
static uint32_t g_sessionRemainderMs = 0U;
static uint32_t g_pumpRemainderMs = 0U;
static uint32_t g_totalRemainderMs = 0U;
static bool g_active = false;
static bool g_pumping = false;

static void addElapsed(uint32_t elapsed, uint32_t *seconds, uint32_t *remainder)
{
    assert(seconds != nullptr);
    assert(remainder != nullptr);
    if ((seconds == nullptr) || (remainder == nullptr)) {
        return;
    }
    const uint64_t milliseconds = (uint64_t)*remainder + elapsed;
    const uint64_t total = (uint64_t)*seconds + milliseconds / 1000U;
    *seconds = total > UINT32_MAX ? UINT32_MAX : (uint32_t)total;
    *remainder = (uint32_t)(milliseconds % 1000U);
}

void fwControllerTimeInit(const FwConfig *config)
{
    assert(config != nullptr);
    assert(sizeof(uint32_t) == 4U);
    if (config == nullptr) { return; }
    g_timeConfig = config;
    g_lastMs = millis();
    g_sessionRemainderMs = 0U;
    g_pumpRemainderMs = 0U;
    g_totalRemainderMs = 0U;
    g_active = false;
    g_pumping = false;
}

void fwControllerTimeAccount(FwSession *session)
{
    assert(session != nullptr);
    assert(!g_pumping || g_active);
    if (session == nullptr) {
        return;
    }
    const uint32_t now = millis();
    const uint32_t elapsed = now - g_lastMs;
    g_lastMs = now;
    if (g_active) {
        addElapsed(elapsed, &session->currentSessionSeconds, &g_sessionRemainderMs);
        addElapsed(elapsed, &session->totalSessionSeconds, &g_totalRemainderMs);
    }
    if (g_pumping) {
        addElapsed(elapsed, &session->currentPumpingSeconds, &g_pumpRemainderMs);
    }
}

void fwControllerTimeOutputsChanged(FwSession *session)
{
    assert(session != nullptr);
    assert(!g_pumping || g_active);
    if (session == nullptr) {
        return;
    }
    fwControllerTimeAccount(session);
    const bool active = session->valveActive || session->pumpActive;
    if (g_active && !active) {
        session->lastSessionSeconds = session->currentSessionSeconds;
        session->currentSessionSeconds = 0U;
        session->currentPumpingSeconds = 0U;
        session->pumpLimitReached = false;
        g_sessionRemainderMs = 0U;
        g_pumpRemainderMs = 0U;
    }
    if ((g_timeConfig != nullptr) && !g_timeConfig->pumpTimeoutLatch && !session->pumpActive) {
        fwControllerTimeResetPump(session);
    }
    g_active = active;
    g_pumping = session->pumpActive;
}

void fwControllerTimeResetPump(FwSession *session)
{
    assert(session != nullptr);
    assert((session == nullptr) || !session->pumpActive);
    if ((session == nullptr) || session->pumpActive) {
        return;
    }
    session->currentPumpingSeconds = 0U;
    session->pumpLimitReached = false;
    g_pumpRemainderMs = 0U;
}
