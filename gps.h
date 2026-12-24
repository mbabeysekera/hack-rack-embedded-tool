#ifndef GPS_h_
#define GPS_h_

#include <Arduino.h>
#include "sys_init.h"
#include "rx_tx_bus.h"

// #define GPS_RX_BUFFER_SIZE  128

#define GPS_BUS             BUS_01_SELECT
#define GPS_TIMEOUT         2000

void gpsWrite(const char* command);
void ingestGPSBytes(char byte);
void gpsRead();

// --- fix access for consumers (e.g. geofence) ---------------------------
bool gpsHasValidFix();                       // last GPRMC status was 'A'
bool gpsGetLatLon(double* lat, double* lon); // signed decimal degrees; false if no fix
bool gpsNewFixReady();                       // a GPRMC completed since last consume
void gpsConsumeNewFix();                      // clear the "new fix" flag

#endif