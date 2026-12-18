#include <Arduino.h>
#include "Types.h"
#include "Sensors.h"
#include "Actuators.h"
#include "Security.h"
#include "WifiPortal.h"
#include "FirebaseDB.h"

Commands g_cmd;

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.println("\n=== ESP32 Smart Home Security ===");

  Actuators::begin();
  Sensors::begin();
  FirebaseDB::begin();                       // creates alert queue + cloud task (waits for Wi-Fi)
  Security::begin();
  Security::onAlert(FirebaseDB::queueAlert);
  WifiPortal::begin();
}

void loop() {
  // ---- local, real-time work (never blocked by the network) ----
  Sensors::update();
  Security::update();
  Actuators::update();
  WifiPortal::loop();

  // ---- hand a snapshot to the cloud task ----
  static uint32_t lastSnap = 0, lastSig = 0, lastDbg = 0;
  if (millis() - lastSnap >= 150) {
    lastSnap = millis();
    uint32_t sig = Security::signature();
    FirebaseDB::publish(Security::snapshot(), sig != lastSig);
    lastSig = sig;
  }

  // ---- serial debug / gas calibration helper ----
  if (millis() - lastDbg >= 5000) {
    lastDbg = millis();
    Telemetry t = Security::snapshot();
    Serial.printf("[%s] doors:", t.presenceHome ? "HOME" : "AWAY");
    for (uint8_t i = 0; i < NUM_DOORS; i++) Serial.printf(" %s=%s", DOOR_ID[i], t.doorClosed[i] ? "C" : "OPEN");
    Serial.printf(" | flame=%d gasRaw=%d%s | T=%.1f H=%.1f | relay=%s\n",
                  t.flame, t.gasRaw, t.gasWarmingUp ? "(warming)" : "", t.temperature, t.humidity,
                  t.relayOn ? "ON" : "OFF");
    FirebaseDB::printStatus();
  }
}
