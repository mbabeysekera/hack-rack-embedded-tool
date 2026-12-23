#include "wifi_portal.h"
#include "sys_init.h"
#include <WiFi.h>
#include <WebServer.h>
#include <DNSServer.h>
#include <Preferences.h>

static WebServer server(80);
static DNSServer dns;
static Preferences prefs;
static bool portalStarted = false;

static String staSsid;
static String staPass;

// Cached scan results for the SSID picker (rescanning on every request would
// stall the AP; refresh at most every 15 s).
static String scanOptions;
static uint32_t scanStamp = 0;

static void refreshScan() {
  if (scanStamp != 0 && millis() - scanStamp < 15000) return;
  int n = WiFi.scanNetworks();
  String o;
  for (int i = 0; i < n && i < 20; i++) {
    o += "<option value='";
    o += WiFi.SSID(i);
    o += "'>";
  }
  WiFi.scanDelete();
  scanOptions = o;
  scanStamp = millis();
}

static String buildPage() {
  refreshScan();
  String p;
  p.reserve(2600);
  p += F("<!DOCTYPE html><html><head><meta charset='utf-8'>"
         "<meta name='viewport' content='width=device-width,initial-scale=1'>"
         "<title>Cygnuz RFX</title><style>"
         "body{font-family:sans-serif;margin:16px;background:#111;color:#eee}"
         "h2{color:#e06cf0}label{font-size:13px;color:#aaa}"
         "input,select{width:100%;padding:9px;margin:4px 0 10px;box-sizing:border-box;"
         "background:#222;color:#eee;border:1px solid #444;border-radius:5px}"
         "button{padding:11px;width:100%;border:0;border-radius:5px;font-size:15px}"
         ".save{background:#2c7;color:#012}.forget{background:#833;color:#fdd;margin-top:14px}"
         ".ok{color:#5f5}.bad{color:#f88}.box{background:#1b1b1b;padding:12px;border-radius:7px;margin-bottom:14px}"
         "</style></head><body><h2>Cygnuz RFX &mdash; Wi-Fi Setup</h2><div class='box'>");
  if (WiFi.status() == WL_CONNECTED) {
    p += F("<span class='ok'>&#9679; Connected</span><br>SSID: ");
    p += WiFi.SSID();
    p += F("<br>IP: ");
    p += WiFi.localIP().toString();
    p += F("<br>RSSI: ");
    p += String(WiFi.RSSI());
    p += F(" dBm");
  } else {
    p += F("<span class='bad'>&#9679; Not connected</span>");
  }
  p += F("</div><form method='POST' action='/save'>"
         "<label>Network</label>"
         "<input list='nets' name='ssid' autocomplete='off' value='");
  p += staSsid;
  p += F("'><datalist id='nets'>");
  p += scanOptions;
  p += F("</datalist><label>Password</label>"
         "<input type='password' name='pass' autocomplete='off'>"
         "<button class='save' type='submit'>Save &amp; Connect</button></form>"
         "<form method='POST' action='/forget'>"
         "<button class='forget' type='submit'>Forget Wi-Fi</button></form>"
         "</body></html>");
  return p;
}

static void handleRoot() {
  server.send(200, "text/html", buildPage());
}

static void handleSave() {
  staSsid = server.arg("ssid");
  staPass = server.arg("pass");
  prefs.begin("wifi", false);
  prefs.putString("ssid", staSsid);
  prefs.putString("pass", staPass);
  prefs.end();
  server.send(200, "text/html",
              F("<!DOCTYPE html><html><head><meta name='viewport' "
                "content='width=device-width,initial-scale=1'>"
                "<meta http-equiv='refresh' content='10;url=/'></head>"
                "<body style='font-family:sans-serif;background:#111;color:#eee;margin:16px'>"
                "Saved. Connecting&hellip; this page returns to status in 10s "
                "(the device screen also shows the IP once joined)."
                "<br><br><a style='color:#6cf' href='/'>back</a></body></html>"));
  WiFi.begin(staSsid.c_str(), staPass.c_str());
  sysLogger(INFO, "WiFi saved");
}

