// Wi-Fi manager with a phone-style captive portal.
//  * No saved network / connection failed  -> hotspot "SmartHome-Setup" + captive portal (any URL opens the page)
//  * Connected                             -> hotspot closes after AP_LINGER_MS; page stays at http://<ip>/ and http://smarthome.local/
//  * "Forget This Network" button or BOOT held 3 s -> credentials erased, hotspot opens again
#include "WifiPortal.h"
#include "FirebaseDB.h"
#include "portal_page.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>
#include <ESPmDNS.h>
#include <ArduinoJson.h>

namespace WifiPortal {
namespace {

enum class St : uint8_t { IDLE, CONNECTING, CONNECTED, LOST, FAILED };

WebServer   server(80);
DNSServer   dns;
Preferences prefs;

St   state = St::IDLE;
bool apOn = false, mdnsOn = false;
bool doConnect = false, doForget = false, pendSave = false, pendRevert = false;
String savedSsid, savedPass, pendSsid, pendPass, lastError, scanCache;
bool scanning = false;
uint32_t tStart = 0, tConnected = 0, tLost = 0, tRetry = 0, errAt = 0, tBtn = 0;
wl_status_t seenFail = WL_IDLE_STATUS;
bool btnHeld = false, btnDone = false;

// ------------------------------------------------------------------ helpers
void startAp() {
  if (apOn) return;
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP(AP_SSID);                         // open hotspot (easy for phones)
  delay(100);
  dns.start(53, "*", WiFi.softAPIP());          // wildcard DNS => captive portal
  apOn = true;
  Serial.printf("[WiFi] hotspot '%s' on, portal at http://%s/\n", AP_SSID, WiFi.softAPIP().toString().c_str());
}

void stopAp() {
  if (!apOn) return;
  dns.stop(); WiFi.softAPdisconnect(true); WiFi.mode(WIFI_STA);
  apOn = false;
  Serial.println("[WiFi] hotspot closed");
}

void beginJoin(const String& s, const String& p, bool save, bool revert) {
  pendSsid = s; pendPass = p; pendSave = save; pendRevert = revert;
  WiFi.disconnect(false, false);
  WiFi.begin(s.c_str(), p.length() ? p.c_str() : nullptr);
  state = St::CONNECTING; tStart = millis(); seenFail = WL_IDLE_STATUS;
  Serial.printf("[WiFi] connecting to '%s'\n", s.c_str());
}

void forget() {
  prefs.remove("ssid"); prefs.remove("pass");
  savedSsid = ""; savedPass = ""; lastError = ""; scanCache = "";
  WiFi.disconnect(false, false);
  state = St::IDLE;
  startAp();
  Serial.println("[WiFi] network forgotten");
}

void startMdns() {
  if (mdnsOn) return;
  if (MDNS.begin(HOSTNAME)) { MDNS.addService("http", "tcp", 80); mdnsOn = true; }
}

void sendJson(JsonDocument& d, int code = 200) {
  String o; serializeJson(d, o);
  server.sendHeader("Cache-Control", "no-store");
  server.send(code, "application/json", o);
}

// ------------------------------------------------------------------ HTTP handlers
void hStatus() {
  JsonDocument d;
  bool on = (WiFi.status() == WL_CONNECTED) && (state == St::CONNECTED || state == St::LOST);
  bool cn = (state == St::CONNECTING) || doConnect;
  d["state"] = cn ? "connecting" : on ? "connected" : "disconnected";
  d["ssid"]  = on ? WiFi.SSID() : (cn ? pendSsid : String(""));
  d["saved"] = savedSsid;
  d["ip"]    = on ? WiFi.localIP().toString() : String("");
  d["rssi"]  = on ? WiFi.RSSI() : 0;
  d["cloud"] = FirebaseDB::isOnline();
  d["ap"]    = apOn;
  d["apSsid"] = AP_SSID;
  d["host"]  = HOSTNAME;
  d["error"] = (lastError.length() && millis() - errAt < 20000) ? lastError : String("");
  sendJson(d);
}

void hScan() {
  bool refresh = server.hasArg("refresh");
  int n = WiFi.scanComplete();
  if (scanning && n >= 0) {
    JsonDocument d; JsonArray arr = d.to<JsonArray>();
    for (int i = 0; i < n && arr.size() < 20; i++) {
      String s = WiFi.SSID(i);
      if (!s.length()) continue;
      bool dup = false;
      for (JsonObject o : arr) if (s == o["ssid"].as<const char*>()) { dup = true; break; }
      if (dup) continue;
      JsonObject o = arr.add<JsonObject>();
      o["ssid"] = s; o["rssi"] = WiFi.RSSI(i); o["secure"] = WiFi.encryptionType(i) != WIFI_AUTH_OPEN;
    }
    scanCache = ""; serializeJson(d, scanCache);
    WiFi.scanDelete(); scanning = false;
  } else if (scanning && n == WIFI_SCAN_FAILED) scanning = false;

  if (!scanning && (refresh || scanCache.isEmpty())) { WiFi.scanNetworks(true); scanning = true; }

  String out = String("{\"scanning\":") + (scanning ? "true" : "false") + ",\"networks\":" + (scanCache.length() ? scanCache : String("[]")) + "}";
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", out);
}

void hConnect() {
  String s = server.arg("ssid"), p = server.arg("pass");
  if (!s.length() || s.length() > 32 || p.length() > 63) {
    server.send(400, "application/json", "{\"ok\":false,\"error\":\"Invalid network name or password\"}");
    return;
  }
  pendSsid = s; pendPass = p; lastError = ""; doConnect = true;     // executed in loop() AFTER the reply is sent
  server.send(200, "application/json", "{\"ok\":true}");
}

void hForget() {
  doForget = true;
  server.send(200, "application/json", "{\"ok\":true}");
}

void hRoot() {
  server.sendHeader("Cache-Control", "no-store");
  server.send_P(200, "text/html", PORTAL_HTML);
}

void hNotFound() {                                                   // captive-portal redirect
  IPAddress ip = apOn ? WiFi.softAPIP() : WiFi.localIP();
  server.sendHeader("Location", String("http://") + ip.toString() + "/", true);
  server.send(302, "text/plain", "");
}

// ------------------------------------------------------------------ BOOT button (GPIO0)
void resetButton() {
  if (digitalRead(PIN_WIFI_RESET) == LOW) {
    if (!btnHeld) { btnHeld = true; tBtn = millis(); }
    else if (!btnDone && millis() - tBtn >= 3000) { btnDone = true; doForget = true; }
  } else { btnHeld = false; btnDone = false; }
}
}  // namespace

// ====================================================================== public
void begin() {
  pinMode(PIN_WIFI_RESET, INPUT_PULLUP);
  prefs.begin("wifi", false);
  savedSsid = prefs.getString("ssid", ""); savedPass = prefs.getString("pass", "");

  WiFi.persistent(false);
  WiFi.setHostname(HOSTNAME);
  WiFi.setAutoReconnect(true);
  WiFi.mode(WIFI_STA);

  server.on("/", HTTP_GET, hRoot);
  server.on("/api/status", HTTP_GET, hStatus);
  server.on("/api/scan", HTTP_GET, hScan);
  server.on("/api/connect", HTTP_POST, hConnect);
  server.on("/api/forget", HTTP_POST, hForget);
  server.onNotFound(hNotFound);
  server.begin();

  if (savedSsid.length()) beginJoin(savedSsid, savedPass, false, false);
  else startAp();
}

bool connected() { return WiFi.status() == WL_CONNECTED; }

void loop() {
  if (apOn) dns.processNextRequest();
  server.handleClient();
  resetButton();

  if (doForget)  { doForget = false;  forget(); }
  if (doConnect) { doConnect = false; beginJoin(pendSsid, pendPass, true, false); }

  wl_status_t s = WiFi.status();
  if (s == WL_NO_SSID_AVAIL || s == WL_CONNECT_FAILED) seenFail = s;

  switch (state) {
    case St::CONNECTING:
      if (s == WL_CONNECTED) {
        if (pendSave) { prefs.putString("ssid", pendSsid); prefs.putString("pass", pendPass); savedSsid = pendSsid; savedPass = pendPass; }
        state = St::CONNECTED; tConnected = millis(); lastError = "";
        Serial.printf("[WiFi] connected: %s  IP %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
        startMdns();
      } else if (millis() - tStart >= CONNECT_TIMEOUT_MS) {
        if (!pendRevert) {
          lastError = (seenFail == WL_NO_SSID_AVAIL) ? "Network not found"
                    : (seenFail == WL_CONNECT_FAILED) ? "Wrong password or connection refused"
                    : "Connection timed out";
          errAt = millis();
        }
        Serial.printf("[WiFi] join failed: %s\n", lastError.c_str());
        if (!pendRevert && savedSsid.length() && pendSsid != savedSsid) beginJoin(savedSsid, savedPass, false, true);  // fall back to old network
        else { state = St::FAILED; tRetry = millis(); WiFi.disconnect(false, false); }
        startAp();
      }
      break;

    case St::CONNECTED:
      if (s != WL_CONNECTED) { state = St::LOST; tLost = millis(); }
      else if (apOn && millis() - tConnected >= AP_LINGER_MS) stopAp();
      break;

    case St::LOST:                       // dropped; ESP auto-reconnects. Open hotspot if it stays down.
      if (s == WL_CONNECTED) { state = St::CONNECTED; tConnected = millis(); }
      else if (!apOn && millis() - tLost >= 30000) startAp();
      break;

    case St::FAILED:                     // keep retrying the saved network in the background
      if (savedSsid.length() && millis() - tRetry >= 30000) beginJoin(savedSsid, savedPass, false, true);
      break;

    default: break;
  }
}
}  // namespace WifiPortal
