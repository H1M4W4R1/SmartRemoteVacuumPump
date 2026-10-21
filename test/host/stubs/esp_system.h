#pragma once
constexpr int ESP_RST_POWERON = 1;
namespace mock { inline int resetReason = ESP_RST_POWERON; }
inline int esp_reset_reason() { return mock::resetReason; }
