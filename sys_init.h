#ifndef SYS_INIT_h_
#define SYS_INIT_h_

#include <Arduino.h>
#include "sys_config.h"
#include <Adafruit_ST7735.h>
#include <Adafruit_GFX.h>
#include <SPI.h>
#include "pcf8574.h"

extern SPIClass hspi;
extern Adafruit_ST7735 tft;
extern uint8_t currMode;

extern String sysMode;
extern String sysCmd;
extern String cmdToExec;

extern bool pcConnected;
extern bool wifiConnected;
extern bool sysInfoUpdate;

extern uint8_t gpsStatus;
extern uint8_t gsmStatus;
extern uint8_t nrfStatus;
extern uint8_t wifiStatus;
extern uint8_t bleStatus;

extern uint8_t gsmSigStrength;

typedef enum {
  INFO = 0,
  WARN = 1,
  ERR = 2,
} LogType;

void sysInit();
void sysDisplayInfo();
void sysInfo();
void sysMessagePrint(uint16_t color, const char* message);
void sysLogFormatter(uint16_t color, const char* messageType, const char* message);
void sysLogger(LogType type, const char* message);
void sysLogReset();
void sysSpectrumRender(const uint8_t* counts, uint8_t low, uint8_t high, uint8_t frameMax);
void sysCmdHandler();
void sysCmdExecutor();
void sysGPSHandler();
void sysGSMHandler();
void sysNRFHandler();
void sysBLEHandler();
void sysWiFiHandler();
void sysGEOHandler();

#endif