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
#include "wifi_portal.h"
#include "geofence.h"

const uint8_t address[] = "node0";

void setup() {
  sysInit();
  sysDisplayInfo();
  gsmIsReady();
  gsmStopCommandEcho();
  gsmGetSIMStatus();
  gsmGetSignalStrength();
  gsmEnableFlightMode();  // start with the cellular RF off; GSM_ENABLE turns it on

  initNRFNodes(RF24_PA_MAX, 4);
  setNRFNetwork(address);

  wifiPortalBegin();  // setup AP + connect to saved network + serve config page
  geoBegin();         // load saved geofence settings from NVS
  sysInfoUpdate = true;
}

void loop() {
  static uint32_t lastGsmPoll = 0;

  sysCmdHandler();

  // When a carrier/sweep is running it owns the CPU: hop as fast as possible
  // and skip the blocking UART work so coverage stays dense.
  if (nrfCarrierActive()) {
    nrfSweepStep();
    if (sysInfoUpdate) sysInfo();
    return;  // jamming also kills our own Wi-Fi link, so the portal is idle here
  }

  // Passive spectrum scan owns the display panel; sample one offset per pass
  // and keep serving serial so NRF_STOP stays responsive.
  if (nrfScanActive()) {
    nrfScanStep();
    if (sysInfoUpdate) sysInfo();
    return;
  }

  wifiPortalLoop();  // service captive-DNS + HTTP (only when not jamming)

  // GSM state machine (non-blocking apart from the AT round-trips).
  if (gsmStatus == 1) {
    gsmEnableRadio();
    gsmStatus = 2;  // hand over GSM handling to the system
    sysInfoUpdate = true;
  } else if (gsmStatus == 2 && millis() - lastGsmPoll >= 5000) {
    // Cosmetic status-bar refresh only: keep the last value on a missed
    // round, and redraw only when the level actually changed.
    lastGsmPoll = millis();
    uint8_t sig = gsmPollSignal();
    if (sig != GSM_SIG_NO_READING && sig != gsmSigStrength) {
      gsmSigStrength = sig;
      sysInfoUpdate = true;
    }
  }

  if (gpsStatus) gpsRead();
  geoLoop();  // check the latest fix against the fence (no-op unless armed)
  if (sysInfoUpdate) sysInfo();
}
