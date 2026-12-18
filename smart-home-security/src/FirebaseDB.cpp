// Firebase Realtime Database over plain REST (HTTPS).
// Runs in its OWN FreeRTOS task on core 0, so slow network calls can never delay
// sensor reading or the local emergency response running in loop() on core 1.
#include "FirebaseDB.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

namespace FirebaseDB {
bool isOnline();
namespace {

SemaphoreHandle_t mtx;
QueueHandle_t     alertQ;
Telemetry         shared;
bool              haveData = false;
volatile bool     urgentFlag = false;

WiFiClientSecure  client;
String            dbHost;
volatile uint32_t lastMs = 0;
String            idToken;
uint32_t          tokenAt = 0, lastOk = 0;
volatile uint32_t nOk = 0, nFail = 0; volatile int lastCode = 0; bool wasOnline = false;
uint32_t          pMove = 0, pCheck = 0, pEmerg = 0;      // last pushed sequence numbers
constexpr uint32_t TOKEN_LIFE_MS = 45UL * 60UL * 1000UL;  // ID tokens last 1 h; refresh at 45 min

bool authEnabled() { return strlen(FIREBASE_API_KEY) > 0; }

// ---------- auth: email/password -> ID token (REST) ----------
bool signIn() {
  if (!authEnabled()) return true;
  WiFiClientSecure ac; ac.setInsecure();                 // separate client: different host
  HTTPClient ah;
  ah.begin(ac, String("https://identitytoolkit.googleapis.com/v1/accounts:signInWithPassword?key=") + FIREBASE_API_KEY);
  ah.addHeader("Content-Type", "application/json");
  JsonDocument d; d["email"] = FIREBASE_USER_EMAIL; d["password"] = FIREBASE_USER_PASS; d["returnSecureToken"] = true;
  String body; serializeJson(d, body);
  int code = ah.POST(body);
  bool ok = false;
  if (code == 200) {
    JsonDocument r;
    if (!deserializeJson(r, ah.getString())) { idToken = r["idToken"].as<String>(); ok = idToken.length() > 0; }
  } else Serial.printf("[FB] sign-in failed, HTTP %d\n", code);
  ah.end();
  if (ok) { tokenAt = millis(); Serial.println("[FB] signed in"); }
  return ok;
}

// ---------- minimal HTTP/1.1 client over ONE persistent TLS socket ----------
// (replaces HTTPClient: it can wait forever for a body after "204 No Content".
//  Here every read has a hard deadline and the TLS session is reused = fast.)
String dbPath(const String& path, bool silent) {
  String u = path.length() ? path : String("/");
  u += ".json";
  char sep = '?';
  if (silent) { u += "?print=silent"; sep = '&'; }
  if (authEnabled()) { u += sep; u += "auth="; u += idToken; }
  return u;
}

bool readLine(String& line, uint32_t deadline) {
  line = "";
  while ((int32_t)(deadline - millis()) > 0) {
    while (client.available()) {
      char c = client.read();
      if (c == '\n') return true;
      if (c != '\r') line += c;
    }
    if (!client.connected() && !client.available()) return false;
    delay(2);
  }
  return false;
}

bool readBytes(String* out, size_t n, uint32_t deadline) {
  while (n && (int32_t)(deadline - millis()) > 0) {
    if (client.available()) { int c = client.read(); if (c < 0) continue; if (out) *out += (char)c; n--; }
    else { if (!client.connected()) return false; delay(1); }
  }
  return n == 0;
}

// returns HTTP status (>0) or a negative error: -2 write, -3 no response, -4 bad status, -5 headers, -6 body
int exchange(const String& req, String* out) {
  uint32_t deadline = millis() + 8000;
  if (client.write((const uint8_t*)req.c_str(), req.length()) != req.length()) return -2;
  String line;
  if (!readLine(line, deadline)) return -3;
  if (!line.startsWith("HTTP/1.") || line.length() < 12) return -4;
  int code = line.substring(9, 12).toInt();
  long clen = -1; bool chunked = false, closing = false;
  for (;;) {
    if (!readLine(line, deadline)) return -5;
    if (line.isEmpty()) break;
    line.toLowerCase();
    if (line.startsWith("content-length:")) clen = line.substring(15).toInt();
    else if (line.startsWith("transfer-encoding:") && line.indexOf("chunked") >= 0) chunked = true;
    else if (line.startsWith("connection:") && line.indexOf("close") >= 0) closing = true;
  }
  if (out) *out = "";
  if (code == 204 || code == 304) {
    // no body
  } else if (chunked) {
    for (;;) {
      if (!readLine(line, deadline)) return -6;
      long sz = strtol(line.c_str(), nullptr, 16);
      if (sz <= 0) { readLine(line, deadline); break; }
      if (!readBytes(out, (size_t)sz, deadline)) return -6;
      if (!readLine(line, deadline)) return -6;
    }
  } else if (clen > 0) {
    if (!readBytes(out, (size_t)clen, deadline)) return -6;
  } else if (clen < 0) {                      // unknown length: read until server closes
    closing = true;
    while ((int32_t)(deadline - millis()) > 0 && (client.connected() || client.available())) {
      while (client.available()) { char c = client.read(); if (out) *out += c; }
      delay(2);
    }
  }
  if (closing) client.stop();
  return code;
}

int dbRequest(const char* method, const String& path, const String& body = "", String* out = nullptr) {
  bool isGet = !strcmp(method, "GET");
  String req; req.reserve(body.length() + 320 + idToken.length());
  req += method; req += ' '; req += dbPath(path, !isGet);
  req += " HTTP/1.1\r\nHost: "; req += dbHost;
  req += "\r\nUser-Agent: esp32-smarthome\r\nAccept: */*\r\nConnection: keep-alive\r\n";
  if (!isGet) { req += "Content-Type: application/json\r\nContent-Length: "; req += (unsigned)body.length(); req += "\r\n"; }
  req += "\r\n";
  if (!isGet) req += body;

  uint32_t t0 = millis(); int code = -1;
  for (uint8_t attempt = 0; attempt < 2 && code < 0; attempt++) {
    bool reused = client.connected();
    if (!reused) {
      client.stop();
      if (!client.connect(dbHost.c_str(), 443, 10000)) { code = -1; break; }   // TCP/TLS failed
    }
    code = exchange(req, out);
    if (code < 0) { client.stop(); if (!reused) break; }   // stale keep-alive socket -> retry once on a fresh one
  }
  lastMs = millis() - t0;
  lastCode = code;
  if (code == 200 || code == 204) nOk++; else nFail++;
  if (code == 401 || code == 403) tokenAt = 0;             // force re-auth
  const char* pp = path.length() ? path.c_str() : "/";
  if (code > 0 && code != 200 && code != 204)
    Serial.printf("[FB] %s %s -> HTTP %d  %s\n", method, pp, code, out ? out->substring(0, 120).c_str() : "");
  else if (code <= 0)
    Serial.printf("[FB] %s %s FAILED (err %d: %s) after %u ms, heap %u\n", method, pp, code,
                  code == -1 ? "TLS connect failed" : code == -3 ? "no response" : "bad/timeout reply", (unsigned)lastMs, ESP.getFreeHeap());
  else if (lastMs > 2500)
    Serial.printf("[FB] slow request: %s %s took %u ms\n", method, pp, (unsigned)lastMs);
  return code;
}
inline bool okCode(int c) { return c == 200 || c == 204; }

// ---------- telemetry: one multi-path PATCH at the DB root ----------
bool pushTelemetry(const Telemetry& t) {
  JsonDocument d;
  d["status/presence"]     = t.presenceHome ? "HOME" : "AWAY";
  d["status/lastMovement"] = t.lastMovement;
  d["status/online"]       = true;
  d["status/lastSeen"][".sv"] = "timestamp";
  d["status/wifiRssi"]     = WiFi.RSSI();
  d["status/ssid"]         = WiFi.SSID();
  d["status/ip"]           = WiFi.localIP().toString();
  d["status/uptimeSec"]    = t.uptimeSec;

  for (uint8_t i = 0; i < NUM_DOORS; i++) {
    String b = String("doors/") + DOOR_ID[i];
    d[b + "/label"]  = DOOR_LABEL[i];
    d[b + "/closed"] = t.doorClosed[i];
    d[b + "/state"]  = t.doorClosed[i] ? "CLOSED" : "OPEN";
  }

  d["sensors/flame/detected"]  = t.flame;
  d["sensors/gas/raw"]         = t.gasRaw;
  d["sensors/gas/percent"]     = t.gasPercent;
  d["sensors/gas/alert"]       = t.gasAlert;
  d["sensors/gas/threshold"]   = t.gasThreshold;
  d["sensors/gas/baseline"]    = t.gasBaseline;
  d["people/entered"] = t.entered; d["people/exited"] = t.exited; d["people/inside"] = t.inside;
  d["sensors/gas/warmingUp"]   = t.gasWarmingUp;
  d["sensors/climate/valid"]   = t.dhtValid;
  if (t.dhtValid) {
    d["sensors/climate/temperature"] = roundf(t.temperature * 10) / 10;
    d["sensors/climate/humidity"]    = roundf(t.humidity * 10) / 10;
  }

  d["security_check/done"]            = t.checkDone;
  d["security_check/secure"]          = t.checkSecure;
  d["security_check/openCount"]       = t.openCount;
  d["security_check/openDoors"]       = t.openList;
  d["security_check/presenceAtCheck"] = t.checkPresenceHome ? "HOME" : "AWAY";

  d["emergency/active"] = t.emergencyActive;
  d["emergency/reason"] = t.emergencyReason;
  d["emergency/fire"]   = t.flame;
  d["emergency/gas"]    = t.gasAlert;

  d["relay/on"]    = t.relayOn;
  d["relay/state"] = t.relayOn ? "ON" : "OFF";
  d["relay/mode"]  = t.relayMode == 2 ? "OFF" : t.relayMode == 1 ? "ON" : "AUTO";   // manual override requested from web

  // server-side timestamps, only when something actually happened
  if (t.movementSeq  != pMove)  d["status/lastMovementAt"][".sv"]   = "timestamp";
  if (t.checkSeq     != pCheck) d["security_check/checkedAt"][".sv"] = "timestamp";
  if (t.emergencySeq != pEmerg) d["emergency/changedAt"][".sv"]      = "timestamp";

  String body; serializeJson(d, body);
  if (!okCode(dbRequest("PATCH", "", body))) return false;
  pMove = t.movementSeq; pCheck = t.checkSeq; pEmerg = t.emergencySeq;
  return true;
}

// ---------- live sensor values: small + fast ----------
bool pushLive(const Telemetry& t) {
  JsonDocument d;
  d["sensors/updatedAt"][".sv"] = "timestamp";
  d["status/lastSeen"][".sv"]   = "timestamp";
  d["relay/on"]                 = t.relayOn;
  d["relay/state"]              = t.relayOn ? "ON" : "OFF";
  d["sensors/flame/detected"]   = t.flame;
  d["sensors/gas/raw"]          = t.gasRaw;
  d["sensors/gas/percent"]      = t.gasPercent;
  d["sensors/gas/alert"]        = t.gasAlert;
  d["sensors/gas/threshold"]    = t.gasThreshold;
  d["sensors/gas/warmingUp"]    = t.gasWarmingUp;
  d["people/entered"] = t.entered; d["people/exited"] = t.exited; d["people/inside"] = t.inside;
  d["sensors/climate/valid"]    = t.dhtValid;
  if (t.dhtValid) {
    d["sensors/climate/temperature"] = roundf(t.temperature * 10) / 10;
    d["sensors/climate/humidity"]    = roundf(t.humidity * 10) / 10;
  }
  for (uint8_t i = 0; i < NUM_DOORS; i++) {
    String b = String("doors/") + DOOR_ID[i];
    d[b + "/closed"] = t.doorClosed[i];
    d[b + "/state"]  = t.doorClosed[i] ? "CLOSED" : "OPEN";
  }
  String body; serializeJson(d, body);
  return okCode(dbRequest("PATCH", "", body));
}

// ---------- people counters: own small write, sent immediately on change and retried until it succeeds ----------
bool pushPeople(const Telemetry& t) {
  JsonDocument d;
  d["entered"] = t.entered; d["exited"] = t.exited; d["inside"] = t.inside;
  d["updatedAt"][".sv"] = "timestamp";
  String body; serializeJson(d, body);
  int c = dbRequest("PATCH", "/people", body);
  Serial.printf("[FB] people entered=%u exited=%u inside=%u -> %s (HTTP %d)\n", t.entered, t.exited, t.inside, (c == 200 || c == 204) ? "OK" : "FAILED", c);
  return c == 200 || c == 204;
}

bool postAlert(const AlertMsg& a, bool presenceHome) {
  JsonDocument d;
  d["severity"] = a.severity; d["type"] = a.type; d["message"] = a.message;
  d["presence"] = presenceHome ? "HOME" : "AWAY";
  d["ts"][".sv"] = "timestamp";
  String body; serializeJson(d, body);
  return okCode(dbRequest("POST", "/alerts", body));
}

// ---------- dashboard commands ----------
const char* CTRL_DEFAULT = "{\"runSecurityCheck\":false,\"resetEmergency\":false,\"resetPeople\":false,\"setPresence\":\"NONE\"}";

void pollControl() {
  String r;
  if (dbRequest("GET", "/control", "", &r) != 200) return;
  if (r == "null" || r.length() < 3) { dbRequest("PATCH", "/control", CTRL_DEFAULT); return; }   // "null" -> create node
  JsonDocument d;
  if (deserializeJson(d, r)) return;
  // persistent relay override: control/relay = "AUTO" | "ON" | "OFF"  (also accepts true/false/1/0)
  JsonVariant rv = d["relay"];
  if (rv.isNull()) dbRequest("PATCH", "/control", "{\"relay\":\"AUTO\"}");
  else {
    int8_t m = 0;
    if (rv.is<const char*>()) {
      String rm = rv.as<String>(); rm.trim();
      m = (rm.equalsIgnoreCase("OFF") || rm == "0" || rm.equalsIgnoreCase("false")) ? 2
        : (rm.equalsIgnoreCase("ON")  || rm == "1" || rm.equalsIgnoreCase("true"))  ? 1 : 0;
    } else if (rv.is<bool>()) m = rv.as<bool>() ? 1 : 2;
    else if (rv.is<int>())    m = rv.as<int>() ? 1 : 2;
    if (m != g_cmd.relayMode) Serial.printf("[FB] control/relay -> %s\n", m == 2 ? "OFF" : m == 1 ? "ON" : "AUTO");
    g_cmd.relayMode = m;
  }
  bool run = d["runSecurityCheck"] | false, rst = d["resetEmergency"] | false;
  String sp = d["setPresence"] | "NONE";
  bool pres = sp.equalsIgnoreCase("HOME") || sp.equalsIgnoreCase("AWAY");
  bool rp = d["resetPeople"] | false;
  if (!run && !rst && !pres && !rp) return;
  if (rp) g_cmd.resetPeople = true;
  if (run) g_cmd.runCheck = true;
  if (rst) g_cmd.resetEmergency = true;
  if (pres) g_cmd.setPresence = sp.equalsIgnoreCase("HOME") ? 1 : 2;
  dbRequest("PATCH", "/control", CTRL_DEFAULT);                                   // acknowledge
  Serial.println("[FB] dashboard command received");
}

bool takeShared(Telemetry& t, bool& urgent) {
  if (xSemaphoreTake(mtx, pdMS_TO_TICKS(50)) != pdTRUE) return false;
  bool ok = haveData; t = shared; urgent = urgentFlag; urgentFlag = false;
  xSemaphoreGive(mtx);
  return ok;
}

void task(void*) {
  { String u = FIREBASE_DB_URL; u.replace("https://", ""); u.replace("http://", ""); while (u.endsWith("/")) u.remove(u.length() - 1); dbHost = u; }
  client.setHandshakeTimeout(10);
  client.setInsecure();   // prototype: skips certificate check. For production pin the Google root CA instead.
  uint32_t lastFull = 0, lastLive = 0, lastCtl = 0, lastPeopleTry = 0; bool peopleSent = false; uint16_t sE = 0, sX = 0, sI = 0;
   bool ctlInit = false, pendingUrgent = false; uint8_t alertFails = 0;

  for (;;) {
    if (WiFi.status() != WL_CONNECTED) { vTaskDelay(pdMS_TO_TICKS(500)); continue; }
    if (authEnabled() && (tokenAt == 0 || millis() - tokenAt > TOKEN_LIFE_MS)) {
      if (!signIn()) { vTaskDelay(pdMS_TO_TICKS(5000)); continue; }
    }
    {
      bool on = isOnline();
      if (on != wasOnline) { wasOnline = on; Serial.println(on ? "[FB] >>> ONLINE - data is reaching Firebase" : "[FB] >>> OFFLINE - pushes failing"); }
    }
    Telemetry t; bool urgent = false;
    if (!takeShared(t, urgent)) { vTaskDelay(pdMS_TO_TICKS(100)); continue; }

    // 1) alerts first (they matter most)
    AlertMsg a;
    if (xQueuePeek(alertQ, &a, 0) == pdTRUE) {
      if (postAlert(a, t.presenceHome) || ++alertFails >= 3) { xQueueReceive(alertQ, &a, 0); alertFails = 0; }
    }
    // 1b) people counters (immediately on change, also once after boot)
    if ((!peopleSent || t.entered != sE || t.exited != sX || t.inside != sI) && millis() - lastPeopleTry >= 1500) {
      lastPeopleTry = millis();
      if (pushPeople(t)) { peopleSent = true; sE = t.entered; sX = t.exited; sI = t.inside; }
    }
    // 2) telemetry
    uint32_t now = millis();
    pendingUrgent |= urgent;
    bool dueFull = (pendingUrgent && now - lastFull >= 300UL) || (now - lastFull >= (uint32_t)FULL_PUSH_MS) || lastFull == 0;
    if (dueFull) {                                    // everything (also on any state change)
      lastFull = lastLive = now; pendingUrgent = false;
      if (pushTelemetry(t)) {
        if (!lastOk) Serial.println("[FB] first telemetry push OK - check the Realtime Database console");
        lastOk = millis();
      }
    } else if (now - lastLive >= (uint32_t)SENSOR_PUSH_MS) {   // live sensors only
      lastLive = now;
      if (pushLive(t)) lastOk = millis();
    }
    // 3) dashboard commands
    if (!ctlInit) { ctlInit = true; dbRequest("PATCH", "/control", CTRL_DEFAULT); }
    if (millis() - lastCtl >= CONTROL_POLL_MS) { lastCtl = millis(); pollControl(); }

    vTaskDelay(pdMS_TO_TICKS(50));
  }
}
}  // namespace

void begin() {
  mtx = xSemaphoreCreateMutex();
  alertQ = xQueueCreate(12, sizeof(AlertMsg));
  xTaskCreatePinnedToCore(task, "firebase", 14336, nullptr, 1, nullptr, 0);
}

void publish(const Telemetry& t, bool urgent) {
  if (xSemaphoreTake(mtx, pdMS_TO_TICKS(20)) == pdTRUE) {
    shared = t; haveData = true; if (urgent) urgentFlag = true;
    xSemaphoreGive(mtx);
  }
}

void queueAlert(const char* severity, const char* type, const char* message) {
  AlertMsg m;
  strlcpy(m.severity, severity, sizeof(m.severity));
  strlcpy(m.type, type, sizeof(m.type));
  strlcpy(m.message, message, sizeof(m.message));
  xQueueSend(alertQ, &m, 0);
}

void printStatus() {
  const char* state = WiFi.status() != WL_CONNECTED ? "WAITING FOR WIFI" : isOnline() ? "ONLINE" : "OFFLINE";
  const char* auth  = !authEnabled() ? "none (open rules)" : tokenAt ? "signed in" : "NOT signed in";
  if (lastOk) Serial.printf("[FB] %s | auth: %s | requests ok=%u fail=%u | last HTTP %d (%u ms) | last OK %.1fs ago | heap %u\n",
                            state, auth, (unsigned)nOk, (unsigned)nFail, (int)lastCode, (unsigned)lastMs, (millis() - lastOk) / 1000.0f, ESP.getFreeHeap());
  else        Serial.printf("[FB] %s | auth: %s | requests ok=%u fail=%u | last HTTP %d | no successful push yet | heap %u\n",
                            state, auth, (unsigned)nOk, (unsigned)nFail, (int)lastCode, ESP.getFreeHeap());
}

bool isOnline() { return lastOk != 0 && millis() - lastOk < 8000UL; }
}  // namespace FirebaseDB
