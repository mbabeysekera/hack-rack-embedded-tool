#ifndef NRF_NODE_h_
#define NRF_NODE_h_

#include <Arduino.h>
#include <SPI.h>
#include "RF24.h"
#include "sys_init.h"

#define NRF_01_CSN 33
#define NRF_02_CSN 32
#define NRF_03_CSN 5

#define NRF_03_CE 27
#define NRF_02_CE 26
#define NRF_01_CE 25

#define NRF_SCK 18
#define NRF_MISO 19
#define NRF_MOSI 23

#define NRF_RX_TX_MODE false  // NRF works as a transreceiver
#define NRF_SP_MODE true  // NRF works as a continuous carier transmitter (no modulation)

// --- 2.4 GHz channel map (nRF channel = freqMHz - 2400) -----------------
// Usable 2.4 GHz ISM band for the nRF24 spans channels 0..83 (2400..2483 MHz).
// BLE occupies 2402..2480 MHz => nRF channels 2..80.
#define NRF_SWEEP_LOW   0    // lowest channel of the coordinated sweep
#define NRF_SWEEP_HIGH  80   // highest channel of the coordinated sweep

// BLE advertising channels expressed as nRF channel numbers:
//   adv 37 = 2402 MHz -> ch 2 ,  adv 38 = 2426 MHz -> ch 26 ,  adv 39 = 2480 MHz -> ch 80
#define NRF_BLE_ADV37_CH 2
#define NRF_BLE_ADV38_CH 26
#define NRF_BLE_ADV39_CH 80

// Sweep retune strategy.
//   0 = continuous carrier, retune via setChannel() with a per-hop dwell
//       (default). The carrier is started ONCE and stays powered; each hop
//       just rewrites RF_CH and dwells so the PLL settles (~130us) and the
//       channel actually radiates. No power-down between hops.
//   1 = stop+restart const-carrier on every hop. Correct but slow: RF24's
//       stopConstCarrier() powers the chip down and startConstCarrier() never
//       powers it back up, so this path must powerUp() itself (done below),
//       and the ~5ms power-up delay makes the sweep too slow to be useful.
#ifndef NRF_SWEEP_RESTART
#define NRF_SWEEP_RESTART 0
#endif

// Dwell per hop (ms): how long each channel radiates before the next hop.
// Must exceed the PLL settle time (~130us); a couple of ms gives a clean
// carrier and a fast enough revisit across the band.
#ifndef NRF_SWEEP_DWELL_MS
#define NRF_SWEEP_DWELL_MS 3
#endif

// --- passive spectrum scan (RX, no transmission) ------------------------
// Scan the whole nRF24L01+ channel range 0..125 (2400..2525 MHz). This
// covers every Wi-Fi channel (1..13 => nRF 12..72) and all of BLE.
#define NRF_SCAN_LOW   0
#define NRF_SCAN_HIGH  125
#define NRF_SCAN_SPAN  (NRF_SCAN_HIGH - NRF_SCAN_LOW + 1)  // 126 channels
#define NRF_SCAN_BAND  (NRF_SCAN_SPAN / 3)                 // per-radio sub-band

// How long each channel is listened to before reading the RPD flag. Must
// exceed the PLL settle (~130us) so the detector has a valid reading.
#ifndef NRF_SCAN_DWELL_US
#define NRF_SCAN_DWELL_US 140
#endif

// Sweeps accumulated before a frame is drawn/printed; also the bar full-scale.
// Lower = snappier live graph (fewer samples per channel), higher = smoother.
#ifndef NRF_SCAN_FRAME
#define NRF_SCAN_FRAME 16
#endif

typedef enum {
  NRF_MODE_IDLE    = 0,  // radios initialised, not transmitting a carrier
  NRF_MODE_SWEEP   = 1,  // all 3 radios sweeping contiguous sub-bands
  NRF_MODE_BLE_ADV = 2,  // 3 radios parked on BLE adv channels 37/38/39
  NRF_MODE_CARRIER = 3,  // single radio (radio_02) static carrier
  NRF_MODE_SCAN    = 4,  // 3 radios passively scanning the band (RX only)
} NrfCarrierMode;

extern RF24 radio_01;
extern RF24 radio_02;
extern RF24 radio_03;

bool initNRFNodes(uint8_t power);
bool initNRFNodes(uint8_t power, uint8_t payloadSize);
void setNRFNetwork(const uint8_t* address);
void setNRFNetwork(uint8_t pipe, const uint8_t* address);
bool broadcastNRFData(const void* dataBuffer, uint8_t length);

// --- coordinated multi-module carrier functions -------------------------
void nrfStartSweep();              // 3 radios, contiguous sub-bands, hopping
void nrfStartBleAdv();             // 3 radios parked on BLE adv 37/38/39
void nrfStartCarrier(uint8_t ch);  // single radio_02 static carrier on ch
void nrfSweepStep();               // advance one hop (no-op unless sweeping)
void nrfStopCarrier();             // stop all carriers, return radios to standby
bool nrfCarrierActive();           // true while any TX carrier mode is running

// --- passive spectrum scan ----------------------------------------------
void nrfScanStart();               // 3 radios, RX-only energy scan of the band
void nrfScanStep();                // sample one offset (no-op unless scanning)
void nrfScanStop();                // stop scan, restore TX radio state
bool nrfScanActive();              // true while the passive scan is running

NrfCarrierMode nrfGetMode();

#endif
