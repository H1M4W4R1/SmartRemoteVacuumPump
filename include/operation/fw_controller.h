#pragma once

#include <Arduino.h>

#include <operation/fw_state.h>
#include <systems/sys_rf.h>

bool fwControllerInit(FwConfig *config, FwSession *session);
bool fwControllerPoll(FwConfig *config, FwSession *session);
bool fwControllerCheckLimits(const FwConfig *config, FwSession *session);
bool fwControllerHandleRf(FwConfig *config, FwSession *session, SysRfButton button);
bool fwControllerSetPump(FwSession *session, bool active, bool manual);
bool fwControllerSetPumpCommand(const FwConfig *config, FwSession *session, bool active);
bool fwControllerSetValve(const FwConfig *config, FwSession *session, bool active);
bool fwControllerRunCalibration(FwConfig *config, FwSession *session);
bool fwControllerCaptureCurrentPressure(FwSession *session);
bool fwControllerTargetInRange(int32_t pressureHpa);
bool fwControllerSetTargetPressure(FwConfig *config, FwSession *session, int32_t targetHpa);
