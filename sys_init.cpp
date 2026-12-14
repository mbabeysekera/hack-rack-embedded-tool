#include "sys_init.h"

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
      Serial.println(cmdToExec);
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

  } else if (cmdToExec.startsWith("WiFi_")) {

  } else if (cmdToExec.startsWith("BLE_")) {

  } else {
  }
}

void sysGPSHandler() {
  String gpsCommand = cmdToExec.substring(4);
  if (gpsCommand == "ENABLE") {
    gpsStatus = 1;
    sysLogger(INFO, "GPS Enabled");
    Serial.println("GPS Enabled");
  } else if (gpsCommand == "DISABLE") {
    gpsStatus = 0;
    sysLogger(INFO, "GPS Disabled");
    Serial.println("GPS Disabled");
  }
}

void sysGSMHandler() {
  String gsmCommand = cmdToExec.substring(4);
  if (gsmCommand == "ENABLE") {
    gsmStatus = 1;
    sysLogger(INFO, "GSM Enabled");
    Serial.println("GSM Enabled");
  } else if (gsmCommand == "DISABLE") {
    gsmStatus = 0;
    sysLogger(INFO, "GSM Disabled");
    Serial.println("GSM Disabled");
  }
}