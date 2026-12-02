// pmcard.h -- the ROMs on the card, through fsro: MAME's pacman.zip as it
// is, or its files loose, where the menu found it (NEEDS, firmware 1.11),
// or in /ARCADE, /PACMAN or /PACMAN.ZIP; with PM_MS, mspacman.zip, or
// /MSPACMAN and /MSPACMAN.ZIP. Portable: the plugin and the Mac test
// (test/card.sh, on disk images) share it. (Q*bert's qbcard.c.)
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "../sdplayer/fsro.h"
#include "pmroms.h"

#if PM_MS
#define PMCARD_HOME "/MSPACMAN"
#define PMCARD_ZIP  "/MSPACMAN.ZIP"
// after pmcard_load_roms or pmcard_load_need: the ROMs not found whose file was there, by
// MAME's name and size, with other bytes in it (or a zip entry that didn't
// unpack to them): pmroms' bits
extern uint32_t pmcard_wrong;
#else
#define PMCARD_HOME "/PACMAN"
#define PMCARD_ZIP  "/PACMAN.ZIP"
#endif

// Every file in PMCARD_HOME, then PMCARD_ZIP, until all are found: each
// ROM to its place in pm_rom_store. A zip is never read whole: its
// directory, then each wanted entry's packed bytes into buf and unpacked
// after them. buf: max bytes (the directory, and a packed ROM with the ROM
// after it, must fit); tick: called between sectors (the plugin serves the
// console), or NULL. Returns pmroms' found bits.
uint32_t pmcard_load_roms(fs_t *fs, uint8_t *buf, uint32_t max, void (*tick)(void));

// The set from the plugin's need (cvplugin's NEEDS: /ARCADE/pacman.zip, or
// /ARCADE/mspacman.zip): path and f as the menu found it (cvsd_need), that
// file first, then the other files in its folder (f left out by its first
// cluster), until all are found. path NULL (an older menu): dflt
// (CVPLUGIN_NEED0) and its folder if it's there, then PMCARD_HOME and
// PMCARD_ZIP as pmcard_load_roms has them. No ROM is taken twice. Returns
// pmroms' found bits.
uint32_t pmcard_load_need(fs_t *fs, const char *path, const fs_file_t *f, const char *dflt, uint8_t *buf, uint32_t max,
                          void (*tick)(void));
