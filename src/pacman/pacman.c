// pacman -- Namco's Pac-Man (Midway's, 1980) on the ColecoVision: the cart
// runs the arcade board (../pm.c, MAME 0.288's emulation) from the user's
// ROMs on the card and sends the picture and the sound to the console as
// the Game Boy kernel's lists (../pmcv.c). RESET goes back to the menu.
//
//   core 1  serves the kernel and a list a TV frame (cvframes.c)
//   core 0  this loop: a list at a time (../pmrun.c), the board run for the
//           list's time, the changes to the picture of its last VBLANK and
//           the list's samples, handed to core 1 as soon as it will take it
//
// The console runs the game's lists back to back (their sound is a sample
// stream), and each list runs the board for just the list's time (16.77
// ms), so the game keeps the arcade's speed. A list that isn't ready when
// the console wants it makes the console run the last one again (its sound
// once more) and puts the game a list behind. The note counts those.
//
// The ROMs (MAME's "pacman" set) are read from the file the menu found for
// the plugin's need (NEEDS /ARCADE/pacman.zip, firmware 1.11) and the rest
// of its folder, or under an older menu from /ARCADE, the card's /PACMAN
// folder or /PACMAN.ZIP, loose or zipped, each known by its size and CRC-32.
//
// Built with PM_MS=1 (the mspacman target) it is Ms. Pac-Man (Midway's,
// 1981): the same board with the aux board's ROMs, MAME's "mspacman" set,
// from NEEDS /ARCADE/mspacman.zip, or /MSPACMAN or /MSPACMAN.ZIP.
//
// Controls (pmpad.h): the joystick or a USB pad's d-pad or left stick, as
// the arcade's 4-way stick in MAME; keypad * or # or a pad's - is a coin;
// keypad 1, a fire button, + or a pad's bottom or right face button one
// player; keypad 2 two players.
//
// Keypad 3 (or a USB pad's Home) opens the settings page: the board's DIP
// switches by MAME's names (lib/dips, mspacman_dips.h or pacman_dips.h),
// kept in mspacman.dip or pacman.dip next to the set. The game reads them
// at power on, so a change starts it again. Built with DIPS_NO_CREATE
// (RAM): the plugin writes into the file the menu makes (firmware 1.14),
// and under an older menu the page says the change isn't saved and it
// lasts until the plugin ends.
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/watchdog.h"

#include "cvdiag.h"
#include "cvframes.h"
#include "cvpad.h"
#include "cvsd.h"
#include "vdp.h"
#include "gbkernel.h"
#include "handoff.h"
#include "dips/dipscard.h"
#if PM_MS
#include "mspacman_dips.h"
#define GAME_DIPS   mspacman_dips
#else
#include "pacman_dips.h"
#define GAME_DIPS   pacman_dips
#endif
#include "pmcard.h"
#include "pmcv.h"
#include "pmpad.h"
#include "pmrun.h"

#define OPEN_US     20000           // serve the console this long before the card's (blocking) start
#define WATCHDOG_MS 4000            // a hang reboots into the menu
#define NOTE_US     1000000         // the menu's note is brought up to date this often
#if PM_MS
#define GAME        "Ms. Pac-Man"
#define TAG         "MS"
#define TITLE       "MS PAC-MAN"    // (as the game writes it; 240 pixels wide at 3x)
#define SET         "MSPACMAN"
#define HOME        "/MSPACMAN"     // (an older menu's place for the set: the settings' folder then)
#else
#define GAME        "Pac-Man"       // in the menu's notes
#define TAG         "PM"
#define TITLE       "PAC-MAN"
#define SET         "PACMAN"
#define HOME        "/PACMAN"
#endif

static pmcv_t enc;
static pmrun_t run;
static pmpad_t pad;
static pm_roms_t roms;
static uint8_t list[PMCV_LIST_MAX];
static size_t list_len;
static bool list_pending;                   // built, not published yet
static uint32_t seen_frames;
static fs_t fs;
static uint8_t *scratch;                    // pmcv's room before the game: a message's canvas, the card's reads
static size_t scratch_n;                    // (and the settings page's canvas, while it's up)
static dips_t dips;                         // the settings page and the board's switches
static char folder[FS_LNAME];               // the set's folder: <set>.dip goes there

