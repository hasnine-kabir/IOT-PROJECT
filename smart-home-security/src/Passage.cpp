#include "Passage.h"
#include "Sensors.h"

namespace Passage {
namespace {
enum class S : uint8_t { IDLE, OUT_FIRST, IN_FIRST, WAIT_CLEAR };
S st = S::IDLE;
uint32_t tFirst = 0, tLastActive = 0, tDone = 0;
bool pOut = false, pIn = false;

void settle(uint32_t now) { st = S::WAIT_CLEAR; tDone = now; tLastActive = now; }
}

Dir poll() {
  uint32_t now = millis();
  bool o = Sensors::irOutside(), i = Sensors::irInside();
  bool oRise = o && !pOut, iRise = i && !pIn;
  pOut = o; pIn = i;
  Dir r = Dir::NONE;

  switch (st) {
    case S::IDLE:
      if ((oRise && i) || (iRise && o) || (oRise && iRise)) {          // both at once / one already blocked: ambiguous
        Serial.println("[PASS] both sensors at once - ignored");
        settle(now);
      } else if (oRise) { st = S::OUT_FIRST; tFirst = now; Serial.println("[PASS] outside sensor triggered first..."); }
      else if (iRise)   { st = S::IN_FIRST;  tFirst = now; Serial.println("[PASS] inside sensor triggered first..."); }
      break;

    case S::OUT_FIRST:
      if (iRise)                              { r = Dir::ENTRY; Serial.printf("[PASS] ENTRY (outside -> inside, %lu ms)\n", (unsigned long)(now - tFirst)); settle(now); }
      else if (now - tFirst > PASS_WINDOW_MS) { Serial.println("[PASS] no 2nd sensor - ignored (turned back?)"); settle(now); }
      break;

    case S::IN_FIRST:
      if (oRise)                              { r = Dir::EXIT;  Serial.printf("[PASS] EXIT (inside -> outside, %lu ms)\n", (unsigned long)(now - tFirst)); settle(now); }
      else if (now - tFirst > PASS_WINDOW_MS) { Serial.println("[PASS] no 2nd sensor - ignored (turned back?)"); settle(now); }
      break;

    case S::WAIT_CLEAR:                       // wait until both sensors are free, then cool down
      if (o || i) tLastActive = now;
      else if (now - tLastActive >= PASS_CLEAR_MS && now - tDone >= PASS_COOLDOWN_MS) st = S::IDLE;
      break;
  }
  return r;
}
}  // namespace Passage
