#include "nrf_node.h"

// SPIClass vspi = SPIClass(VSPI);
RF24 radio_01 = RF24(NRF_01_CE, NRF_01_CSN);
RF24 radio_02 = RF24(NRF_02_CE, NRF_02_CSN);
RF24 radio_03 = RF24(NRF_03_CE, NRF_03_CSN);

bool nrfMode = NRF_RX_TX_MODE;

// --- coordinated carrier state ------------------------------------------
// Width of each radio's contiguous sub-band. The three bands tile the
// [NRF_SWEEP_LOW, NRF_SWEEP_HIGH] range so that, at any instant, three
// carriers are live and together one full sweep step covers 3 channels.
#define NRF_BAND_WIDTH ((NRF_SWEEP_HIGH - NRF_SWEEP_LOW + 1) / 3)
#define NRF_BAND1_BASE (NRF_SWEEP_LOW + 0 * NRF_BAND_WIDTH)
#define NRF_BAND2_BASE (NRF_SWEEP_LOW + 1 * NRF_BAND_WIDTH)
#define NRF_BAND3_BASE (NRF_SWEEP_LOW + 2 * NRF_BAND_WIDTH)

static NrfCarrierMode nrfCarrierMode = NRF_MODE_IDLE;
static bool nrfReady = false;
static uint8_t nrfPower = RF24_PA_MAX;  // cached PA level (set in init)
static uint8_t nrfSweepOffset = 0;

bool initNRFNodes(uint8_t power) {
  sysLogger(INFO, "NRF init started");
  const uint8_t csnPins[] = { NRF_01_CSN, NRF_02_CSN, NRF_03_CSN };
  const uint8_t cePins[] = { NRF_01_CE, NRF_02_CE, NRF_03_CE };

  for (uint8_t i = 0; i < 3; i++) {
    pinMode(csnPins[i], OUTPUT);
    digitalWrite(csnPins[i], HIGH);  // HIGH = SPI deselected
    pinMode(cePins[i], OUTPUT);
    digitalWrite(cePins[i], LOW);  // LOW = RF standby
  }

  SPI.begin(NRF_SCK, NRF_MISO, NRF_MOSI);

  if (!radio_01.begin(&SPI)) {
    sysLogger(ERR, "NRF 01 Failed!");
    return 0;
  }
  sysLogger(INFO, "NRF 01 started");

  if (!radio_02.begin(&SPI)) {
    sysLogger(ERR, "NRF 02 Failed!");
    return 0;
  }
  sysLogger(INFO, "NRF 02 started");

  if (!radio_03.begin(&SPI)) {
    sysLogger(ERR, "NRF 03 Failed!");
    return 0;
  }
  sysLogger(INFO, "NRF 03 started");

  nrfPower = power;
  radio_01.setPALevel(power);
  radio_02.setPALevel(power);
  radio_03.setPALevel(power);

  // Default, keep the radios initialized, but disable TX and RX
  radio_01.ce(LOW);
  radio_03.ce(LOW);
  nrfReady = true;
  nrfCarrierMode = NRF_MODE_IDLE;
  sysLogger(INFO, "NRF Radio_02 Active");
  sysLogger(INFO, "NRF init completed");
  return 1;
}

bool initNRFNodes(uint8_t power, uint8_t payloadSize) {
  if (!initNRFNodes(power)) {
    return 0;
  }
  radio_02.setPayloadSize(payloadSize);
  sysLogger(INFO, "NRF payload size set");
  return 1;
}

void setNRFNetwork(const uint8_t* address) {
// TX Mode only with address
  radio_02.stopListening(address);
}

void setNRFNetwork(uint8_t pipe, const uint8_t* address) {
  radio_02.openReadingPipe(pipe, address);  // RX Mode on pipe and address
  radio_02.startListening();
}

// Transmit data to any supported nrf node
bool broadcastNRFData(const void* dataBuffer, uint8_t length) {
  bool isOk = radio_02.write(dataBuffer, length);
  // radio_02.printPrettyDetails();
  sysLogger(INFO, "NRF broadcast done");
  return isOk;
}

// ========================================================================
// Coordinated multi-module 2.4 GHz carrier
// ------------------------------------------------------------------------
// This is the learning core: how several cheap nRF24 modules are used
// *together*. A single radio in constant-carrier mode occupies exactly one
// 1 MHz channel. By running all three radios at once and tiling the band
// into three sub-bands, three channels are covered at every instant and a
// single hop step advances all three in parallel -- so the whole sweep
// cycles ~3x faster and the "dead time" any given channel spends uncovered
// is a third of what one radio alone could manage.
//
// NOTE: a const-carrier is unmodulated RF energy. Emitting it over the air
// disrupts shared 2.4 GHz spectrum (Wi-Fi/BLE/Zigbee) and is unlawful to
// operate against anything you do not own. Keep transmissions on a bench,
// into a dummy load / shielded setup, or at minimum only against your own
// test devices.
// ========================================================================

