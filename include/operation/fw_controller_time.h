#pragma once

#include <operation/fw_state.h>

void fwControllerTimeInit(const FwConfig *config);
void fwControllerTimeResetPump(FwSession *session);
void fwControllerTimeAccount(FwSession *session);
void fwControllerTimeOutputsChanged(FwSession *session);
