#include "sys_init.h"
#include "gps.h"
#include "gsm.h"
#include "nrf_node.h"
#include "wifi_portal.h"
#include "geofence.h"

static uint8_t displayLinesCounter = 68;

SPIClass hspi = SPIClass(HSPI);
Adafruit_ST7735 tft = Adafruit_ST7735(&hspi, TFT_CS, TFT_DC, TFT_RST);
String sysMode;
String sysCmd;
String cmdToExec;
uint8_t currMode = 0;
bool pcConnected = false;
bool wifiConnected = false;
bool sysInfoUpdate = false;

uint8_t gpsStatus = 0;
uint8_t gsmStatus = 0;
uint8_t nrfStatus = 0;
uint8_t wifiStatus = 0;
uint8_t bleStatus = 0;

uint8_t gsmSigStrength = 0;

void sysInit() {
  Serial.begin(115200);
  Serial2.begin(115200, SERIAL_8N1, RX2, TX2);
  Wire.begin(SDA_PIN, SCL_PIN);
  initPCF8574();
  hspi.begin(TFT_SCLK, -1, TFT_MOSI, -1);
  tft.initR(INITR_BLACKTAB);
  tft.setRotation(3);
  tft.enableDisplay(false);
  sysMode.reserve(32);
  sysCmd.reserve(64);
  cmdToExec.reserve(64);
  sysInfoUpdate = true;
}

void sysDisplayInfo() {
  tft.enableDisplay(true);
  writePCF8574Pin(BACKLIT_PIN, true);
  tft.fillScreen(ST7735_BLACK);
  tft.setTextColor(ST7735_MAGENTA);
  tft.drawRect(0, 0, 160, 65, ST7735_WHITE);
  tft.drawRect(0, 66, 160, 62, ST7735_GREEN);
  tft.fillRect(1, 67, 158, 60, ST7735_BLUE);
  tft.setCursor(2, 68);
}

void sysInfo() {
  switch (currMode) {
    case 0: sysMode = "Default"; break;
    case 1: sysMode = "NRF Transmitter"; break;
    case 2: sysMode = "NRF Receiver"; break;
    case 3: sysMode = "GSM Transceiver"; break;
    case 4: sysMode = "WiFi Jammer"; break;
    case 5: sysMode = "BLE Jammer"; break;
    case 6: sysMode = "NRF Spectrum"; break;
  }
  tft.setTextSize(1);
  tft.setCursor(2, 2);
  tft.fillRect(1, 1, 158, 63, ST7735_BLACK);
  tft.setTextColor(ST7735_MAGENTA);
  tft.print("Mode: ");
  tft.println(sysMode);
  tft.setCursor(2, 12);
  tft.print("PC  : ");
  tft.println(pcConnected ? "Connected" : "Disconnected");
  tft.setCursor(2, 22);
  tft.print("WiFi: ");
  tft.println(wifiConnected ? "Connected" : "Disconnected");
  tft.setCursor(2, 33);
  tft.print("GSM : ");
  tft.print(gsmStatus == 1 ? "On" : "Off");
  tft.print(" -- Sig: ");
  tft.print(gsmStatus == 2 ? gsmSigStrength : 0);
  tft.println();
  sysInfoUpdate = false;
}

void sysMessagePrint(uint16_t color, const char* message) {
  tft.setTextColor(color);
  tft.setTextSize(1);
  tft.print(message);
}

void sysLogFormatter(uint16_t color, const char* messageType, const char* message) {
  if (displayLinesCounter >= 121) {
    displayLinesCounter = 68;
    tft.fillRect(1, 67, 158, 60, ST7735_BLUE);
    tft.setCursor(2, displayLinesCounter);
    tft.setTextSize(1);
  }
  Serial.print(messageType);
  Serial.println(message);
  tft.setCursor(2, displayLinesCounter);
  sysMessagePrint(color, messageType);
  sysMessagePrint(color, message);
  tft.println();
  displayLinesCounter = displayLinesCounter + 10;
}

void sysLogger(LogType type, const char* message) {
  switch (type) {
    case INFO: sysLogFormatter(ST7735_GREEN, "info: ", message); break;
    case WARN: sysLogFormatter(ST7735_YELLOW, "warn: ", message); break;
    case ERR: sysLogFormatter(ST7735_RED, "err: ", message); break;
  }
}

// Clear the bottom panel and rewind the log cursor to the top of it. Used
// when a full-panel view (e.g. the spectrum plot) hands control back.
void sysLogReset() {
  displayLinesCounter = 68;
  tft.fillRect(1, 67, 158, 60, ST7735_BLUE);
  tft.setCursor(2, displayLinesCounter);
  tft.setTextSize(1);
}

