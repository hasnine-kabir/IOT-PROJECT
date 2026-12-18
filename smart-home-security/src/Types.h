#pragma once
#include <Arduino.h>
#include <math.h>
#include "config.h"

struct Telemetry {
  // climate / gas / flame
  float temperature = NAN, humidity = NAN; bool dhtValid = false;
  int  gasRaw = 0, gasPercent = 0; bool gasAlert = false, gasWarmingUp = true;
  bool flame = false;
  int  gasThreshold = 0, gasBaseline = 0;
  uint16_t entered = 0, exited = 0, inside = 0;   // people counters
  // doors
  bool doorClosed[NUM_DOORS] = {};
  // presence
  bool presenceHome = true; char lastMovement[8] = "NONE";
  // security check
  bool checkDone = false, checkSecure = false, checkPresenceHome = true;
  uint8_t openCount = 0; char openList[72] = "";
  // emergency / load
  bool emergencyActive = false; char emergencyReason[12] = "NONE"; bool relayOn = false; int8_t relayMode = 0;   // relayMode: 0 AUTO, 1 forced ON, 2 forced OFF (from web)
  // sequence counters: bump on each event so the cloud task stamps a server time once
  uint32_t movementSeq = 0, checkSeq = 0, emergencySeq = 0;
  uint32_t uptimeSec = 0;
};

struct AlertMsg { char severity[10]; char type[20]; char message[96]; };

// Commands coming from the dashboard (set by Firebase task, consumed by Security)
struct Commands {
  volatile bool runCheck = false;
  volatile bool resetEmergency = false;
  volatile int8_t setPresence = 0;   // 0 none, 1 HOME, 2 AWAY
  volatile bool resetPeople = false;
  volatile int8_t relayMode = 0;     // persistent web override: 0 AUTO, 1 ON, 2 OFF
};
extern Commands g_cmd;
