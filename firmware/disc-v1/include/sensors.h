// =============================================================================
// Sensors — AS5600 encoder, INA219 current sense, PCF8574 switch expanders,
// JSN-SR04T fill levels. Minimal hand-rolled I2C drivers (register reads
// only) so the firmware has no extra library dependencies to audit.
//
// IMPORTANT (design note, also in docs/disc-v1.md): the AS5600 sits on the
// MOTOR shaft (docs/03) behind a 1:5 gearbox, so one disc revolution is
// FIVE encoder revolutions — the encoder alone cannot give an absolute
// disc angle. Absolute disc position = Hall HOME + step tracking (the
// DiscController). The encoder is used as a relative verifier: sanity
// deltas (docs/06 §6) and post-move agreement modulo one motor revolution.
// =============================================================================
#pragma once
#include <Arduino.h>

class Sensors {
 public:
  void begin();

  // --- AS5600 -------------------------------------------------------------
  bool encoderOk() const { return encoderOk_; }
  // Raw motor-shaft angle, degrees [0,360). Returns false on I2C failure.
  bool readMotorDeg(float& degOut);
  // Disc-frame delta implied by two motor-angle reads (shortest path on the
  // motor shaft, divided by the gear ratio).
  static float motorDeltaToDiscDeg(float fromMotorDeg, float toMotorDeg,
                                   float gearRatio);

  // --- INA219 ---------------------------------------------------------------
  bool currentOk() const { return currentOk_; }
  // Motor rail current in amps. Returns false on I2C failure.
  bool readCurrentA(float& ampsOut);

  // --- PCF8574 switch inputs (true = asserted/closed as documented) --------
  bool hallHomeActive();     // magnet over the Hall switch (theta = 90 index)
  bool hatchClosed();
  bool doorClosed();
  bool estopPressed();
  bool irIntakeBlocked();    // beam broken = item in the plenum throat
  bool irThroatBlocked();    // beam broken = item passing into the bin
  bool flapReturned(uint8_t k);  // flap k microswitch: flap closed/returned

  // --- Status LED (via PCF #2, active-low sink) ------------------------------
  void setLed(bool r, bool g, bool b);

  // --- JSN-SR04T fill ---------------------------------------------------------
  // Distance from bin lid sensor to waste surface, mm; -1 on no echo.
  float readBinDistanceMm(uint8_t k);
  // Fill percent 0..100 from BIN_DEPTH_MM; -1 on sensor failure.
  float readFillPct(uint8_t k);

 private:
  bool i2cWriteRead(uint8_t addr, uint8_t reg, uint8_t* buf, size_t n);
  bool pcfRead(uint8_t addr, uint8_t& value);
  bool pcfWrite(uint8_t addr, uint8_t value);
  bool pcfBit(uint8_t addr, uint8_t bit);  // raw bit level (true = HIGH)

  bool encoderOk_ = false;
  bool currentOk_ = false;
  uint8_t pcfFlapOut_ = 0xFF;  // shadow of PCF #2 outputs (LED bits)
};