#define CANVAS      (*(canvas_t *)(void *)scratch)
// a sector for <set>.dip: the room's last 512 bytes, past a canvas (pmcv.c's room is 52K)
#define SECTOR      (scratch + scratch_n - 512)
_Static_assert(sizeof(canvas_t) + 512 <= 52 * 1024, "a canvas and a sector fit pmcv's room");

// ---- the console ---------------------------------------------------------------------
static void tasks(void) {
    cvpad_task();
    cvf_task(time_us_32());
    watchdog_update();
}

static void publish(void) {
    if (list_pending && cvf_publish(list, list_len)) list_pending = false;
}

// TV frames the console has started since the last call (0: none yet, or
// the last list isn't out): for the messages' lists, a TV frame each
static uint32_t new_frames(void) {
    tasks();
    publish();
    if (list_pending) return 0;
    uint32_t f = cvf_frames(), n = f - seen_frames;
    seen_frames = f;
    return n;
}

static void send(void) {
    list_len = pmcv_tv_frame(&enc, list);
    list_pending = true;
    publish();
}

// ---- messages ------------------------------------------------------------------------
static void center(int y, const char *s, uint8_t color, int scale) {
    int w = (int)strlen(s) * 8 * scale;
    canvas_text(&CANVAS, w < VDP_W ? (VDP_W - w) / 2 : 0, y, s, color, scale);
}

static void message(const char *head, const char *l1, const char *l2, const char *l3) {
    canvas_init(&CANVAS);
    center(32, TITLE, C_LYELLOW, 3);
    if (head) center(80, head, C_WHITE, 1);
    if (l1) center(100, l1, C_GRAY, 1);
    if (l2) center(112, l2, C_GRAY, 1);
    if (l3) center(124, l3, C_GRAY, 1);
    center(176, "RESET: BACK TO THE MENU", C_LBLUE, 1);
    pmcv_canvas(&enc, &CANVAS.px[0][0]);
}

// serve the console, a list a frame, for us microseconds (forever: 0)
static void serve_for(uint32_t us) {
    uint32_t t0 = time_us_32();
    while (!us || time_us_32() - t0 < us) {
        if (!new_frames()) continue;
        pmcv_sound(&enc, NULL, 0);
        send();
    }
}

static void __attribute__((noreturn)) fail(const char *why, const char *l2, const char *l3, const char *menu_note) {
    message("IT CAN'T START", why, l2, l3);
    cvf_note(menu_note);
    serve_for(0);
    for (;;) tight_loop_contents();
}

// between a file's sectors: the console keeps its picture
static void card_tick(void) {
    if (!new_frames()) return;
    pmcv_sound(&enc, NULL, 0);
    send();
}

// ---- the game ------------------------------------------------------------------------
static uint32_t published, frames_at_start, us_max, pics_at_note;

// one list's controls: the console's controller and USB pad 1
typedef struct {
    uint8_t joy, fire, key;
    uint32_t dirs, buttons;
} controls_t;

static void controls(controls_t *c) {
    cvf_input(&c->joy, &c->fire, &c->key);
    gamepad_t g;
    c->dirs = c->buttons = 0;
    if (cvpad_get(0, &g)) {
        c->dirs = cvpad_dirs(&g);
        c->buttons = g.buttons;
    }
}

// the settings page's keys (lib/dips): keypad 3 or a pad's Home opens and
// closes it, the stick picks and changes, fire closes it, 0 is the factory's
static unsigned page_keys(const controls_t *c) {
    const unsigned d = pmpad_joy_dirs(c->joy) | pmpad_gp_dirs(c->dirs);
    const bool fire = (c->fire & 3) != 3 || (c->buttons & (GP_SOUTH | GP_EAST | GP_WEST | GP_NORTH));
    const int k = c->key == PMKEY_3 ? 3 : c->key == PMKEY_0 ? 0 : -1;
    return dips_keys(d & PMDIR_UP, d & PMDIR_DOWN, d & PMDIR_LEFT, d & PMDIR_RIGHT, fire, k, -1, c->buttons & GP_HOME);
}

