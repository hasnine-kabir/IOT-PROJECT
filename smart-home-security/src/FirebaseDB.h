#pragma once
#include "Types.h"
namespace FirebaseDB {
void begin();                                                     // creates the background task
void publish(const Telemetry& t, bool urgent);                    // hand latest snapshot to the cloud task
void queueAlert(const char* severity, const char* type, const char* message);
bool isOnline();
void printStatus();                                               // one-line status on Serial                                                  // last push succeeded recently
}
