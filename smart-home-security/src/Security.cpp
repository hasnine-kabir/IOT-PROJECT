#include "Security.h"
#include "Sensors.h"
#include "Actuators.h"
#include "Passage.h"
#include <Preferences.h>

namespace Security {
namespace {
using Actuators::Buzz;
Telemetry T;
AlertCb cb = nullptr;
bool fireActive = false, gasActive = false;
bool latched = false, lFire = false, lGas = false, hazardBuzz = false;
bool autoCheckPending = false; uint32_t exitAt = 0;
Preferences pref; float gasBase = 0; uint32_t baseT = 0;
int8_t manualMode = 0;                          // 0 AUTO, 1 forced ON, 2 forced OFF (web)
uint32_t normalSince = 0;                       // when all hazard sensors last became normal (0 = hazard active)

void raise(const char* sev, const char* type, const char* msg) {
  Serial.printf("[ALERT][%s] %s: %s\n", sev, type, msg);
  if (cb) cb(sev, type, msg);
}

void savePeople() {
  pref.putUShort("in", T.entered); pref.putUShort("out", T.exited); pref.putUShort("ins", T.inside);
  Serial.printf("[PEOPLE] entered=%u exited=%u inside=%u\n", T.entered, T.exited, T.inside);
}
void setMovement(const char* m) { strlcpy(T.lastMovement, m, sizeof(T.lastMovement)); T.movementSeq++; }

// ---- Security check: are all doors/windows closed? --------------------
void runCheck() {
  T.openCount = 0; T.openList[0] = 0;
  for (uint8_t i = 0; i < NUM_DOORS; i++) {
    if (!Sensors::doorClosed(i)) {
      if (T.openCount++) strlcat(T.openList, ", ", sizeof(T.openList));
      strlcat(T.openList, DOOR_LABEL[i], sizeof(T.openList));
    }
  }
  T.checkDone = true; T.checkSecure = (T.openCount == 0);
  T.checkPresenceHome = T.presenceHome; T.checkSeq++;
  autoCheckPending = false;
  if (T.checkSecure) {
    raise("info", "SECURE", "All doors and windows are closed - house is secure");
    Actuators::buzzer(Buzz::SECURE);
  } else {
    char m[96]; snprintf(m, sizeof(m), "Left open: %s", T.openList);
    raise("warning", "DOOR_OPEN", m);
    Actuators::buzzer(Buzz::DOOR_OPEN);
  }
}

// ---- Emergency ---------------------------------------------------------
void hazard(const char* type, const char* msg) {
  if (!latched) {
    latched = true; T.emergencySeq++;
    Actuators::setRelay(false);                  // relay OFF locally FIRST, cloud later
    raise("critical", type, msg);
    raise("critical", "RELAY_OFF", "Alert active - relay switched OFF");
  } else raise("critical", type, msg);
}

void restoreRelay(const char* why) {
  Actuators::setRelay(true);
  if (latched) {
    latched = false; lFire = lGas = false; T.emergencySeq++;
    raise("info", "RELAY_ON", why);
  }
}

// manual "restore now" (dashboard resetEmergency / button held 3 s) - only when sensors are normal
void tryReset() {
  if (fireActive || gasActive) { raise("warning", "RESET_DENIED", "Hazard still present - cannot reset yet"); return; }
  if (manualMode == 2) { raise("warning", "RESET_DENIED", "Relay is held OFF from the web - set it to AUTO first"); return; }
  if (!Actuators::relayOn() || latched) restoreRelay("Manual reset - relay switched ON");
}
}  // namespace

void begin() {
  for (uint8_t i = 0; i < NUM_DOORS; i++) T.doorClosed[i] = Sensors::doorClosed(i);
  pref.begin("people", false);
  T.entered = pref.getUShort("in", 0); T.exited = pref.getUShort("out", 0); T.inside = pref.getUShort("ins", 0);
  T.presenceHome = T.inside > 0;
  Actuators::buzzer(Buzz::ENTRY);                // power-on beep = buzzer wiring test
}
void onAlert(AlertCb c) { cb = c; }

void update() {
  // ---------- presence: direction from TWO IR sensors (outside + inside) ----------
  Passage::Dir dir = Passage::poll();
  if (dir == Passage::Dir::EXIT) {
    T.exited++; if (T.inside) T.inside--; savePeople();
    T.presenceHome = T.inside > 0; setMovement("EXIT");
    char m[96]; snprintf(m, sizeof(m), "Person EXITED (inside -> outside). People inside: %u", T.inside);
    raise("info", "EXIT", m);
    Actuators::buzzer(Buzz::EXIT);
    if (!T.presenceHome && AUTO_CHECK_AFTER_EXIT_MS) { autoCheckPending = true; exitAt = millis(); }
  } else if (dir == Passage::Dir::ENTRY) {
    T.entered++; T.inside++; savePeople();
    T.presenceHome = true; setMovement("ENTRY"); T.checkDone = false; autoCheckPending = false;
    char m[96]; snprintf(m, sizeof(m), "Person ENTERED (outside -> inside). People inside: %u", T.inside);
    raise("info", "ENTRY", m);
    Actuators::buzzer(Buzz::ENTRY);
  }

  // ---------- commands (dashboard / button) ----------
  if (g_cmd.setPresence) {
    bool home = (g_cmd.setPresence == 1); g_cmd.setPresence = 0;
    if (home && !T.inside) { T.inside = 1; savePeople(); }
    if (!home && T.inside) { T.inside = 0; savePeople(); }
    if (home != T.presenceHome) {
      T.presenceHome = home; setMovement("MANUAL");
      if (home) { T.checkDone = false; autoCheckPending = false; }
      raise("info", "PRESENCE_SET", home ? "Presence set to HOME from dashboard" : "Presence set to AWAY from dashboard");
    }
  }
  bool wantCheck = Sensors::buttonShortPress();
  if (g_cmd.runCheck) { g_cmd.runCheck = false; wantCheck = true; }
  if (autoCheckPending && millis() - exitAt >= AUTO_CHECK_AFTER_EXIT_MS) wantCheck = true;
  if (wantCheck) runCheck();

  if (g_cmd.resetPeople) { g_cmd.resetPeople = false; T.entered = T.exited = T.inside = 0; savePeople(); raise("info", "PEOPLE_RESET", "People counters reset to 0"); }
  bool wantReset = Sensors::buttonLongPress();
  if (g_cmd.resetEmergency) { g_cmd.resetEmergency = false; wantReset = true; }
  if (wantReset) tryReset();

  // ---------- fire & gas: ALWAYS monitored, HOME or AWAY ----------
  bool fire = Sensors::flame();
  int  raw  = Sensors::gasRaw();
  bool warm = Sensors::gasWarmingUp();
  if (gasBase == 0) gasBase = raw;
  if (warm) gasBase += (raw - gasBase) * 0.05f;                 // learn clean-air baseline during warm-up
  float thr = min((float)GAS_ALARM_RAW, gasBase + GAS_DELTA_ALARM);
  if (!warm) {
    if (!gasActive && raw >= thr) {
      gasActive = true; lGas = true;
      Serial.printf("[GAS] ALARM raw=%d baseline=%.0f threshold=%.0f\n", raw, gasBase, thr);
      hazard("GAS", "Dangerous gas level detected!");
    } else if (gasActive && raw <= gasBase + GAS_DELTA_CLEAR) { gasActive = false; Serial.println("[GAS] back to normal"); }
    if (!gasActive && millis() - baseT >= 500) { baseT = millis(); if (raw < gasBase + GAS_DELTA_ALARM / 2) gasBase += (raw - gasBase) * 0.002f; }
  }
  T.gasBaseline = (int)gasBase; T.gasThreshold = (int)thr;
  if (fire && !fireActive) { fireActive = true; lFire = true; hazard("FIRE", "Flame detected!"); }
  else if (!fire && fireActive) fireActive = false;

  // ---------- relay ----------
  // Priority: 1) fire/gas ALWAYS forces OFF   2) web override ON/OFF   3) AUTO (ON when normal, 5 s recovery)
  int8_t m = g_cmd.relayMode;
  if (m != manualMode) {
    manualMode = m;
    raise("info", "RELAY_MODE", m == 2 ? "Relay forced OFF from web" : m == 1 ? "Relay forced ON from web" : "Relay back to AUTO mode");
  }
  bool hazardNow = fireActive || gasActive;
  if (hazardNow) {
    normalSince = 0;
    if (Actuators::relayOn()) Actuators::setRelay(false);
  } else {
    if (!normalSince) {
      normalSince = millis();
      if (manualMode == 0 && !Actuators::relayOn()) Serial.printf("[SEC] sensors normal - relay turns ON in %lu s\n", RELAY_RESTORE_MS / 1000);
    }
    bool normalLongEnough = millis() - normalSince >= RELAY_RESTORE_MS;
    if (manualMode == 2) {                                   // user wants it OFF
      if (Actuators::relayOn()) Actuators::setRelay(false);
      if (latched && normalLongEnough) {
        latched = false; lFire = lGas = false; T.emergencySeq++;
        raise("info", "ALERT_CLEARED", "Sensors normal - relay stays OFF (web override)");
      }
    } else if (manualMode == 1) {                            // user wants it ON (hazard still wins above)
      if (!Actuators::relayOn()) restoreRelay("Relay switched ON from web");
    } else if (!Actuators::relayOn() && normalLongEnough) {  // AUTO
      restoreRelay("All sensors normal - relay switched ON");
    }
  }

  if (fireActive)      { Actuators::buzzer(Buzz::FIRE, true); hazardBuzz = true; }
  else if (gasActive)  { Actuators::buzzer(Buzz::GAS,  true); hazardBuzz = true; }
  else if (hazardBuzz) { Actuators::buzzerStop(); hazardBuzz = false; }

  // ---------- fill telemetry ----------
  T.dhtValid = Sensors::dhtValid(); T.temperature = Sensors::temperature(); T.humidity = Sensors::humidity();
  T.gasRaw = raw; T.gasPercent = raw * 100 / 4095; T.gasAlert = gasActive; T.gasWarmingUp = warm;
  T.flame = fireActive;
  for (uint8_t i = 0; i < NUM_DOORS; i++) T.doorClosed[i] = Sensors::doorClosed(i);
  T.emergencyActive = latched;
  strlcpy(T.emergencyReason, !latched ? "NONE" : (lFire && lGas) ? "FIRE+GAS" : lFire ? "FIRE" : lGas ? "GAS" : "NONE", sizeof(T.emergencyReason));
  T.relayOn = Actuators::relayOn(); T.relayMode = manualMode;
  T.uptimeSec = millis() / 1000;
}

Telemetry snapshot() { return T; }

uint32_t signature() {
  uint32_t s = 0;
  for (uint8_t i = 0; i < NUM_DOORS; i++) s = (s << 1) | (T.doorClosed[i] ? 1 : 0);
  s = (s << 1) | T.flame; s = (s << 1) | T.gasAlert; s = (s << 1) | T.emergencyActive;
  s = (s << 1) | T.presenceHome; s = (s << 1) | T.checkDone; s = (s << 1) | T.checkSecure;
  s = (s << 1) | T.relayOn; s = s * 3 + T.relayMode;
  s = s * 31 + T.inside; s = s * 31 + T.entered; s = s * 31 + T.exited; s = s * 31 + T.movementSeq; s = s * 31 + T.checkSeq; s = s * 31 + T.emergencySeq;
  return s;
}
}  // namespace Security