// the list in list[] handed over as soon as core 1 takes it
static void hand_over(void) {
    while (!cvf_publish(list, list_len)) tasks();
    published++;
    tasks();
}

// one list: the board for the list's time with these controls, the list
// made, then handed over
static void game_list(const controls_t *c) {
    uint32_t t0 = time_us_32();
    pmpad_frame(&pad, c->joy, c->fire, c->key, c->dirs, c->buttons, &pm_in.in0, &pm_in.in1);
    list_len = pmrun_list(&run, list);
    uint32_t us = time_us_32() - t0;
    if (us > us_max) us_max = us;
    hand_over();
}

// ---- the settings page (lib/dips's dips_frame()) -----------------------------------------
// The board stops while it's up (its time is counted in lists, so it just
// waits); the lists are plain ones, the page drawn on a canvas in pmcv's
// room, and silence.
static void page_text(void *ctx, int col, int row, const char *s, uint8_t colour) {
    (void)ctx;
    canvas_fill(&CANVAS, col * 8, row * 8, (int)strlen(s) * 8, 8, C_BLACK);
    canvas_text(&CANVAS, col * 8, row * 8, s, colour, 1);
}

static void page_open(void *ctx) {
    (void)ctx;
    scratch = pmcv_scratch(&scratch_n);     // (and so the game's next picture is drawn whole)
    canvas_init(&CANVAS);
}

static void page_list(void *ctx) {
    (void)ctx;
    if (dips.dirty) {
        dips_draw(&dips, page_text, NULL);
        pmcv_canvas(&enc, &CANVAS.px[0][0]);
    }
    pmcv_sound(&enc, NULL, 0);
    list_len = pmcv_tv_frame(&enc, list);
    hand_over();
}

// the page closed: nothing changed, and the game carries on, its picture
// drawn whole again (page_open's pmcv_scratch()); or the switches changed
// (written into <set>.dip already, if it's there) and the board starts
// again at power on with them. The lists the console runs again are
// counted from here.
static void page_back(void *ctx, bool changed) {
    (void)ctx;
    if (changed) {
        if (!dips.saved) cvf_note(GAME ": settings not saved");
        pm_in.dsw1 = dips_port(&dips, 0, pm_in.dsw1);
        pm_init(&roms);                     // (the ROMs are in their store, untouched)
        pmrun_start(&run, &enc);
        pics_at_note = 0;
    }
    frames_at_start = cvf_frames();
    published = 0;
}

static const dips_calls_t page_calls = {page_open, page_list, page_back};

// the menu's bottom line, should RESET come: pictures a second, lists the
// console ran again for want of a new one (since the start), the slowest
// list this second
static void update_note(void) {
    static uint32_t t_last;
    uint32_t t = time_us_32();
    if (t - t_last < NOTE_US) return;
    int32_t again = (int32_t)(cvf_frames() - frames_at_start) - (int32_t)(published - 1);
    if (again < 0) again = 0;
    unsigned per_s = MIN(run.pictures - pics_at_note, 99u), ms = MIN(us_max / 1000, 99u), tenths = us_max / 100 % 10;
    uint32_t unsel, early, unhdr;
    cvf_bus_counts(&unsel, &early, &unhdr);
    char n[48];
    snprintf(n, sizeof n, TAG " %u/s %ldL %u.%ums r%u s%u h%u", per_s, (long)MIN(again, 9999), ms, tenths,
             (unsigned)MIN(pm_resets, 9u), (unsigned)MIN(unsel, 999u), (unsigned)MIN(unhdr, 999u));
    cvf_note(n);
    t_last = t;
    pics_at_note = run.pictures;
    us_max = 0;
}