// Draw a live spectrum bar graph across the bottom panel. counts[low..high]
// hold the per-channel RPD hit tally for this frame; frameMax is full scale.
void sysSpectrumRender(const uint8_t* counts, uint8_t low, uint8_t high, uint8_t frameMax) {
  const int16_t PX = 1, PY = 67, PW = 158, PH = 60;
  const int16_t base = PY + PH - 1;      // baseline (bottom of the bars)
  const int16_t barMax = PH - 10;        // leave the top row for the label
  const uint16_t span = (uint16_t)(high - low + 1);

  tft.fillRect(PX, PY, PW, PH, ST7735_BLACK);

  // Faint markers at Wi-Fi channels 1 / 6 / 11 (nRF ch 12 / 37 / 62).
  const uint8_t wifiCh[3] = { 12, 37, 62 };
  for (uint8_t m = 0; m < 3; m++) {
    if (wifiCh[m] < low || wifiCh[m] > high) continue;
    int16_t x = PX + (int16_t)((uint32_t)(wifiCh[m] - low) * PW / span);
    tft.drawFastVLine(x, base - barMax, barMax, 0x2104);  // dim grey
  }

  uint8_t peakVal = 0, peakCh = low;
  for (uint16_t i = 0; i < span; i++) {
    uint8_t v = counts[low + i];
    if (v > peakVal) { peakVal = v; peakCh = (uint8_t)(low + i); }
    int16_t h = frameMax ? (int16_t)((uint32_t)v * barMax / frameMax) : 0;
    if (h <= 0) continue;
    int16_t x = PX + (int16_t)((uint32_t)i * PW / span);
    uint16_t color = (h > barMax * 2 / 3) ? ST7735_RED
                   : (h > barMax / 3)     ? ST7735_YELLOW
                                          : ST7735_GREEN;
    tft.drawFastVLine(x, base - h, h, color);
  }

  // Peak-frequency readout on the reserved top row of the panel.
  tft.setTextSize(1);
  tft.setTextColor(ST7735_WHITE);
  tft.setCursor(2, PY + 1);
  if (peakVal == 0) {
    tft.print("quiet");
  } else {
    tft.print("pk ");
    tft.print(2400 + peakCh);  // channel -> MHz
    tft.print("M");
  }
}

void sysCmdHandler() {
  if (Serial.available()) {
    sysCmd = Serial.readStringUntil('\n');
    sysCmd.trim();
    if (sysCmd == "AT") {
      pcConnected = true;
      sysInfoUpdate = true;
      sysLogger(INFO, "Connected to PC");
      Serial.println("Connected to PC");
    } else if (sysCmd == "AT+NAME?") {
      sysLogger(INFO, "Cygnuz RFX");
      Serial.println("Cygnuz RFX");
    } else if (sysCmd.startsWith("AT+CMD=")) {
      cmdToExec = sysCmd.substring(7);
      sysCmdExecutor();
      sysLogger(INFO, cmdToExec.c_str());
    }
    Serial.println("OK");
  }
}

void sysCmdExecutor() {
  if (cmdToExec.startsWith("GPS_")) {
    sysGPSHandler();
  } else if (cmdToExec.startsWith("GSM_")) {
    sysGSMHandler();
  } else if (cmdToExec.startsWith("NRF_")) {
    sysNRFHandler();
  } else if (cmdToExec.startsWith("WiFi_")) {
    sysWiFiHandler();
  } else if (cmdToExec.startsWith("BLE_")) {
    sysBLEHandler();
  } else if (cmdToExec.startsWith("GEO_")) {
    sysGEOHandler();
  } else {
    sysLogger(WARN, "Unknown command");
  }
}

void sysGPSHandler() {
  String gpsCommand = cmdToExec.substring(4);
  if (gpsCommand == "ENABLE") {
    gpsStatus = 1;
    sysLogger(INFO, "GPS Enabled");
  } else if (gpsCommand == "DISABLE") {
    gpsStatus = 0;
    busControl(BUS_DISABLE);  // cut the shared UART path to the GPS
    currMode = SYS_MODE_DEFAULT;
    sysInfoUpdate = true;
    sysLogger(INFO, "GPS Disabled");
  }
}

