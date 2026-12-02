// =============================================================================
// Disc FSM — the sort choreography states (docs/06 §5 state names and
// deadlines; docs/04 §2 mode list) and the docs/07 canonical fault codes.
//
// ORDERING NOTE: docs/06 §5 lists GOTO dep(k) before CAPTURE, but k is the
// classification output, so that order cannot run. docs/01 §4/§7 (the
// canonical 9-step flow) and docs/12 put classification before positioning.
// This FSM follows docs/01's order with docs/06 §5's states and deadlines:
//   IDLE -> OPEN_HATCH -> ITEM_PRESENT -> CLOSE_HATCH -> CAPTURE -> CONFIRM
//        -> GOTO_DEP -> GOTO_DROP -> RELEASE -> DROP_CONFIRM -> SETTLE -> LOG
// Plus REJECT_HOLD (docs/04), FAULT (docs/04/07), MAINT (docs/04), HOMING.
// =============================================================================
#pragma once
#include <Arduino.h>

enum class DiscState : uint8_t {
  BOOT = 0,
  HOMING,
  IDLE,
  OPEN_HATCH,
  ITEM_PRESENT,
  CLOSE_HATCH,
  CAPTURE,
  CONFIRM,
  GOTO_DEP,
  GOTO_DROP,
  RELEASE,
  DROP_CONFIRM,
  SETTLE,
  LOG,
  REJECT_HOLD,
  FAULT,
  MAINT,
};

const char* discStateName(DiscState s);

// docs/07 fault matrix — canonical named codes, used verbatim on the wire.
namespace fault {
static const char* NO_OBJ    = "NO_OBJ";     // #1  warn
static const char* LOW_CONF  = "LOW_CONF";   // #2  warn
static const char* NO_DEPOSIT= "NO_DEPOSIT"; // #3  warn
static const char* HATCH     = "HATCH";      // #4  critical
static const char* DOOR      = "DOOR";       // #5  critical
static const char* ENCODER   = "ENCODER";    // #6  critical
static const char* LOST_POS  = "LOST_POS";   // #7  critical
static const char* JAM       = "JAM";        // #8  critical
static const char* TIMEOUT   = "TIMEOUT";    // #9  critical
static const char* FLAP      = "FLAP";       // #10 warn
static const char* DROPNOCONF= "DROPNOCONF"; // #11 info
static const char* MAINS     = "MAINS";      // #12 critical
static const char* COMM_PI   = "COMM_PI";    // #13 warn — in this build: laptop/AI ack timeout over MQTT (no Pi exists; name kept canonical)
static const char* CLOUD     = "CLOUD";      // #14 info
static const char* FILL_HIGH = "FILL_HIGH";  // #15 warn
static const char* FILL_FULL = "FILL_FULL";  // #16 critical
// Not in docs/07's matrix: docs/03 mandates e-stop hardware but the matrix
// assigns it no code. Reported as ESTOP and flagged in docs/disc-v1.md.
static const char* ESTOP     = "ESTOP";
}  // namespace fault