int main(void) {
    static const cvf_config_t cfg = {gbkernel_bin, GBKERNEL_BIN_LEN, handoff_bin, HANDOFF_BIN_LEN};
    cvf_start(&cfg);
    cvd_start();
    cvd_stage(1);
    cvpad_init();
    pmcv_init(&enc);
    scratch = pmcv_scratch(&scratch_n);
    message("LOOKING FOR THE ROMS", "ON THE CARD", NULL, NULL);
    serve_for(OPEN_US);

    if (!cvsd_card_in() || !cvsd_init()) fail(cvsd_card_in() ? "THE CARD DIDN'T ANSWER" : "NO CARD IN THE SLOT", NULL, NULL, GAME ": no card");
    if (fs_mount(&fs, cvsd_read) != FS_OK) fail("NO FAT OR EXFAT ON THE CARD", NULL, NULL, GAME ": the card didn't mount");
    fs_set_writer(&fs, cvsd_write);         // (the settings page writes <set>.dip)
    cvd_stage(2);
    watchdog_enable(WATCHDOG_MS, true);
    fs_file_t need;
    const char *need_path = cvsd_need(0, &need);    // where the menu found the set (NULL: an older menu)
    uint32_t found = pmcard_load_need(&fs, need_path, &need, CVPLUGIN_NEED0, scratch, (uint32_t)scratch_n, card_tick);
    cvd_stage(3);
    if (found != PMROMS_ALL) {
        int missing = 0;
        const char *first = "";
        for (int i = 0; i < PM_ROM_FILES; i++)
            if (!(found & 1u << i) && !missing++) first = pm_rom_files[i].name;
        char l2[40], note[48];
        if (!found) snprintf(l2, sizeof l2, "NONE OF ITS %d FILES IS THERE", PM_ROM_FILES);
        else snprintf(l2, sizeof l2, "%d OF %d MISSING: %.14s", missing, PM_ROM_FILES, first);
#if PM_MS
        // a file there by a ROM's name and size, but not its bytes (pmcard.h)
        int wrong = 0;
        const char *bad = "";
        for (int i = 0; i < PM_ROM_FILES; i++)
            if (pmcard_wrong & 1u << i && !wrong++) bad = pm_rom_files[i].name;
        if (wrong == 1 && missing == 1) snprintf(l2, sizeof l2, "%.12s IS THERE, BUT WRONG", bad);
        else if (wrong) snprintf(l2, sizeof l2, "%d OF %d MISSING, %.9s WRONG", missing, PM_ROM_FILES, bad);
#endif
        for (char *c = l2; *c; c++)
            if (*c >= 'a' && *c <= 'z') *c = (char)(*c - 'a' + 'A');
        snprintf(note, sizeof note, GAME ": %d of %d ROMs missing", missing, PM_ROM_FILES);
#if PM_MS
        if (wrong) snprintf(note, sizeof note, GAME ": %.12s is wrong", bad);
#endif
        if (need_path) {                // the set the menu gave: it asks for another next time
            cvsd_need_bad(0);
            fail("THAT ISN'T " TITLE "'S SET", "PICK IT AGAIN NEXT TIME", l2, note);
        }
        fail("PUT MAME'S " SET ".ZIP", "IN /ARCADE ON THE CARD", l2, note);
    }
    pmroms_roms(&roms);
    dips_init(&dips, &GAME_DIPS);           // the switches: MAME's, or <set>.dip's
    const char *where = dips_folder(&fs, HOME, folder);
    if (dips_load(&dips, &fs, where, SECTOR)) pm_in.dsw1 = dips_port(&dips, 0, pm_in.dsw1);
    pm_audio_rate_q8(PMCV_RATE_Q8);
    pm_init(&roms);
    pmrun_start(&run, &enc);
    cvd_stage(4);
    cvf_note(GAME);

    while (list_pending) tasks(), publish();          // the last message's list out first
    frames_at_start = cvf_frames();
    for (;;) {
        controls_t c;
        controls(&c);
        if (dips_frame(&dips, page_keys(&c), &fs, where, SECTOR, &page_calls, NULL)) game_list(&c);
        update_note();
    }
}
