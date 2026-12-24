#ifndef GEOFENCE_h_
#define GEOFENCE_h_

#include <Arduino.h>

// Geofence: watch the GPS fix against a stored centre + radius and SMS an
// alert on each boundary crossing (enter and exit). Settings live in NVS so
// they survive a reboot. The SMS is sent via the GSM module, so the modem is
// powered up on demand when a crossing fires.

#define GEO_NVS            "geo"   // Preferences namespace
#define GEO_DEFAULT_RADIUS 100     // metres
#define GEO_HYST_M         15      // metres of hysteresis to stop boundary flapping
#define GEO_MIN_ALERT_MS   20000   // min gap between alerts (ms)
#define GEO_PHONE_MAX      20      // max phone-number length (+ country code)

void geoBegin();                           // load saved settings from NVS
void geoLoop();                            // evaluate the latest fix (call each loop)
void geoSetCenterHere();                   // use the live GPS fix as the centre
void geoSetCenter(double lat, double lon); // set the centre explicitly
void geoSetRadius(uint32_t metres);
void geoSetPhone(const char* number);
void geoArm();
void geoDisarm();
void geoStatus();
bool geoArmed();

#endif
