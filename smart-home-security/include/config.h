#pragma once
#include <Arduino.h>

// =====================================================================
//  FIREBASE
// =====================================================================
#define FIREBASE_DB_URL     "https://home-safety-cd244-default-rtdb.asia-southeast1.firebasedatabase.app"
// Secure mode (recommended): enable Email/Password auth in Firebase, create a user for the ESP32,
// paste the Web API key + that user's credentials. Leave API key "" ONLY while testing with open rules.
#define FIREBASE_API_KEY    ""
#define FIREBASE_USER_EMAIL ""
#define FIREBASE_USER_PASS  ""

// =====================================================================
//  PIN MAP (ESP32 Dev Module, 30-pin)
// =====================================================================
#define PIN_DHT          4     // DHT11 DATA
#define PIN_IR_OUTSIDE   27    // IR obstacle sensor #1 OUT - OUTSIDE (outdoor side of the door)
#define PIN_IR_INSIDE    19    // IR obstacle sensor #2 OUT - INSIDE  (indoor side of the door)
#define PIN_CHECK_BTN    13    // Security-check push button (other leg to GND)
#define PIN_FLAME        26    // Flame sensor DO
#define PIN_GAS_AO       34    // MQ gas sensor AO (via voltage divider!) - ADC1, input only
#define PIN_LOAD_RELAY   23    // Relay IN, low-trigger (LED works too: wire LED to 3V3 via 220R so LOW = lit)
#define PIN_BUZZER       18    // Active buzzer
#define PIN_WIFI_RESET   0     // Onboard BOOT button: hold 3 s = forget Wi-Fi + open setup hotspot

constexpr uint8_t PIN_HALL[]       = {32, 33, 25};
constexpr const char* DOOR_ID[]    = {"main_door", "window_1", "window_2"};
constexpr const char* DOOR_LABEL[] = {"Main Door", "Window 1", "Window 2"};
constexpr uint8_t NUM_DOORS = sizeof(PIN_HALL) / sizeof(PIN_HALL[0]);

// =====================================================================
//  ACTIVE LEVELS
// =====================================================================
#define IR_ACTIVE_LEVEL      LOW    // FC-51 pulls OUT low on detection
#define HALL_CLOSED_LEVEL    LOW    // KY-003 / A3144 pulls LOW when magnet is near = CLOSED
#define FLAME_ACTIVE_LEVEL   LOW    // flame module pulls DO low on fire
#define BUTTON_ACTIVE_LEVEL  LOW
#define BUZZER_ACTIVE_LEVEL  HIGH
// Relay module is LOW-trigger: IN = LOW -> relay ON, IN = HIGH -> relay OFF.
// Relay is ON while everything is normal, switches OFF the moment fire/gas is detected,
// and switches back ON after all sensors have been normal for RELAY_RESTORE_MS.
#define RELAY_ACTIVE_LEVEL   LOW
#define RELAY_RESTORE_MS     5000UL

// =====================================================================
//  THRESHOLDS & TIMING
// =====================================================================
#define GAS_ALARM_RAW        1800   // absolute alarm level (0..4095 after divider)
#define GAS_DELTA_ALARM      350    // ALSO alarm when raw rises this far above the clean-air baseline (auto-learned)
#define GAS_DELTA_CLEAR      200    // alarm clears when raw is within this of the baseline
#define GAS_WARMUP_MS        30000UL
#define GAS_SAMPLES          16

#define DEBOUNCE_MS          60
#define PASS_WINDOW_MS       2500   // 2nd sensor must trigger within this time after the 1st (else ignored)
#define PASS_CLEAR_MS        600    // both sensors must be clear this long before the next pass is accepted
#define PASS_COOLDOWN_MS     1500   // minimum time between two passes
#define BTN_LONG_MS          3000   // long press on check button = reset emergency
#define AUTO_CHECK_AFTER_EXIT_MS 30000  // auto security check this long after EXIT (0 = disabled)

#define SENSOR_PUSH_MS       1000   // live sensor values (gas, temp, humidity, flame, doors) -> Firebase every X ms
#define FULL_PUSH_MS         10000  // full status refresh (presence, security check, emergency, relay, wifi)
#define CONTROL_POLL_MS      800    // how often the ESP32 checks Firebase control/* (relay etc.)

// =====================================================================
//  WI-FI PORTAL
// =====================================================================
#define AP_SSID              "SmartHome-Setup"
#define HOSTNAME             "smarthome"
#define CONNECT_TIMEOUT_MS   20000UL
#define AP_LINGER_MS         60000UL  // hotspot stays this long after a successful connection
