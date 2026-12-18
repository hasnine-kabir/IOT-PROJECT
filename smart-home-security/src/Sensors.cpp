#include "Sensors.h"
#include <DHT.h>

namespace Sensors {
namespace {

struct Deb {                      // tiny debouncer
  uint8_t pin = 0, raw = 0, stable = 0; uint32_t t = 0;
  void init(uint8_t p) { pin = p; pinMode(p, INPUT_PULLUP); raw = stable = digitalRead(p); t = millis(); }
  void update() {
    uint8_t r = digitalRead(pin);
    if (r != raw) { raw = r; t = millis(); }
    else if (r != stable && millis() - t >= DEBOUNCE_MS) stable = r;
  }
  bool is(uint8_t level) const { return stable == level; }
};

Deb hall[NUM_DOORS], flameIn, irOut, irInn, btnIn;
DHT dht(PIN_DHT, DHT11);

bool btnDown = false, longFired = false, shortPending = false, longPending = false; uint32_t btnT = 0;
int  gasVal = 0; uint32_t gasT = 0;
float temp = NAN, hum = NAN; bool dhtOk = false; uint8_t dhtFails = 0; uint32_t dhtT = 0;

void readGas() {
  uint32_t sum = 0;
  for (uint8_t i = 0; i < GAS_SAMPLES; i++) sum += analogRead(PIN_GAS_AO);
  gasVal = sum / GAS_SAMPLES;
}
}  // namespace

void begin() {
  for (uint8_t i = 0; i < NUM_DOORS; i++) hall[i].init(PIN_HALL[i]);
  flameIn.init(PIN_FLAME); irOut.init(PIN_IR_OUTSIDE); irInn.init(PIN_IR_INSIDE); btnIn.init(PIN_CHECK_BTN);
  analogReadResolution(12);
  analogSetPinAttenuation(PIN_GAS_AO, ADC_11db);
  dht.begin(); readGas();
}

void update() {
  for (auto& h : hall) h.update();
  flameIn.update(); irOut.update(); irInn.update(); btnIn.update();

  // --- Button: short press on release, long press while held
  bool down = btnIn.is(BUTTON_ACTIVE_LEVEL);
  if (down && !btnDown)                                            { btnDown = true; btnT = millis(); longFired = false; }
  else if (down && btnDown && !longFired && millis() - btnT >= BTN_LONG_MS) { longFired = true; longPending = true; }
  else if (!down && btnDown)                                       { btnDown = false; if (!longFired) shortPending = true; }

  // --- Gas every 200 ms
  if (millis() - gasT >= 200) { gasT = millis(); readGas(); }

  // --- DHT11 every 2.5 s
  if (millis() - dhtT >= 2500) {
    dhtT = millis();
    float t = dht.readTemperature(), h = dht.readHumidity();
    if (!isnan(t) && !isnan(h)) { temp = t; hum = h; dhtOk = true; dhtFails = 0; }
    else if (++dhtFails >= 5) dhtOk = false;
  }
}

bool irOutside()        { return irOut.is(IR_ACTIVE_LEVEL); }
bool irInside()         { return irInn.is(IR_ACTIVE_LEVEL); }
bool buttonShortPress() { bool r = shortPending; shortPending = false; return r; }
bool buttonLongPress()  { bool r = longPending;  longPending = false;  return r; }
bool doorClosed(uint8_t i) { return hall[i].is(HALL_CLOSED_LEVEL); }
bool flame()            { return flameIn.is(FLAME_ACTIVE_LEVEL); }
int  gasRaw()           { return gasVal; }
bool gasWarmingUp()     { return millis() < GAS_WARMUP_MS; }
bool dhtValid()         { return dhtOk; }
float temperature()     { return temp; }
float humidity()        { return hum; }
}  // namespace Sensors
