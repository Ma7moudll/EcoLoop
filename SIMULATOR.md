# Disc-station process simulator

`scripts/simulate_disc_operation.py` simulates a complete SCWT **disc**
station deposit operation end-to-end — station MQTT cycle, laptop classify
bridge, backend validation — so the resulting **real** data (points,
history, impact) appears in the mobile app before any hardware exists.

It is a simulator of the physical world, not of the software: the session,
both classifications (bridge → ai-service, and the backend's own
station-camera capture), routing, validation and points all flow through
the real pipeline. The only simulated inputs are the ones a physical
station would measure — the item's weight (stated per material in the
script) and the bin fill levels.

## Run it (on the laptop running the dev stack)

```bash
# 1. Stack up
scripts/dev_up.sh

# 2. Classify bridge, serving a frame file the simulator swaps per deposit
BRIDGE_MQTT_PASSWORD="$MQTT_PASSWORD" \
BRIDGE_FRAME_SOURCE=file \
BRIDGE_IMAGE_PATH="$HOME/sim-images/current.png" \
.venv/bin/python station-bridge/bridge.py

# 3. Frames: one real image per material in ~/sim-images/
#    high_conf_plastic.png (ai-service fixture), metal.jpg, paper.jpg
#    (TrashNet frames the real model classifies at high confidence)

# 4. The operation — registers (first run) and deposits plastic, metal, paper
MQTT_PASSWORD="$MQTT_PASSWORD" \
.venv/bin/python scripts/simulate_disc_operation.py \
    --register --email sim.user@ecoloop.app --password '…' \
    --frame-dir ~/sim-images --bridge-frame-path ~/sim-images/current.png
```

The script logs every step and verifies each deposit against the backend
API (`confirmed`, `points_awarded`), then prints the user's points
before/after and the backend history total. Open the app as the same user
to see the deposits, points and impact.

## One-time operator setup for a DISC deployment

The backend seed's routing policy describes the rotary chute's bin order.
A disc station's bins are fixed by the SCWT design (docs/disc-v1.md §1):
**Metal 1, Wood 2, Plastic 3, Paper 4**. Before running a disc station
against a fresh database, align the configuration (points per class are
unchanged):

```sql
UPDATE routing_policies SET position = CASE waste_class
  WHEN 'metal' THEN 1 WHEN 'other' THEN 2
  WHEN 'plastic' THEN 3 WHEN 'paper' THEN 4 END;
UPDATE stations SET mechanism = 'disc' WHERE id = 'st-001';
```

The simulator refuses to fake a drop: if the backend routes a class to a
position that is not that class's disc bin, it aborts with this message
instead of reporting a position the disc did not physically use.
