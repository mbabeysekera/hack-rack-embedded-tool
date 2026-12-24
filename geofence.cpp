#include "geofence.h"
#include <Preferences.h>
#include <math.h>
#include "sys_init.h"
#include "gps.h"
#include "gsm.h"

static Preferences geoPrefs;

static double   centerLat = 0.0;
static double   centerLon = 0.0;
static uint32_t radiusM   = GEO_DEFAULT_RADIUS;
static char     phone[GEO_PHONE_MAX] = { 0 };
static bool     haveCenter = false;
static bool     armed      = false;

// Crossing state: -1 unknown (baseline not set yet), 0 outside, 1 inside.
static int8_t   lastInside  = -1;
static uint32_t lastAlertMs = 0;

// --- persistence --------------------------------------------------------
static void geoSave() {
  geoPrefs.begin(GEO_NVS, false);
  geoPrefs.putDouble("lat", centerLat);
  geoPrefs.putDouble("lon", centerLon);
  geoPrefs.putUInt("rad", radiusM);
  geoPrefs.putString("phone", phone);
  geoPrefs.putBool("have", haveCenter);
  geoPrefs.putBool("armed", armed);
  geoPrefs.end();
}

void geoBegin() {
  geoPrefs.begin(GEO_NVS, true);  // read-only
  centerLat  = geoPrefs.getDouble("lat", 0.0);
  centerLon  = geoPrefs.getDouble("lon", 0.0);
  radiusM    = geoPrefs.getUInt("rad", GEO_DEFAULT_RADIUS);
  haveCenter = geoPrefs.getBool("have", false);
  armed      = geoPrefs.getBool("armed", false);
  String p   = geoPrefs.getString("phone", "");
  geoPrefs.end();
  p.toCharArray(phone, sizeof(phone));
  lastInside = -1;  // re-baseline on boot; never alert on the first fix
  if (armed) sysLogger(INFO, "GEO armed (saved)");
}

// --- distance -----------------------------------------------------------
// Haversine great-circle distance in metres between two lat/lon points.
static double geoDistanceM(double lat1, double lon1, double lat2, double lon2) {
  const double R = 6371000.0;  // Earth radius (m)
  const double d2r = 0.017453292519943295;  // pi/180
  double dLat = (lat2 - lat1) * d2r;
  double dLon = (lon2 - lon1) * d2r;
  double a = sin(dLat / 2) * sin(dLat / 2)
           + cos(lat1 * d2r) * cos(lat2 * d2r) * sin(dLon / 2) * sin(dLon / 2);
  return R * 2 * atan2(sqrt(a), sqrt(1 - a));
}

// --- alerting -----------------------------------------------------------
static void geoSendAlert(bool entered, double lat, double lon) {
  char msg[160];
  snprintf(msg, sizeof(msg),
           "Cygnuz RFX: %s zone. %.6f,%.6f https://maps.google.com/?q=%.6f,%.6f",
           entered ? "ENTERED" : "LEFT", lat, lon, lat, lon);
  sysLogger(WARN, entered ? "GEO enter alert" : "GEO exit alert");
  gsmSendSMS(phone, msg);  // powers the modem up + waits for registration
}

void geoLoop() {
  if (!armed) return;
  if (!gpsNewFixReady()) return;
  gpsConsumeNewFix();

  double lat, lon;
  if (!gpsGetLatLon(&lat, &lon)) return;  // no valid fix this round

  double dist = geoDistanceM(centerLat, centerLon, lat, lon);

  // Apply hysteresis so a point hovering on the boundary does not flap.
  int8_t nowInside;
  if (lastInside == 1) {
    nowInside = (dist > radiusM + GEO_HYST_M) ? 0 : 1;
  } else if (lastInside == 0) {
    nowInside = (dist < radiusM - GEO_HYST_M) ? 1 : 0;
  } else {
    nowInside = (dist <= radiusM) ? 1 : 0;  // first fix sets the baseline only
  }

  if (lastInside != -1 && nowInside != lastInside) {
    if (millis() - lastAlertMs >= GEO_MIN_ALERT_MS) {
      lastAlertMs = millis();
      geoSendAlert(nowInside == 1, lat, lon);
    }
  }
  lastInside = nowInside;
}

// --- configuration ------------------------------------------------------
void geoSetCenter(double lat, double lon) {
  centerLat = lat;
  centerLon = lon;
  haveCenter = true;
  lastInside = -1;  // re-baseline against the new centre
  geoSave();
  sysLogger(INFO, "GEO center set");
}

void geoSetCenterHere() {
  double lat, lon;
  if (!gpsGetLatLon(&lat, &lon)) {
    sysLogger(ERR, "GEO no fix");
    return;
  }
  geoSetCenter(lat, lon);
}

void geoSetRadius(uint32_t metres) {
  if (metres == 0) metres = GEO_DEFAULT_RADIUS;
  radiusM = metres;
  geoSave();
  sysLogger(INFO, "GEO radius set");
}

void geoSetPhone(const char* number) {
  if (number == NULL || number[0] == '\0') {
    sysLogger(ERR, "GEO phone empty");
    return;
  }
  snprintf(phone, sizeof(phone), "%s", number);
  geoSave();
  sysLogger(INFO, "GEO phone set");
}

void geoArm() {
  if (!haveCenter) { sysLogger(ERR, "GEO no center"); return; }
  if (phone[0] == '\0') { sysLogger(ERR, "GEO no phone"); return; }
  if (!gpsStatus) { sysLogger(ERR, "GEO need GPS on"); return; }
  armed = true;
  lastInside = -1;  // baseline on the next fix; no spurious first alert
  geoSave();
  sysLogger(WARN, "GEO armed");
}

void geoDisarm() {
  armed = false;
  geoSave();
  sysLogger(INFO, "GEO disarmed");
}

bool geoArmed() {
  return armed;
}

void geoStatus() {
  // Short line to the TFT log, full detail to the PC serial.
  sysLogger(INFO, armed ? "GEO armed" : "GEO off");
  Serial.print("GEO armed=");
  Serial.print(armed ? "yes" : "no");
  Serial.print(" center=");
  if (haveCenter) {
    Serial.print(centerLat, 6);
    Serial.print(",");
    Serial.print(centerLon, 6);
  } else {
    Serial.print("unset");
  }
  Serial.print(" radius=");
  Serial.print(radiusM);
  Serial.print("m phone=");
  Serial.print(phone[0] ? phone : "unset");

  double lat, lon;
  if (gpsGetLatLon(&lat, &lon) && haveCenter) {
    Serial.print(" dist=");
    Serial.print(geoDistanceM(centerLat, centerLon, lat, lon), 1);
    Serial.print("m");
  }
  Serial.println();
}
