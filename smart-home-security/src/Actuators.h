#pragma once
#include "Types.h"
namespace Actuators {
enum class Buzz : uint8_t { NONE = 0, SECURE, ENTRY, EXIT, DOOR_OPEN, GAS, FIRE };  // order = priority
void begin();
void update();                                   // non-blocking buzzer engine
void buzzer(Buzz p, bool force = false);
void buzzerStop();
void setRelay(bool on);                          // true = relay ON (IN driven to RELAY_ACTIVE_LEVEL)
bool relayOn();
}
