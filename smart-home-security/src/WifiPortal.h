#pragma once
#include "Types.h"
namespace WifiPortal {
void begin();
void loop();        // call every loop(): web server, DNS, state machine, BOOT-button handling
bool connected();
}