void sysGSMHandler() {
  String gsmCommand = cmdToExec.substring(4);
  if (gsmCommand == "ENABLE") {
    gsmStatus = 1;  // loop() turns the radio on and advances to state 2
    currMode = SYS_MODE_GSM;
    sysInfoUpdate = true;
    sysLogger(INFO, "GSM Enabled");
  } else if (gsmCommand == "DISABLE") {
    gsmStatus = 0;
    gsmEnableFlightMode();
    currMode = SYS_MODE_DEFAULT;
    sysInfoUpdate = true;
    sysLogger(INFO, "GSM Disabled");
  } else if (gsmCommand == "SIG") {
    gsmSigStrength = gsmGetSignalStrength();
    sysInfoUpdate = true;
  } else if (gsmCommand == "REG") {
    gsmWaitForNetwork(GSM_REG_TIMEOUT);
  } else if (gsmCommand.startsWith("SMS=")) {
    // Format: GSM_SMS=<number> <message...>  (number has no spaces)
    String rest = gsmCommand.substring(4);
    rest.trim();
    int sp = rest.indexOf(' ');
    if (sp < 0) {
      sysLogger(ERR, "SMS: need num + msg");
      return;
    }
    String number = rest.substring(0, sp);
    String message = rest.substring(sp + 1);
    gsmSendSMS(number.c_str(), message.c_str());
  } else if (gsmCommand.startsWith("AT=")) {
    // Raw AT passthrough to the SIM800 for live debugging; the response is
    // echoed to the PC serial by gsmWrite().
    String raw = gsmCommand.substring(3);
    gsmWrite(raw.c_str());
  } else {
    sysLogger(WARN, "GSM: unknown cmd");
  }
}

void sysNRFHandler() {
  String nrfCommand = cmdToExec.substring(4);
  if (nrfCommand == "TX") {
    float payload = 0.02f;
    bool ok = broadcastNRFData(&payload, sizeof(payload));
    sysLogger(ok ? INFO : ERR, ok ? "NRF TX ok" : "NRF TX fail");
  } else if (nrfCommand.startsWith("CARRIER=")) {
    uint8_t ch = (uint8_t)nrfCommand.substring(8).toInt();
    nrfStartCarrier(ch);
    currMode = SYS_MODE_RF_TX;
    sysInfoUpdate = true;
  } else if (nrfCommand == "SCAN") {
    nrfScanStart();  // passive RX energy scan of the 2.4 GHz band
    currMode = SYS_MODE_SPECTRUM;
    sysInfoUpdate = true;
  } else if (nrfCommand == "STOP") {
    if (nrfScanActive()) nrfScanStop();
    else nrfStopCarrier();
    currMode = SYS_MODE_DEFAULT;
    sysInfoUpdate = true;
  } else {
    sysLogger(WARN, "NRF: unknown cmd");
  }
}

void sysBLEHandler() {
  String bleCommand = cmdToExec.substring(4);
  if (bleCommand == "SWEEP") {
    nrfStartSweep();
    currMode = SYS_MODE_BLE_JAMMER;
    sysInfoUpdate = true;
  } else if (bleCommand == "ADV") {
    nrfStartBleAdv();
    currMode = SYS_MODE_BLE_JAMMER;
    sysInfoUpdate = true;
  } else if (bleCommand == "STOP") {
    nrfStopCarrier();
    currMode = SYS_MODE_DEFAULT;
    sysInfoUpdate = true;
  } else {
    sysLogger(WARN, "BLE: unknown cmd");
  }
}

void sysWiFiHandler() {
  // Wi-Fi provisioning portal control. Credentials are set via the web page
  // (AP "Cygnuz-RFX-Setup"); serial only reports status and clears creds.
  // Note: no jammer here -- a 2.4 GHz jam drops this link, so jamming stays on
  // the nRF (BLE_/NRF_) serial commands.
  String wifiCommand = cmdToExec.substring(5);  // strip "WiFi_"
  if (wifiCommand == "STATUS") {
    wifiPortalStatus();
  } else if (wifiCommand == "FORGET") {
    wifiPortalForget();
  } else {
    sysLogger(WARN, "WiFi bad cmd");
  }
}

void sysGEOHandler() {
  // Geofence control. Centre comes from the live fix (GEO_SET) or is typed in
  // (GEO_SETLL=lat,lon); arming needs a centre, a phone and GPS enabled.
  String geoCommand = cmdToExec.substring(4);  // strip "GEO_"
  if (geoCommand == "SET") {
    geoSetCenterHere();
  } else if (geoCommand.startsWith("SETLL=")) {
    String rest = geoCommand.substring(6);
    int comma = rest.indexOf(',');
    if (comma < 0) {
      sysLogger(ERR, "GEO need lat,lon");
      return;
    }
    double lat = rest.substring(0, comma).toDouble();
    double lon = rest.substring(comma + 1).toDouble();
    geoSetCenter(lat, lon);
  } else if (geoCommand.startsWith("RADIUS=")) {
    geoSetRadius((uint32_t)geoCommand.substring(7).toInt());
  } else if (geoCommand.startsWith("PHONE=")) {
    String num = geoCommand.substring(6);
    num.trim();
    geoSetPhone(num.c_str());
  } else if (geoCommand == "ARM") {
    geoArm();
  } else if (geoCommand == "DISARM") {
    geoDisarm();
  } else if (geoCommand == "STATUS") {
    geoStatus();
  } else {
    sysLogger(WARN, "GEO bad cmd");
  }
}