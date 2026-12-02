#include "sensors.h"

#include <Preferences.h>
#include <Wire.h>

#include "config.h"

// ------------------------------------------------------------ HC-SR04 -----
// Shared trigger, interrupt-captured echoes. One slot per bin.
static volatile uint32_t g_echoRiseUs[4] = {0, 0, 0, 0};
static volatile uint32_t g_echoWidthUs[4] = {0, 0, 0, 0};
static volatile uint32_t g_echoStampMs[4] = {0, 0, 0, 0};

static void IRAM_ATTR echoIsr(void* arg) {
  int k = static_cast<int>(reinterpret_cast<intptr_t>(arg));
  uint32_t now = micros();
  if (digitalRead(PIN_US_ECHO[k]) == HIGH) {
    g_echoRiseUs[k] = now;
  } else if (g_echoRiseUs[k] != 0) {
    g_echoWidthUs[k] = now - g_echoRiseUs[k];
    g_echoStampMs[k] = millis();
    g_echoRiseUs[k] = 0;
  }
}

// ------------------------------------------------------------- lifecycle ----
void Sensors::begin() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(400000);

  // VL53L0X (Pololu driver): single-shot ranging, polled by the FSM.
  tof_.setTimeout(VL53_TIMEOUT_MS);
  tofOk_ = tof_.init();
  if (tofOk_) tof_.setMeasurementTimingBudget(33000);  // ~33 ms per shot

  // Switches (polarities and boot-level rules: config.h pin map).
  pinMode(PIN_HOME_SW, INPUT_PULLUP);
  pinMode(PIN_DOOR_SW, INPUT_PULLUP);
  pinMode(PIN_ESTOP, INPUT_PULLUP);

  // KY-032 drop confirmation.
  for (uint8_t k = 0; k < 4; ++k) pinMode(PIN_KY032[k], INPUT);

  // HC-SR04: one shared trigger out, four echo interrupts.
  pinMode(PIN_US_TRIG, OUTPUT);
  digitalWrite(PIN_US_TRIG, LOW);
  for (uint8_t k = 0; k < 4; ++k) {
    pinMode(PIN_US_ECHO[k], INPUT);
    attachInterruptArg(PIN_US_ECHO[k], echoIsr,
                       reinterpret_cast<void*>(static_cast<intptr_t>(k)),
                       CHANGE);
  }

  // HX711 x4 on the shared SCK line, gain 128 (bogde default). All four
  // modules are clocked together by any read; begin() each in turn.
  loadCalFromNvs();
  for (uint8_t k = 0; k < 4; ++k) {
    scale_[k].begin(PIN_HX711_DT[k], PIN_HX711_SCK);
    scale_[k].set_gain(128);
    scale_[k].set_scale(calFactor_[k]);
    scale_[k].set_offset(tareOffset_[k]);
  }
}

// -------------------------------------------------------------- VL53L0X ---
bool Sensors::readDistanceMm(uint16_t& mmOut) {
  if (!tofOk_) return false;
  mmOut = tof_.readRangeSingleMillimeters();
  return !tof_.timeoutOccurred();
}

bool Sensors::itemPresent() {
  uint16_t mm = 0;
  if (!readDistanceMm(mm)) return false;  // unreadable = treat as absent;
  return mm < VL53_PRESENT_MM;            // the FSM deadline raises NO_DEPOSIT
}

// -------------------------------------------------------------- switches ----
bool Sensors::homeIndexActive() { return digitalRead(PIN_HOME_SW) == LOW; }
bool Sensors::doorClosed() { return digitalRead(PIN_DOOR_SW) == LOW; }
bool Sensors::estopPressed() { return digitalRead(PIN_ESTOP) == LOW; }

// --------------------------------------------------------------- KY-032 -----
bool Sensors::dropDetected(uint8_t k) {
  int level = digitalRead(PIN_KY032[k & 3]);
  return KY_ACTIVE_LOW ? (level == LOW) : (level == HIGH);
}

// -------------------------------------------------------------- HC-SR04 -----
void Sensors::pingFillSensors() {
  for (uint8_t k = 0; k < 4; ++k) {
    g_echoWidthUs[k] = 0;
    g_echoStampMs[k] = 0;
  }
  digitalWrite(PIN_US_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_US_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_US_TRIG, LOW);
  delay(US_ECHO_WINDOW_MS);  // echoes for <= ~4 m land inside the window
}

float Sensors::readFillPct(uint8_t k) {
  k &= 3;
  uint32_t width = g_echoWidthUs[k];
  if (width == 0 || millis() - g_echoStampMs[k] > 5000) return -1.0f;
  float mm = width * 0.343f / 2.0f;  // speed of sound, round trip
  float frac = 1.0f - (mm / BIN_DEPTH_MM);
  if (frac < 0) frac = 0;
  if (frac > 1) frac = 1;
  return frac * 100.0f;
}

// --------------------------------------------------------------- HX711 ------
void Sensors::loadCalFromNvs() {
  Preferences prefs;
  prefs.begin("disc-oh", true);
  for (uint8_t k = 0; k < 4; ++k) {
    char key[12];
    snprintf(key, sizeof(key), "fac%u", k);
    calFactor_[k] = prefs.getFloat(key, HX711_DEFAULT_FACTOR);
    snprintf(key, sizeof(key), "off%u", k);
    tareOffset_[k] = prefs.getLong(key, 0);
  }
  prefs.end();
}

void Sensors::saveCalToNvs() {
  Preferences prefs;
  prefs.begin("disc-oh", false);
  for (uint8_t k = 0; k < 4; ++k) {
    char key[12];
    snprintf(key, sizeof(key), "fac%u", k);
    prefs.putFloat(key, calFactor_[k]);
    snprintf(key, sizeof(key), "off%u", k);
    prefs.putLong(key, tareOffset_[k]);
  }
  prefs.end();
}

void Sensors::setCalFactor(uint8_t k, float factor) {
  k &= 3;
  calFactor_[k] = factor;
  scale_[k].set_scale(factor);
  saveCalToNvs();
}

void Sensors::setTareOffset(uint8_t k, long offset) {
  k &= 3;
  tareOffset_[k] = offset;
  scale_[k].set_offset(offset);
  saveCalToNvs();
}

bool Sensors::scaleReady(uint8_t k) { return scale_[k & 3].is_ready(); }

bool Sensors::tareBin(uint8_t k) {
  k &= 3;
  if (!scale_[k].is_ready()) return false;
  scale_[k].tare(10);  // bogde tare(): sets offset from 10 samples
  tareOffset_[k] = scale_[k].get_offset();
  saveCalToNvs();
  return true;
}

bool Sensors::binWeightG(uint8_t k, float& gramsOut) {
  k &= 3;
  if (!scale_[k].is_ready()) return false;
  float v[3];
  for (int i = 0; i < 3; ++i) {
    if (!scale_[k].is_ready()) return false;
    v[i] = scale_[k].get_units(1);
  }
  // Median of 3 (sorting network).
  if (v[0] > v[1]) { float t = v[0]; v[0] = v[1]; v[1] = t; }
  if (v[1] > v[2]) { float t = v[1]; v[1] = v[2]; v[2] = t; }
  if (v[0] > v[1]) { float t = v[0]; v[0] = v[1]; v[1] = t; }
  gramsOut = v[1];
  return true;
}
