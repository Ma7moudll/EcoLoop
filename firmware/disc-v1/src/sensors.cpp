#include "sensors.h"

#include <Wire.h>

#include "config.h"

// AS5600 registers
static const uint8_t AS5600_REG_RAW_ANGLE_H = 0x0C;
static const uint8_t AS5600_REG_STATUS = 0x0B;
// INA219 registers
static const uint8_t INA219_REG_CONFIG = 0x00;
static const uint8_t INA219_REG_CURRENT = 0x04;
static const uint8_t INA219_REG_CALIB = 0x05;

void Sensors::begin() {
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(400000);  // docs/01: encoder I2C 400 kHz

  for (uint8_t k = 0; k < 4; ++k) {
    pinMode(PIN_US_TRIG[k], OUTPUT);
    digitalWrite(PIN_US_TRIG[k], LOW);
    pinMode(PIN_US_ECHO[k], INPUT);
  }
  // Expanders: all switch bits are inputs -> write 1s once.
  pcfWrite(I2C_ADDR_PCF_SW, 0xFF);
  pcfWrite(I2C_ADDR_PCF_FLAP, pcfFlapOut_);

  // AS5600 presence: status register must read back with MD (magnet detected).
  uint8_t st = 0;
  encoderOk_ = i2cWriteRead(I2C_ADDR_AS5600, AS5600_REG_STATUS, &st, 1) &&
               (st & 0x20);
  if (!encoderOk_) {
    // Fall back to "readable at all" — magnet strength bits vary at build.
    encoderOk_ = i2cWriteRead(I2C_ADDR_AS5600, AS5600_REG_RAW_ANGLE_H, &st, 1);
  }

  // INA219: program calibration for INA219_MAX_A over INA219_SHUNT_OHMS.
  // Cal = 0.04096 / (CurrentLSB * Rshunt); CurrentLSB = MaxA / 32768.
  float currentLsb = INA219_MAX_A / 32768.0f;
  uint16_t cal = static_cast<uint16_t>(0.04096f / (currentLsb * INA219_SHUNT_OHMS));
  uint8_t buf[2] = {static_cast<uint8_t>(cal >> 8), static_cast<uint8_t>(cal & 0xFF)};
  Wire.beginTransmission(I2C_ADDR_INA219);
  Wire.write(INA219_REG_CALIB);
  Wire.write(buf, 2);
  currentOk_ = (Wire.endTransmission() == 0);
  // Config: 32V bus range, PGA /8 (320 mV shunt), 12-bit, continuous shunt+bus.
  const uint16_t cfg = 0x3C1F;  // BRNG=1, PG=11, BADC/SADC 12-bit, continuous
  Wire.beginTransmission(I2C_ADDR_INA219);
  Wire.write(INA219_REG_CONFIG);
  Wire.write(static_cast<uint8_t>(cfg >> 8));
  Wire.write(static_cast<uint8_t>(cfg & 0xFF));
  currentOk_ = currentOk_ && (Wire.endTransmission() == 0);
}

bool Sensors::i2cWriteRead(uint8_t addr, uint8_t reg, uint8_t* buf, size_t n) {
  Wire.beginTransmission(addr);
  Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return false;
  size_t got = Wire.requestFrom(static_cast<int>(addr), static_cast<int>(n));
  if (got != n) return false;
  for (size_t i = 0; i < n; ++i) buf[i] = Wire.read();
  return true;
}

bool Sensors::readMotorDeg(float& degOut) {
  uint8_t buf[2];
  if (!i2cWriteRead(I2C_ADDR_AS5600, AS5600_REG_RAW_ANGLE_H, buf, 2))
    return false;
  uint16_t raw = (static_cast<uint16_t>(buf[0] & 0x0F) << 8) | buf[1];
  degOut = raw * (360.0f / 4096.0f);
  return true;
}

