#include "gsm.h"

static char gsm_rx_buffer[GSM_RX_BUFFER_SIZE];

static int8_t gsmWriteCore(const char* command, uint32_t timeoutMs, bool verbose) {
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

  while (millis() - timeStart < timeoutMs) {
    while (Serial2.available()) {
      if (tempIndex >= (GSM_RX_BUFFER_SIZE - 1)) {
        busControl(BUS_DISABLE);
        if (verbose) sysLogger(ERR, "GSM exceeded buffer");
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
    if (verbose) sysLogger(ERR, "GSM response timeout");
    return 0;
  }
  if (verbose) {
    Serial.println(gsm_rx_buffer);
    Serial.flush();
  }
  return 1;
}

int8_t gsmWrite(const char* command) {
  return gsmWriteCore(command, GSM_CMD_TIMEOUT, true);
}

// Quiet, short-timeout signal read for the periodic status-bar update. This
// is cosmetic only: a missed round returns GSM_SIG_NO_READING so the caller
// keeps the last known value, and it never logs or blocks for the full
// command timeout (which previously spat a "response timeout" error when a
// poll collided with the modem finishing an SMS).
uint8_t gsmPollSignal() {
  if (gsmWriteCore(GSM_GET_SIGNAL_STRENGTH, GSM_POLL_TIMEOUT, false) <= 0) {
    return GSM_SIG_NO_READING;
  }
  const char* csqPtr = strstr(gsm_rx_buffer, "+CSQ:");
  if (csqPtr == NULL) return GSM_SIG_NO_READING;
  uint8_t s = 0;
  if (sscanf(csqPtr, "+CSQ: %hhu,", &s) == 1) {
    if (s == 99 || s > 31) return 0;  // unknown / no signal
    return s;
  }
  return GSM_SIG_NO_READING;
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

// Poll AT+CREG? until the modem reports it is registered on a network
// (stat 1 = registered home, stat 5 = registered roaming). Returns false
// on timeout. Without this, an SMS issued before registration completes
// fails with a +CMS ERROR / timeout -- the original failure symptom.
bool gsmWaitForNetwork(uint32_t timeoutMs) {
  uint32_t timeStart = millis();
  while (millis() - timeStart < timeoutMs) {
    gsmWrite(GSM_NETWORK_REG);
    const char* p = strstr(gsm_rx_buffer, "+CREG:");
    if (p != NULL) {
      int n = 0, stat = 0;
      if (sscanf(p, "+CREG: %d,%d", &n, &stat) == 2 && (stat == 1 || stat == 5)) {
        sysLogger(INFO, "GSM registered");
        return true;
      }
    }
    delay(1000);
  }
  sysLogger(ERR, "GSM reg timeout");
  return false;
}

// If the last response carried a +CMS/+CME ERROR code, surface it so the
// real failure reason is visible instead of a bare "error".
void gsmLogModemError() {
  const char* p = strstr(gsm_rx_buffer, "+CMS ERROR:");
  if (p == NULL) p = strstr(gsm_rx_buffer, "+CME ERROR:");
  if (p == NULL) return;
  char buf[48];
  snprintf(buf, sizeof(buf), "%.40s", p);
  char* nl = strpbrk(buf, "\r\n");
  if (nl != NULL) *nl = '\0';
  sysLogger(ERR, buf);
}

void gsmSendSMS(const char* number, const char* message) {
  sysLogger(INFO, "SMS: preparing");

  // SMS needs the RF stack up and the modem registered on a network.
  gsmEnableRadio();  // CFUN=1 (undo flight mode if it was set)
  if (!gsmWaitForNetwork(GSM_REG_TIMEOUT)) {
    sysLogger(ERR, "SMS: no network");
    return;
  }

  if (!gsmWriteAndValidateResponse(GSM_TEXT_MODE, "OK")) {
    sysLogger(ERR, "SMS: txt mode fail");
    gsmLogModemError();
    return;
  }

  char cmdBuf[40];
  snprintf(cmdBuf, sizeof(cmdBuf), "AT+CMGS=\"%s\"", number);
  if (!gsmWriteAndValidateResponse(cmdBuf, ">")) {
    sysLogger(ERR, "SMS: no '>' prompt");
    gsmLogModemError();
    return;
  }

  // Message body terminated by Ctrl+Z (0x1A). 160 chars max for a standard
  // single-segment SMS, + the terminator + '\0'.
  char msgBuf[162];
  snprintf(msgBuf, sizeof(msgBuf), "%s\x1A", message);

  if (gsmWrite(msgBuf) <= 0) {
    sysLogger(ERR, "SMS: send timeout");
    return;
  }

  if (strstr(gsm_rx_buffer, "+CMGS:") != NULL) {
    sysLogger(INFO, "SMS: sent OK");
    return;
  }

  sysLogger(ERR, "SMS: send error");
  gsmLogModemError();
}