static inline rf24_pa_dbm_e nrfPaLevel() {
  return static_cast<rf24_pa_dbm_e>(nrfPower);
}

void nrfStartSweep() {
  if (!nrfReady) {
    sysLogger(ERR, "NRF not ready");
    return;
  }
  // startConstCarrier() never powers the chip up, and a previous STOP left it
  // powered down -- so re-power before starting or only the first run emits.
  radio_01.powerUp();
  radio_02.powerUp();
  radio_03.powerUp();
  radio_01.startConstCarrier(nrfPaLevel(), NRF_BAND1_BASE);
  radio_02.startConstCarrier(nrfPaLevel(), NRF_BAND2_BASE);
  radio_03.startConstCarrier(nrfPaLevel(), NRF_BAND3_BASE);
  nrfSweepOffset = 0;
  nrfCarrierMode = NRF_MODE_SWEEP;
  sysLogger(WARN, "NRF 3x sweep ON");
}

void nrfSweepStep() {
  if (nrfCarrierMode != NRF_MODE_SWEEP) return;

  uint8_t c1 = NRF_BAND1_BASE + nrfSweepOffset;
  uint8_t c2 = NRF_BAND2_BASE + nrfSweepOffset;
  uint8_t c3 = NRF_BAND3_BASE + nrfSweepOffset;

#if NRF_SWEEP_RESTART
  // Fully restart the carrier on each hop. stopConstCarrier() powers the chip
  // down and startConstCarrier() does NOT power it back up, so powerUp() here
  // is mandatory or every hop after the first emits nothing.
  radio_01.stopConstCarrier();
  radio_01.powerUp();
  radio_01.startConstCarrier(nrfPaLevel(), c1);
  radio_02.stopConstCarrier();
  radio_02.powerUp();
  radio_02.startConstCarrier(nrfPaLevel(), c2);
  radio_03.stopConstCarrier();
  radio_03.powerUp();
  radio_03.startConstCarrier(nrfPaLevel(), c3);
#else
  // Continuous carrier: just move RF_CH, carrier stays powered the whole time.
  radio_01.setChannel(c1);
  radio_02.setChannel(c2);
  radio_03.setChannel(c3);
#endif
  // Dwell so the PLL settles (~130us) and the channel actually radiates
  // before the next hop. Without this the carrier never produces clean output.
  delay(NRF_SWEEP_DWELL_MS);

  nrfSweepOffset++;
  if (nrfSweepOffset >= NRF_BAND_WIDTH) nrfSweepOffset = 0;
}

void nrfStartBleAdv() {
  if (!nrfReady) {
    sysLogger(ERR, "NRF not ready");
    return;
  }
  // Park one radio on each BLE advertising channel (37/38/39). Static, no
  // hopping -- shows the simplest "one module per channel" coordination.
  // Re-power first: a previous STOP powered the chips down (see nrfStartSweep).
  radio_01.powerUp();
  radio_02.powerUp();
  radio_03.powerUp();
  radio_01.startConstCarrier(nrfPaLevel(), NRF_BLE_ADV37_CH);
  radio_02.startConstCarrier(nrfPaLevel(), NRF_BLE_ADV38_CH);
  radio_03.startConstCarrier(nrfPaLevel(), NRF_BLE_ADV39_CH);
  nrfCarrierMode = NRF_MODE_BLE_ADV;
  sysLogger(WARN, "NRF BLE adv ON");
}

void nrfStartCarrier(uint8_t ch) {
  if (!nrfReady) {
    sysLogger(ERR, "NRF not ready");
    return;
  }
  if (ch > NRF_SWEEP_HIGH) ch = NRF_SWEEP_HIGH;
  // Single-module reference carrier on radio_02 only.
  radio_01.ce(LOW);
  radio_03.ce(LOW);
  radio_02.powerUp();  // re-power: a previous STOP powered it down
  radio_02.startConstCarrier(nrfPaLevel(), ch);
  nrfCarrierMode = NRF_MODE_CARRIER;
  sysLogger(WARN, "NRF carrier ON");
}

void nrfStopCarrier() {
  if (!nrfReady) return;
  radio_01.stopConstCarrier();
  radio_02.stopConstCarrier();
  radio_03.stopConstCarrier();
  radio_01.ce(LOW);
  radio_03.ce(LOW);
  nrfCarrierMode = NRF_MODE_IDLE;
  nrfSweepOffset = 0;
  sysLogger(INFO, "NRF carriers OFF");
}

