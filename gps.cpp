#include "gps.h"

// static char gps_rx_buffer[GPS_RX_BUFFER_SIZE];
static uint8_t nmeaFieldCounter = 0;
static uint8_t arrayIdx = 0;
static bool isNMEAString = false;
static bool gpsNewSentence = false;  // set when a complete GPRMC is parsed (print)
static bool gpsFixFresh = false;     // same event, consumed independently by geofence
static uint8_t parityCheck = 0x00;

struct GPSAttributes {
  char nmeaIdf[6];
  char latitude[15];
  char longitude[15];
  char status;  // GPRMC field 2: 'A' = valid fix, 'V' = void
  char ns;      // field 4: 'N' / 'S'
  char ew;      // field 6: 'E' / 'W'
};

static GPSAttributes gpsAttr;

void gpsWrite(const char* command) {
  busSelect(GPS_BUS);
  Serial2.println(command);
  Serial2.flush();
  busControl(BUS_DISABLE);
}

void ingestGPSBytes(char byte) {
  if (byte == '$') {
    memset(gpsAttr.nmeaIdf, 0, sizeof(gpsAttr.nmeaIdf));
    memset(gpsAttr.latitude, 0, sizeof(gpsAttr.latitude));
    memset(gpsAttr.longitude, 0, sizeof(gpsAttr.longitude));
    gpsAttr.status = 0;
    gpsAttr.ns = 0;
    gpsAttr.ew = 0;
    nmeaFieldCounter = 0;
    arrayIdx = 0;
    isNMEAString = false;
    return;
  }
  if (byte == ',') {
    nmeaFieldCounter++;
    arrayIdx = 0;
    // The comma after field 6 (E/W) means a GPRMC fix line is complete: status,
    // latitude, N/S, longitude and E/W have all now been captured.
    if (nmeaFieldCounter == 7 && isNMEAString) {
      gpsNewSentence = true;
      gpsFixFresh = true;
    }
    return;
  }
  if (nmeaFieldCounter == 0) {
    gpsAttr.nmeaIdf[arrayIdx++] = byte;
    gpsAttr.nmeaIdf[arrayIdx] = '\0';
    if (arrayIdx == 5 && strstr(gpsAttr.nmeaIdf, "GPRMC") != NULL) {
      isNMEAString = true;
    }
    return;
  }
  if (nmeaFieldCounter == 2 && isNMEAString == true) {
    gpsAttr.status = byte;  // single char 'A'/'V'
    return;
  }
  if (nmeaFieldCounter == 4 && isNMEAString == true) {
    gpsAttr.ns = byte;      // single char 'N'/'S'
    return;
  }
  if (nmeaFieldCounter == 6 && isNMEAString == true) {
    gpsAttr.ew = byte;      // single char 'E'/'W'
    return;
  }
  if (nmeaFieldCounter == 3 && isNMEAString == true) {
    // Keep one slot for the NUL terminator: valid data indices are
    // 0 .. sizeof-2, so the terminator write at [arrayIdx] stays in bounds.
    if (arrayIdx < sizeof(gpsAttr.latitude) - 1) {
      gpsAttr.latitude[arrayIdx] = byte;
      arrayIdx++;
      gpsAttr.latitude[arrayIdx] = '\0';
    }
    return;
  }
  if (nmeaFieldCounter == 5 && isNMEAString == true) {
    if (arrayIdx < sizeof(gpsAttr.longitude) - 1) {
      gpsAttr.longitude[arrayIdx] = byte;
      arrayIdx++;
      gpsAttr.longitude[arrayIdx] = '\0';
    }
    return;
  }
}

void gpsRead() {
  busSelect(GPS_BUS);
  busControl(BUS_ENABLE);

  while (Serial2.available()) {
    ingestGPSBytes(Serial2.read());
  }
  // Only emit once per freshly-parsed GPRMC line (~1 Hz) instead of on every
  // loop pass, which otherwise floods the log with duplicate readings.
  if (gpsNewSentence) {
    gpsNewSentence = false;
    Serial.print(gpsAttr.nmeaIdf);
    Serial.print(" ");
    Serial.print(gpsAttr.latitude);
    Serial.print(" ");
    Serial.println(gpsAttr.longitude);
  }
}

// Convert an NMEA ddmm.mmmm / dddmm.mmmm string to decimal degrees. The whole
// degrees are everything left of the last two digits before the decimal point;
// the rest are minutes. Works for both lat (dd) and lon (ddd) widths.
static double nmeaToDeg(const char* s) {
  double v = atof(s);
  int deg = (int)(v / 100.0);
  double minutes = v - (deg * 100.0);
  return deg + minutes / 60.0;
}

bool gpsHasValidFix() {
  return gpsAttr.status == 'A';
}

bool gpsGetLatLon(double* lat, double* lon) {
  if (gpsAttr.status != 'A') return false;
  double la = nmeaToDeg(gpsAttr.latitude);
  double lo = nmeaToDeg(gpsAttr.longitude);
  if (gpsAttr.ns == 'S') la = -la;
  if (gpsAttr.ew == 'W') lo = -lo;
  *lat = la;
  *lon = lo;
  return true;
}

bool gpsNewFixReady() {
  return gpsFixFresh;
}

void gpsConsumeNewFix() {
  gpsFixFresh = false;
}










