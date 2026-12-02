# SCWT disc-v1 firmware

ESP32 firmware for the SCWT rotary **disc** station (Ø640 disc, 4 sector
pockets, NEMA 23 + TB6600 + 1:5 planetary, AS5600 + Hall HOME).

No Raspberry Pi: the ESP32 talks WiFi/MQTT directly to the laptop stack
(broker + backend + ai-service), like `firmware/rotary-v2`.

Full documentation — wiring/pin map, MQTT contract, state machine,
calibration list, open build-time items: **[docs/disc-v1.md](../../docs/disc-v1.md)**.

Build: `pio run -d firmware/disc-v1`
Pose-table host check: `python3 firmware/disc-v1/host_check.py`
