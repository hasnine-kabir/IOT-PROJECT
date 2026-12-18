#include "Actuators.h"

namespace Actuators {
namespace {
struct Pat { uint16_t on, off; uint8_t cycles; };      // cycles 0 = continuous
const Pat PAT[] = { {0,0,0}, {900,100,1}, {150,120,2}, {450,100,1}, {200,200,4}, {300,200,0}, {120,120,0} };   // NONE,SECURE,ENTRY(2 beeps),EXIT(1 medium),DOOR_OPEN,GAS,FIRE
Buzz cur = Buzz::NONE; uint32_t startMs = 0; bool relay = false;
inline uint8_t inv(uint8_t l) { return l == HIGH ? LOW : HIGH; }
}

void begin() {
  pinMode(PIN_BUZZER, OUTPUT); digitalWrite(PIN_BUZZER, inv(BUZZER_ACTIVE_LEVEL));
  digitalWrite(PIN_LOAD_RELAY, inv(RELAY_ACTIVE_LEVEL));   // set OFF level before enabling output (no boot click)
  pinMode(PIN_LOAD_RELAY, OUTPUT); setRelay(false);
}

void buzzer(Buzz p, bool force) {
  if (p == cur) return;
  if (!force && p < cur) return;
  cur = p; startMs = millis();
}
void buzzerStop() { cur = Buzz::NONE; }

void setRelay(bool on) {
  relay = on;
  digitalWrite(PIN_LOAD_RELAY, on ? RELAY_ACTIVE_LEVEL : inv(RELAY_ACTIVE_LEVEL));
}
bool relayOn() { return relay; }

void update() {
  if (cur == Buzz::NONE) { digitalWrite(PIN_BUZZER, inv(BUZZER_ACTIVE_LEVEL)); return; }
  const Pat& p = PAT[(uint8_t)cur];
  uint32_t e = millis() - startMs, period = p.on + p.off;
  if (p.cycles && e >= period * p.cycles) { cur = Buzz::NONE; digitalWrite(PIN_BUZZER, inv(BUZZER_ACTIVE_LEVEL)); return; }
  digitalWrite(PIN_BUZZER, (e % period) < p.on ? BUZZER_ACTIVE_LEVEL : inv(BUZZER_ACTIVE_LEVEL));
}
}  // namespace Actuators
