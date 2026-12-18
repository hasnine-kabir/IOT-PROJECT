# ESP32 Smart Home Security (PlatformIO + Firebase RTDB)

## Wiring (ESP32 Dev Module, 30-pin)

| Part | Part pin | ESP32 pin | Notes |
|---|---|---|---|
| DHT11 (3-pin module) | VCC / GND / DATA | 3V3 / GND / **GPIO4** | Bare 4-pin DHT11: add 10 kΩ pull-up DATA→3V3 |
| IR #1 OUTSIDE (FC-51) | VCC / GND / OUT | 3V3 / GND / **GPIO27** | Outdoor side of the door frame |
| IR #2 INSIDE (FC-51) | VCC / GND / OUT | 3V3 / GND / **GPIO19** | Indoor side, ~15-25 cm further along the walking path |
| Security-check button | leg 1 / leg 2 | **GPIO13** / GND | Internal pull-up used |
| Hall #1 Main Door | S / + / - | **GPIO32** / 3V3 / GND | KY-003 / A3144 module |
| Hall #2 Window 1 | S / + / - | **GPIO33** / 3V3 / GND | |
| Hall #3 Window 2 | S / + / - | **GPIO25** / 3V3 / GND | |
| Flame sensor | VCC / GND / DO | 3V3 / GND / **GPIO26** | Power from 3V3 so DO is 3.3 V logic |
| MQ gas sensor | VCC / GND / AO | **VIN (5 V)** / GND / **GPIO34** via divider | AO → 10 kΩ → GPIO34 → 20 kΩ → GND (5 V → 3.3 V) |
| Relay module (low-trigger) | VCC / GND / IN | VIN (5 V) / GND / **GPIO23** | IN LOW = relay ON (normal), HIGH = OFF (alert). LED: 3V3 -> 220 R -> LED -> GPIO23 |
| Buzzer (active) | S / + / - | **GPIO18** / 3V3 / GND | Bare buzzer: drive via NPN transistor |
| Wi-Fi reset | onboard BOOT | GPIO0 | Hold 3 s = forget Wi-Fi |

Relay (low-trigger) is ON while everything is normal, switches OFF the moment fire/gas is detected, and switches back ON automatically after 5 s of normal readings (`RELAY_RESTORE_MS`). It is also OFF for the first 5 s after boot. Use the contact that suits your load (NO = load powered while relay ON). Mains wiring must be done by a qualified person, inside an enclosure.

## Firebase setup
1. Realtime Database -> Data -> Import JSON -> `firebase/database_initial_data.json`
2. Authentication -> Sign-in method -> enable Email/Password; add user (e.g. esp32@home.local).
3. Project settings -> General -> copy **Web API key**. Put key + user email/password in `include/config.h`.
4. Realtime Database -> Rules -> paste `firebase/database.rules.json`, Publish.
   (`database.rules.TEST_ONLY_open.json` = anyone can read/write; only for a quick test, leave API key empty then.)

## Behaviour
* Two IR sensors give true direction: OUTSIDE then INSIDE (within 2.5 s) = ENTRY -> HOME; INSIDE then OUTSIDE = EXIT -> AWAY. A pass where only one sensor triggers (turned back) or both trigger at once is ignored. Dashboard can still override via `control/setPresence`.
* Mounting: both sensors on the door frame, in line with the walking path, facing across the doorway, same height (~chest). Turn each module's pot so it only detects a person in the doorway (~20-40 cm), and put a small divider/shield between them to stop IR cross-talk. Watch the `[PASS]` lines on Serial while testing.
* Button short press (or `control/runSecurityCheck`) = security check; auto-check 30 s after EXIT (config).
* Fire/gas monitored always -> relay switched OFF locally first; auto-restores after 5 s of normal readings (or instantly via `control/resetEmergency` / button held 3 s once the hazard is gone).
* MQ sensor ignores alarms for the first 60 s (warm-up). Calibrate `GAS_ALARM_RAW` from the Serial log.
* Wi-Fi: no saved network -> hotspot `SmartHome-Setup`, captive portal opens the Wi-Fi page. Connected: page at `http://smarthome.local`.

## Web control of the relay (Firebase)
* Read: `relay/on` (true/false), `relay/state` ("ON"/"OFF"), `relay/mode` ("AUTO"/"ON"/"OFF").
* Write: set `control/relay` to `"OFF"` (force relay OFF), `"ON"` (force ON) or `"AUTO"` (default behaviour).
  The ESP32 checks it every ~1.5 s. It is persistent (not auto-cleared), so a forced OFF stays OFF until you set AUTO or ON.
* Safety: fire/gas ALWAYS switches the relay OFF, even if the web says ON.

## Website (web/index.html)
Single file, no build step. Paste your Firebase web config (apiKey, messagingSenderId, appId) at the top of the script, open it in a browser or host it (Firebase Hosting / GitHub Pages).
Sign in with an Email/Password user (the page also has "Forgot password?"). Live listeners update instantly: 3D top view with door/window animation, people entered/exited/in-house, relay ON/AUTO/OFF, fire/gas, logs, flashing full-screen alerts + siren.

## Gas alarm
Alarm = raw >= GAS_ALARM_RAW **or** raw >= learned clean-air baseline + GAS_DELTA_ALARM. Baseline is learned during the 30 s warm-up. A beep at power-on tests the buzzer; if it is silent or inverted, flip BUZZER_ACTIVE_LEVEL.
