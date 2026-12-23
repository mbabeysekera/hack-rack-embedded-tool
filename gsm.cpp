#include "gsm.h"

static char gsm_rx_buffer[GSM_RX_BUFFER_SIZE];

int8_t gsmWrite(const char* command) {
  uint8_t tempIndex = 0;

  busSelect(GSM_BUS);
  busControl(BUS_ENABLE);
  memset(gsm_rx_buffer, 0, GSM_RX_BUFFER_SIZE);
  //Clear RX buffer after selecting the bus
  while (Serial2.available()) {
    Serial2.read();
  }

  Serial2.println(command);
  unsigned long timeStart = millis();

  while (millis() - timeStart < GSM_CMD_TIMEOUT) {
    while (Serial2.available()) {
      if (tempIndex >= (GSM_RX_BUFFER_SIZE - 1)) {
        busControl(BUS_DISABLE);
        sysLogger(ERR, "GSM exceeded buffer");
        return -1;
      }
      gsm_rx_buffer[tempIndex] = Serial2.read();
      tempIndex++;
      gsm_rx_buffer[tempIndex] = '\0';
    }

    if (tempIndex > 0 && (strstr(gsm_rx_buffer, "OK\r\n") != NULL || strstr(gsm_rx_buffer, "ERROR\r\n") != NULL || strstr(gsm_rx_buffer, ">") != NULL)) {
      break;
    }
    delay(1);
  }
  busControl(BUS_DISABLE);
  if (tempIndex == 0) {
    sysLogger(ERR, "GSM response timeout");
    return 0;
  }
  Serial.println(gsm_rx_buffer);
  Serial.flush();
  return 1;
}

bool gsmWriteAndValidateResponse(const char* command, const char* response) {
  gsmWrite(command);
  if (strstr(gsm_rx_buffer, response) != NULL) {
    sysLogger(INFO, "GSM response valid");
    return true;
  } else {
    sysLogger(ERR, "GSM response invalid");
    return false;
  };
}

void gsmRead() {
  busSelect(GSM_BUS);
  while (Serial2.available()) {
    Serial.write(Serial2.read());
  }
}

void gsmIsReady() {
  uint32_t timeStart = millis();
  while (millis() - timeStart < 10000) {
    sysLogger(INFO, "GSM initializing...");
    if (gsmWriteAndValidateResponse("AT", "OK\r\n") > 0) {
      sysLogger(INFO, "GSM module ready");
      return;
    } else {
      sysLogger(ERR, "GSM module failed");
    };
  }
  sysLogger(ERR, "GSM module timeout!");
}

void gsmSetTextMode() {
  sysLogger(INFO, "GSM set txt mode");
  gsmWrite(GSM_TEXT_MODE);
}

void gsmStopCommandEcho() {
  sysLogger(INFO, "GSM echo stopped");
  gsmWrite("ATE0");
}

void gsmDisable() {
  sysLogger(INFO, "GSM disable radio");
  gsmWrite(GSM_TURN_OFF_CELL);
}

void gsmEnableRadio() {
  sysLogger(INFO, "GSM enable radio");
  gsmWrite(GSM_TURN_ON_RF);
}

void gsmEnableFlightMode() {
  sysLogger(INFO, "GSM flight mode on");
  gsmWrite(GSM_TURN_OFF_RF);
}

void gsmGetSIMStatus() {
  sysLogger(INFO, "GSM sim status");
  gsmWrite(GSM_SIM_STATUS);
}

uint8_t gsmGetSignalStrength() {
  sysLogger(INFO, "GSM signal strength");
  gsmWrite(GSM_GET_SIGNAL_STRENGTH);
  const char* csqPtr = strstr(gsm_rx_buffer, "+CSQ:");
  if (csqPtr == NULL) return 0;
  uint8_t signalStrength = 0;
  // %hhu safely writes 1 byte into uint8_t without stack corruption
  if (sscanf(csqPtr, "+CSQ: %hhu,", &signalStrength) == 1) {
    // 99 indicates unknown/no signal on SIM800
    if (signalStrength == 99 || signalStrength > 31) {
      return 0;
    }
    return signalStrength;
  }
  return 0;
}

void gsmSendSMS(const char* number, const char* message) {
  gsmIsReady();
  gsmSetTextMode();
  char cmdBuf[40];
  snprintf(cmdBuf, sizeof(cmdBuf), "AT+CMGS=\"%s\"", number);

  if (!gsmWriteAndValidateResponse(cmdBuf, ">")) {
    sysLogger(ERR, "SMS prompt not received");
    return;
  }

  // Build message body + Ctrl+Z (0x1A)
  char msgBuf[162];  // 160 chars max for standard SMS + 0x1A + '\0'
  snprintf(msgBuf, sizeof(msgBuf), "%s\x1A", message);

  if (gsmWrite(msgBuf) <= 0) {
    sysLogger(ERR, "SMS send failed");
    return;
  }

  if (strstr(gsm_rx_buffer, "+CMGS:") != NULL || strstr(gsm_rx_buffer, "OK\r\n") != NULL) {
    sysLogger(INFO, "SMS sent successfully");
    return;
  }

  sysLogger(ERR, "SMS send error");
  return;
}
