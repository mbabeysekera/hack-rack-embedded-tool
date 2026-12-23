#ifndef WIFI_PORTAL_H_
#define WIFI_PORTAL_H_

#include <Arduino.h>

// ---------------------------------------------------------------------------
// Wi-Fi provisioning + status portal.
//
// The device always runs a WPA2-protected setup SoftAP ("Cygnuz-RFX-Setup")
// and, in parallel (AP+STA), connects to whatever home network the user saved
// through the web page. Credentials live in NVS (Preferences), so no SSID or
// password is hard-coded. A captive-portal DNS redirect makes the setup page
// pop up automatically when a phone joins the setup AP.
//
// HTTP only (no TLS): the setup AP's WPA2 encrypts the link while credentials
// are entered, which is enough for a local, bench/learning tool. The nRF
// jammer is deliberately NOT controlled here -- a 2.4 GHz jam knocks out this
// same Wi-Fi link, so jamming stays on the serial AT interface.
// ---------------------------------------------------------------------------

#define WIFI_AP_SSID "Cygnuz-RFX-Setup"
#define WIFI_AP_PASS "cygnuzrfx"  // >= 8 chars (WPA2 requirement) for the setup AP

void wifiPortalBegin();      // start AP+STA, web server, DNS; call once in setup()
void wifiPortalLoop();       // service DNS + HTTP; call each loop() pass when not jamming
void wifiPortalStatus();     // log AP/STA status to the console + TFT
void wifiPortalForget();     // clear saved credentials and drop the STA link
bool wifiPortalConnected();  // true when the STA side is joined to a network

#endif
