#pragma once
#include "Types.h"
namespace Security {
using AlertCb = void (*)(const char* severity, const char* type, const char* message);
void      begin();
void      onAlert(AlertCb cb);
void      update();
Telemetry snapshot();
uint32_t  signature();     // changes whenever something worth an immediate cloud push changes
}
