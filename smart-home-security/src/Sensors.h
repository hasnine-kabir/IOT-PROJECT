#pragma once
#include "Types.h"
namespace Sensors {
void  begin();
void  update();                 // call every loop()
bool  irOutside();             // debounced: true while the OUTSIDE IR sensor sees something
bool  irInside();              // debounced: true while the INSIDE  IR sensor sees something
bool  doorClosed(uint8_t i);
bool  flame();
int   gasRaw();
bool  gasWarmingUp();
bool  dhtValid();
float temperature();
float humidity();
bool  buttonShortPress();       // true once
bool  buttonLongPress();        // true once
}
