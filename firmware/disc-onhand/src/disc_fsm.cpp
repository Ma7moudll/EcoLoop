#include "disc_fsm.h"

static const char* kNames[] = {
    "BOOT",     "HOMING",   "IDLE",       "OPEN_HATCH", "ITEM_PRESENT",
    "CLOSE_HATCH", "CAPTURE",  "CONFIRM",    "GOTO_DEP",   "GOTO_DROP",
    "RELEASE",  "DROP_CONFIRM", "SETTLE",    "LOG",        "REJECT_HOLD",
    "FAULT",    "MAINT",
};

const char* discStateName(DiscState s) {
  return kNames[static_cast<uint8_t>(s)];
}
