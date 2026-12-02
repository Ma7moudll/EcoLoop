// =============================================================================
// Sensors (disc-onhand) — VL53L0X intake presence, HC-SR04 fill levels,
// KY-032 drop confirmation, direct-GPIO switches (HOME index / door /
// e-stop), and 4x HX711 load cells under the stationary bins.
//
// Differences from disc-v1's Sensors, all forced by the on-hand parts
// (docs/rotary-onhand.md):
//   - NO AS5600 encoder and NO INA219: position authority is step
//     tracking + the limit-switch HOME index; jam detection is the
//     controller's step-time watchdog + index cross-checks.
//   - NO PCF8574: every switch is a direct GPIO (see config.h pin map
//     for the strapping-pin wiring rules).
//   - HC-SR04s share ONE trigger line; echoes are captured by interrupts
//     (the sensors point into separate enclosed bins, so a simultaneous
//     ping is not a crosstalk problem in practice).
//   - HX711s share ONE SCK line: all four modules are clocked in
//     lockstep at gain 128; each read clocks every module and samples
//     only the addressed module's DT. Calibration (factor + tare offset
//     per bin) persists in NVS (Preferences) and is set via the CAL
//     serial mode in main.cpp.
// =============================================================================
#pragma once
#include <Arduino.h>
#include <HX711.h>
#include <VL53L0X.h>

class Sensors {
 public:
  void begin();

  // --- VL53L0X intake presence ---------------------------------------------
  bool tofOk() const { return tofOk_; }
  // Single-shot range in mm; false on timeout / I2C failure.
  bool readDistanceMm(uint16_t& mmOut);
  // Item present in the intake funnel (distance < VL53_PRESENT_MM).
  bool itemPresent();

  // --- Direct-GPIO switches (semantics per config.h) ------------------------
  bool homeIndexActive();  // hub flag over the limit switch (theta = 90)
  bool doorClosed();
  bool estopPressed();

  // --- KY-032 drop confirmation ----------------------------------------------
  bool dropDetected(uint8_t k);  // item seen at bin k's throat

  // --- HC-SR04 fill ------------------------------------------------------------
  // Fire the shared trigger and wait out the echo window; call before
  // readFillPct(). Disc is stationary at every call site.
  void pingFillSensors();
  // Fill percent 0..100 from BIN_DEPTH_MM; -1 if no echo was captured.
  float readFillPct(uint8_t k);

  // --- HX711 load cells (one per stationary bin) --------------------------------
  bool scaleReady(uint8_t k);
  // Tare bin k (blocking, ~1 s at the HX711's 10 SPS default). Persists
  // the offset to NVS. Returns false if the module never became ready.
  bool tareBin(uint8_t k);
  // Median-of-3 weight in grams; false if the module is not ready.
  bool binWeightG(uint8_t k, float& gramsOut);
  float calFactor(uint8_t k) const { return calFactor_[k & 3]; }
  long tareOffset(uint8_t k) const { return tareOffset_[k & 3]; }
  // Set + persist a calibration factor (CAL mode: factor = raw delta /
  // known grams). Also used to store a freshly measured tare offset.
  void setCalFactor(uint8_t k, float factor);
  void setTareOffset(uint8_t k, long offset);

 private:
  void loadCalFromNvs();
  void saveCalToNvs();

  VL53L0X tof_;
  bool tofOk_ = false;
  HX711 scale_[4];
  float calFactor_[4];
  long tareOffset_[4];
};

