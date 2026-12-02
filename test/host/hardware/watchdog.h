// test/host/hardware/watchdog.h -- the pico-sdk's watchdog, for the Mac
// build (test/run.sh): the starter kit's test/host model has no watchdog
// of its own here, and the plugin's never fires on the Mac.
#pragma once
#include <stdbool.h>
#include <stdint.h>

static inline void watchdog_enable(uint32_t ms, bool pause_on_debug) { (void)ms; (void)pause_on_debug; }
static inline void watchdog_update(void) {}