static void handleForget() {
  prefs.begin("wifi", false);
  prefs.clear();
  prefs.end();
  staSsid = "";
  staPass = "";
  WiFi.disconnect(false, true);  // drop link, erase STA config
  wifiConnected = false;
  sysInfoUpdate = true;
  server.send(200, "text/html",
              F("<!DOCTYPE html><html><head><meta http-equiv='refresh' content='2;url=/'>"
                "</head><body style='font-family:sans-serif;background:#111;color:#eee;margin:16px'>"
                "Wi-Fi forgotten.</body></html>"));
  sysLogger(WARN, "WiFi forgotten");
}

// Captive-portal catch-all: bounce any unknown host/path to the setup page.
static void handleNotFound() {
  server.sendHeader("Location", String("http://") + WiFi.softAPIP().toString() + "/", true);
  server.send(302, "text/plain", "");
}

static uint32_t lastDiscLog = 0;

static void onWifiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      wifiConnected = true;
      sysInfoUpdate = true;
      sysLogger(INFO, (String("IP ") + WiFi.localIP().toString()).c_str());
      break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED:
      if (wifiConnected) {
        wifiConnected = false;
        sysInfoUpdate = true;
      }
      // Reason code tells us why a connect failed; rate-limited so the STA
      // retry storm doesn't flood the TFT log.
      if (millis() - lastDiscLog > 4000) {
        lastDiscLog = millis();
        char m[18];
        snprintf(m, sizeof(m), "WiFi fail %u", info.wifi_sta_disconnected.reason);
        sysLogger(WARN, m);
      }
      break;
    default:
      break;
  }
}

void wifiPortalBegin() {
  WiFi.persistent(false);     // we manage credentials in our own NVS namespace
  WiFi.onEvent(onWifiEvent);
  WiFi.mode(WIFI_AP_STA);
  // Keep WiFi TX power low: this is a close-range local portal, and the lower
  // current draw helps the shared 3.3 V rail cope with SIM800 + 3x nRF.
  WiFi.setTxPower(WIFI_POWER_8_5dBm);
  bool apOk = WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASS);
  sysLogger(apOk ? INFO : ERR, apOk ? "WiFi AP up" : "WiFi AP fail");
  dns.start(53, "*", WiFi.softAPIP());

  prefs.begin("wifi", true);  // read-only load of saved creds
  staSsid = prefs.getString("ssid", "");
  staPass = prefs.getString("pass", "");
  prefs.end();

  if (staSsid.length()) {
    WiFi.begin(staSsid.c_str(), staPass.c_str());
    sysLogger(INFO, "WiFi connecting");
  } else {
    sysLogger(INFO, "WiFi portal up");
  }

  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.on("/forget", HTTP_POST, handleForget);
  server.onNotFound(handleNotFound);
  server.begin();
  portalStarted = true;
}

void wifiPortalLoop() {
  if (!portalStarted) return;
  dns.processNextRequest();
  server.handleClient();
}

void wifiPortalStatus() {
  // Keep each log line short (the TFT log doesn't wrap): one value per line.
  if (WiFi.status() == WL_CONNECTED) {
    sysLogger(INFO, (String("STA ") + WiFi.localIP().toString()).c_str());
  } else {
    sysLogger(WARN, "STA down");
  }
  sysLogger(INFO, (String("AP ") + WiFi.softAPIP().toString()).c_str());
}

void wifiPortalForget() {
  prefs.begin("wifi", false);
  prefs.clear();
  prefs.end();
  staSsid = "";
  staPass = "";
  WiFi.disconnect(false, true);
  wifiConnected = false;
  sysInfoUpdate = true;
  sysLogger(WARN, "WiFi forgotten");
}

bool wifiPortalConnected() {
  return WiFi.status() == WL_CONNECTED;
}
