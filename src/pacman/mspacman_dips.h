// mspacman_dips.h -- made by tools/mkdips.py from MAME 0.288's mspacman (Ms. Pac-Man); don't edit.
// Its ports: 0 DSW1.
// Command: tools/mkdips.py mspacman --title 'MS. PAC-MAN' -o src/pacman/mspacman_dips.h
#pragma once
#include "dips/dips.h"

static const dips_switch_t mspacman_dips_sw[] = {
    {"LIVES", 0, 0x0c, 0, 4},   // DSW1 Lives
    {"BONUS LIFE", 0, 0x30, 4, 4},   // DSW1 Bonus Life
    {"DIFFICULTY", 0, 0x40, 8, 2},   // DSW1 Difficulty
    {"COINAGE", 0, 0x03, 10, 4},   // DSW1 Coinage
};

static const dips_option_t mspacman_dips_opt[] = {
    {0x00, DIPS_ALWAYS, 0, 0, "1"},
    {0x04, DIPS_ALWAYS, 0, 0, "2"},
    {0x08, DIPS_ALWAYS, 0, 0, "3"},
    {0x0c, DIPS_ALWAYS, 0, 0, "5"},
    {0x00, DIPS_ALWAYS, 0, 0, "10000"},
    {0x10, DIPS_ALWAYS, 0, 0, "15000"},
    {0x20, DIPS_ALWAYS, 0, 0, "20000"},
    {0x30, DIPS_ALWAYS, 0, 0, "NONE"},
    {0x40, DIPS_ALWAYS, 0, 0, "NORMAL"},
    {0x00, DIPS_ALWAYS, 0, 0, "HARD"},
    {0x03, DIPS_ALWAYS, 0, 0, "2 COINS/1 CREDIT"},
    {0x01, DIPS_ALWAYS, 0, 0, "1 COIN/1 CREDIT"},
    {0x02, DIPS_ALWAYS, 0, 0, "1 COIN/2 CREDITS"},
    {0x00, DIPS_ALWAYS, 0, 0, "FREE PLAY"},
};

static const dips_game_t mspacman_dips = {
    "MS. PAC-MAN", "mspacman", 1, 4, 0,
    {0x49},
    {0x7f},
    mspacman_dips_sw, mspacman_dips_opt,
};