float Sensors::motorDeltaToDiscDeg(float fromMotorDeg, float toMotorDeg,
                                   float gearRatio) {
  float d = toMotorDeg - fromMotorDeg;
  while (d > 180.0f) d -= 360.0f;
  while (d < -180.0f) d += 360.0f;
  return d / gearRatio;
}

bool Sensors::readCurrentA(float& ampsOut) {
  uint8_t buf[2];
  if (!i2cWriteRead(I2C_ADDR_INA219, INA219_REG_CURRENT, buf, 2)) return false;
  int16_t raw = static_cast<int16_t>((buf[0] << 8) | buf[1]);
  float currentLsb = INA219_MAX_A / 32768.0f;
  ampsOut = fabsf(raw * currentLsb);
  return true;
}

bool Sensors::pcfRead(uint8_t addr, uint8_t& value) {
  if (Wire.requestFrom(static_cast<int>(addr), 1) != 1) return false;
  value = Wire.read();
  return true;
}

bool Sensors::pcfWrite(uint8_t addr, uint8_t value) {
  Wire.beginTransmission(addr);
  Wire.write(value);
  return Wire.endTransmission() == 0;
}

bool Sensors::pcfBit(uint8_t addr, uint8_t bit) {
  uint8_t v = 0xFF;
  if (!pcfRead(addr, v)) return false;  // unreadable -> deasserted (safe side for motion gating is handled by callers' fault paths)
  return (v >> bit) & 1;
}

// Switch semantics (config.h PCF map): asserted signals are active LOW.
bool Sensors::hallHomeActive() { return !pcfBit(I2C_ADDR_PCF_SW, PCF_BIT_HALL_HOME); }
bool Sensors::hatchClosed()    { return !pcfBit(I2C_ADDR_PCF_SW, PCF_BIT_HATCH_SW); }
bool Sensors::doorClosed()     { return !pcfBit(I2C_ADDR_PCF_SW, PCF_BIT_DOOR_SW); }
bool Sensors::estopPressed()   { return !pcfBit(I2C_ADDR_PCF_SW, PCF_BIT_ESTOP); }
bool Sensors::irIntakeBlocked(){ return !pcfBit(I2C_ADDR_PCF_SW, PCF_BIT_IR_INTAKE); }
bool Sensors::irThroatBlocked(){ return !pcfBit(I2C_ADDR_PCF_SW, PCF_BIT_IR_THROAT); }
bool Sensors::flapReturned(uint8_t k) {
  return !pcfBit(I2C_ADDR_PCF_FLAP, PCF_BIT_FLAP_RET0 + (k & 3));
}

void Sensors::setLed(bool r, bool g, bool b) {
  // PCF outputs sink current: 0 = on. Bits 0..3 stay 1 (flap inputs).
  pcfFlapOut_ = 0xFF;
  if (r) pcfFlapOut_ &= ~(1 << PCF_BIT_LED_R);
  if (g) pcfFlapOut_ &= ~(1 << PCF_BIT_LED_G);
  if (b) pcfFlapOut_ &= ~(1 << PCF_BIT_LED_B);
  pcfWrite(I2C_ADDR_PCF_FLAP, pcfFlapOut_);
}

float Sensors::readBinDistanceMm(uint8_t k) {
  k &= 3;
  digitalWrite(PIN_US_TRIG[k], LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_US_TRIG[k], HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_US_TRIG[k], LOW);
  unsigned long us = pulseIn(PIN_US_ECHO[k], HIGH, US_ECHO_TIMEOUT_US);
  if (us == 0) return -1.0f;
  return us * 0.343f / 2.0f;  // speed of sound, round trip
}

float Sensors::readFillPct(uint8_t k) {
  float mm = readBinDistanceMm(k);
  if (mm < 0) return -1.0f;
  float frac = 1.0f - (mm / BIN_DEPTH_MM);
  if (frac < 0) frac = 0;
  if (frac > 1) frac = 1;
  return frac * 100.0f;
}