bool nrfCarrierActive() {
  // TX carrier modes only -- the passive scan (RX) is reported separately so
  // the main loop can keep servicing UART/Wi-Fi while scanning.
  return nrfCarrierMode == NRF_MODE_SWEEP
      || nrfCarrierMode == NRF_MODE_BLE_ADV
      || nrfCarrierMode == NRF_MODE_CARRIER;
}

// ========================================================================
// Passive 2.4 GHz spectrum scan (RX only, radiates nothing)
// ------------------------------------------------------------------------
// Each radio is tuned to a channel, put into RX for a short dwell, then the
// Received Power Detector (RPD) flag is read: it latches when the band held
// a signal stronger than ~ -64 dBm. Accumulating that flag per channel over
// many sweeps builds an energy histogram of the whole 2.4 GHz band -- the
// classic "poor man's scanner", here split across all 3 radios so one tick
// samples three channels at once and a full frame lands ~3x faster.
// ========================================================================

static uint8_t scanCounts[NRF_SCAN_SPAN];  // RPD hits per channel this frame
static uint8_t scanOffset = 0;             // 0..NRF_SCAN_BAND-1 within sub-band
static uint8_t scanSweeps = 0;             // completed sweeps in this frame

void nrfScanStart() {
  if (!nrfReady) {
    sysLogger(ERR, "NRF not ready");
    return;
  }
  // A TX carrier and the RX scan share the radios -- never both at once.
  if (nrfCarrierActive()) nrfStopCarrier();

  // RX config: no auto-ack/CRC handshakes, we only want raw band energy.
  RF24* r[3] = { &radio_01, &radio_02, &radio_03 };
  for (uint8_t i = 0; i < 3; i++) {
    r[i]->powerUp();
    r[i]->setAutoAck(false);
    r[i]->setDataRate(RF24_1MBPS);
    r[i]->startListening();
    r[i]->stopListening();
  }
  memset(scanCounts, 0, sizeof(scanCounts));
  scanOffset = 0;
  scanSweeps = 0;
  nrfCarrierMode = NRF_MODE_SCAN;
  sysLogger(WARN, "NRF scan ON");
}

void nrfScanStep() {
  if (nrfCarrierMode != NRF_MODE_SCAN) return;

  // One offset = one channel in each of the three sub-bands, sampled together.
  uint8_t ch[3] = {
    (uint8_t)(NRF_SCAN_LOW + 0 * NRF_SCAN_BAND + scanOffset),
    (uint8_t)(NRF_SCAN_LOW + 1 * NRF_SCAN_BAND + scanOffset),
    (uint8_t)(NRF_SCAN_LOW + 2 * NRF_SCAN_BAND + scanOffset),
  };
  RF24* r[3] = { &radio_01, &radio_02, &radio_03 };
  for (uint8_t i = 0; i < 3; i++) {
    r[i]->setChannel(ch[i]);
    r[i]->startListening();
  }
  delayMicroseconds(NRF_SCAN_DWELL_US);
  for (uint8_t i = 0; i < 3; i++) {
    r[i]->stopListening();
    if (ch[i] <= NRF_SCAN_HIGH && r[i]->testRPD()) scanCounts[ch[i]]++;
  }

  if (++scanOffset < NRF_SCAN_BAND) return;
  scanOffset = 0;

  if (++scanSweeps < NRF_SCAN_FRAME) return;
  // Frame complete: render to TFT, stream one histogram line, start fresh.
  sysSpectrumRender(scanCounts, NRF_SCAN_LOW, NRF_SCAN_HIGH, NRF_SCAN_FRAME);
  Serial.print("spec ");
  for (uint16_t c = NRF_SCAN_LOW; c <= NRF_SCAN_HIGH; c++) {
    uint8_t v = scanCounts[c];
    Serial.print((char)(v > 15 ? 'F' : (v < 10 ? '0' + v : 'A' + v - 10)));
  }
  Serial.println();
  memset(scanCounts, 0, sizeof(scanCounts));
  scanSweeps = 0;
}

void nrfScanStop() {
  if (nrfCarrierMode != NRF_MODE_SCAN) return;
  RF24* r[3] = { &radio_01, &radio_02, &radio_03 };
  for (uint8_t i = 0; i < 3; i++) {
    r[i]->stopListening();
    r[i]->setAutoAck(true);  // restore the TX/broadcast default
  }
  radio_01.ce(LOW);
  radio_03.ce(LOW);  // back to init's "radio_02 active" standby layout
  nrfCarrierMode = NRF_MODE_IDLE;
  sysLogReset();     // hand the bottom panel back to the logger
  sysLogger(INFO, "NRF scan OFF");
}

bool nrfScanActive() {
  return nrfCarrierMode == NRF_MODE_SCAN;
}

NrfCarrierMode nrfGetMode() {
  return nrfCarrierMode;
}
