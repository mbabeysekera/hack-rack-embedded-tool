#include "gps.h"

// static char gps_rx_buffer[GPS_RX_BUFFER_SIZE];
static uint8_t nmeaFieldCounter = 0;
static uint8_t arrayIdx = 0;
static bool isNMEAString = false;
static bool gpsNewSentence = false;  // set when a complete GPRMC is parsed
static uint8_t parityCheck = 0x00;

struct GPSAttributes {
  char nmeaIdf[6];
  char latitude[15];
  char longitude[15];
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
    nmeaFieldCounter = 0;
    arrayIdx = 0;
    isNMEAString = false;
    return;
  }
  if (byte == ',') {
    nmeaFieldCounter++;
    arrayIdx = 0;
    // The comma after field 5 (longitude) means a GPRMC fix line is complete:
    // both latitude (field 3) and longitude (field 5) have now been captured.
    if (nmeaFieldCounter == 6 && isNMEAString) {
      gpsNewSentence = true;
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










