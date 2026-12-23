#include "sys_config.h"
#include <Adafruit_GFX.h>
#include <Adafruit_ST7735.h>
#include <SPI.h>
#include "sys_init.h"
#include "pcf8574.h"
#include "rx_tx_bus.h"
#include "gps.h"
#include "gsm.h"
#include "nrf_node.h"

const uint8_t address[] = "node0";

uint8_t counter = 0;

void setup() {
  sysInit();
  sysDisplayInfo();
  gsmIsReady();
  gsmStopCommandEcho();
  gsmGetSIMStatus();
  gsmGetSignalStrength();
  gsmEnableFlightMode();

  initNRFNodes(RF24_PA_MAX, 4);
  setNRFNetwork(address);
}

void loop() {
  sysCmdHandler();
  if (sysInfoUpdate) sysInfo();
  if (gpsStatus) gpsRead();
  if (gsmStatus == 1) {
    gsmEnableRadio();
    gsmStatus = 2; // Handover GSM handling to the system
  } else if (gsmStatus == 2) {
    gsmSigStrength = gsmGetSignalStrength();
    counter++;
    if ( gsmSigStrength < 99 && gsmSigStrength > 0) {
      sysInfoUpdate = true;
    }
  }
  if (counter == 10) {
    gsmSendSMS("+94716629355", "test message");
  }
  // float payload = 0.02f;
  // broadcastNRFData(&payload, sizeof(payload));
  delay(1000);
}
