#ifndef GSM_h_
#define GSM_h_

#include <Arduino.h>
#include "sys_init.h"
#include "rx_tx_bus.h"

#define GSM_BUS           BUS_00_SELECT
#define GSM_CMD_TIMEOUT   20000

#define GSM_RX_BUFFER_SIZE 128

#define GSM_TURN_OFF_CELL       "AT+CFUN=0"
#define GSM_TURN_ON_RF          "AT+CFUN=1"
#define GSM_TURN_OFF_RF         "AT+CFUN=4"
#define GSM_SIM_STATUS          "AT+CPIN?"
#define GSM_GET_SIGNAL_STRENGTH "AT+CSQ"
#define GSM_TEXT_MODE           "AT+CMGF=1"
#define GSM_NETWORK_REG         "AT+CREG?"

#define GSM_REG_TIMEOUT   30000  // ms to wait for network registration
#define GSM_POLL_TIMEOUT  1500   // ms, short timeout for cosmetic signal polls
#define GSM_SIG_NO_READING 0xFF  // gsmPollSignal(): no reading this round

bool gsmWriteAndValidateResponse(const char* command, const char* response);
int8_t gsmWrite(const char* command);
void gsmRead();
void gsmIsReady();
void gsmSetTextMode();
void gsmStopCommandEcho();
void gsmGetSIMStatus();
uint8_t gsmGetSignalStrength();
uint8_t gsmPollSignal();
bool gsmWaitForNetwork(uint32_t timeoutMs);
void gsmLogModemError();
void gsmDisable();
void gsmEnableRadio();
void gsmEnableFlightMode();
void gsmSendSMS(const char* number, const char* message);

#endif