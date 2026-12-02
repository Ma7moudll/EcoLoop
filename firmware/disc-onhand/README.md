# disc-onhand — SCWT rotary disc firmware on Mahmoud's on-hand parts

ESP32 firmware for the SCWT rotary **disc** station, built on the parts
already owned from the carriage project (ESP32 DevKit 38-pin, NEMA 17 +
A4988 direct drive, limit-switch HOME, VL53L0X, KY-032 ×4, HC-SR04 ×4,
HX711 load cells under the stationary bins, MG996R servos instead of
solenoids, 12 V power).

Same choreography, pose table, MQTT contract and docs/07 fault codes as
`firmware/disc-v1/` — which remains the design-faithful build
(NEMA 23 + TB6600 + planetary + encoder + solenoids, 24 V) and is not
changed by this variant.

**Read `docs/rotary-onhand.md` before building**: it has the full
part-by-part mapping, the torque arithmetic behind the reduced motion
profile (direct-drive NEMA 17 is this build's #1 mechanical risk), the
pin map with its strapping-pin wiring rules, and the calibration list
(including the CAL serial mode for the load cells).

Build: `pio run -d firmware/disc-onhand` · Pose/profile check:
`python3 firmware/disc-onhand/host_check.py`
