// pmcard.c -- see pmcard.h. (Q*bert's qbcard.c, its ROMs part.)
#include "pmcard.h"

#include <string.h>

#include "../starwars/swzip.h"

static uint8_t sec[512];                // (not on the stack: the plugin's is small)

static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t le16(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8; }

#if PM_MS
uint32_t pmcard_wrong;

// the ROM still wanted whose MAME name (any case, any folder) and size
// these are (-1: none), for a file that wasn't it
static int named(const uint8_t *name, uint32_t len, uint32_t size, uint32_t found) {
    for (uint32_t k = len; k; k--)
        if (name[k - 1] == '/') { name += k; len -= k; break; }
    for (int i = 0; i < PM_ROM_FILES; i++) {
        const char *m = pm_rom_files[i].name;
        if ((found & 1u << i) || pm_rom_files[i].size != size || strlen(m) != len) continue;
        uint32_t j = 0;
        while (j < len && (name[j] | 0x20) == (uint8_t)m[j]) j++;
        if (j == len) return i;
    }
    return -1;
}
#endif

// n bytes of the open file from pos
static bool read_at(fs_t *fs, uint32_t pos, uint8_t *dst, uint32_t n, void (*tick)(void)) {
    while (n) {
        uint32_t lba = fs_lba(fs, pos / 512), o = pos % 512, k = 512 - o < n ? 512 - o : n;
        if (!lba || !fs->read(lba, sec)) return false;
        memcpy(dst, sec + o, k);
        dst += k;
        pos += k;
        n -= k;
        if (tick) tick();
    }
    return true;
}

// A zip: its end record and directory (the last of the file), then every
// entry the directory says is a ROM still wanted, unpacked into buf and
// put in its place if its CRC-32 is right.
static void take_zip(fs_t *fs, uint32_t size, uint8_t *buf, uint32_t max, void (*tick)(void), uint32_t *found) {
    uint32_t tail = size < 1024 ? size : 1024, end;
    if (tail < 22 || tail > max || !read_at(fs, size - tail, buf, tail, tick)) return;
    for (end = tail - 22;; end--) {
        if (le32(buf + end) == 0x06054B50) break;
        if (!end) return;
    }
    uint32_t count = le16(buf + end + 10), cd_size = le32(buf + end + 12), cd_at = le32(buf + end + 16);
    static struct { uint32_t local, csize; uint16_t method; int8_t rom; } want[PM_ROM_FILES];
    int n = 0;
    if (cd_size > max || cd_at + cd_size > size || !read_at(fs, cd_at, buf, cd_size, tick)) return;
    for (uint32_t at = 0, k = 0; k < count && at + 46 <= cd_size && n < PM_ROM_FILES; k++) {
        const uint8_t *e = buf + at;
        if (le32(e) != 0x02014B50) break;
        int rom = pmroms_wanted(le32(e + 24), le32(e + 16), *found);
#if PM_MS
        int w = rom < 0 && at + 46 + le16(e + 28) <= cd_size ? named(e + 46, le16(e + 28), le32(e + 24), *found) : -1;
        if (w >= 0) pmcard_wrong |= 1u << w;
#endif
        bool again = false;
        for (int j = 0; j < n; j++) again |= want[j].rom == rom;
        if (rom >= 0 && !again && ((le32(e + 20) + 3) & ~3u) + pm_rom_files[rom].size <= max) {
            want[n].local = le32(e + 42);
            want[n].csize = le32(e + 20);
            want[n].method = (uint16_t)le16(e + 10);
            want[n++].rom = (int8_t)rom;
        }
        at += 46 + le16(e + 28) + le16(e + 30) + le16(e + 32);
    }
    for (int j = 0; j < n; j++) {
        static uint8_t head[30];
        const pm_rom_file_t *r = &pm_rom_files[want[j].rom];
        if (want[j].local + 30 > size || !read_at(fs, want[j].local, head, 30, tick) || le32(head) != 0x04034B50) continue;
        uint32_t data = want[j].local + 30 + le16(head + 26) + le16(head + 28);
        if (data + want[j].csize > size || !read_at(fs, data, buf, want[j].csize, tick)) continue;
        // unpacked after the packed bytes in buf (a stored one is there already)
        uint8_t *rom = buf + ((want[j].csize + 3) & ~3u);
        bool ok = want[j].method == 8 ? swzip_inflate(buf, want[j].csize, rom, r->size)
                : want[j].method == 0 && want[j].csize == r->size ? (rom = buf, true) : false;
        if (ok && pm_crc32(0, rom, r->size) == r->crc) {
            pmroms_put(want[j].rom, rom);
            *found |= 1u << want[j].rom;
        }
#if PM_MS
        else pmcard_wrong |= 1u << want[j].rom;
#endif
    }
}

// a file: a ROM by itself (read, known by its CRC-32, put in its place), or a zip of them
static void take(fs_t *fs, const fs_file_t *f, uint8_t *buf, uint32_t max, void (*tick)(void), uint32_t *found) {
    uint32_t n = (uint32_t)f->size;
    if (f->is_dir || f->size > 0x1000000 || n < 22 || fs_open(fs, f) != FS_OK) return;
    if (pmroms_size_ok(n) && n <= max) {
        if (!read_at(fs, 0, buf, n, tick)) return;
        int rom = pmroms_wanted(n, pm_crc32(0, buf, n), *found);
        if (rom >= 0) {
            pmroms_put(rom, buf);
            *found |= 1u << rom;
            return;
        }
#if PM_MS
        int w = named((const uint8_t *)f->name, (uint32_t)strlen(f->name), n, *found);
        if (w >= 0) pmcard_wrong |= 1u << w;
#endif
        if (le32(buf) != 0x04034B50) return;
    } else {
        uint8_t magic[4];
        if (!read_at(fs, 0, magic, 4, tick) || le32(magic) != 0x04034B50) return;
    }
    take_zip(fs, n, buf, max, tick, found);
}

static fs_dir_t dir;                    // (too big for the stack)

// every file in the folder home but the one whose first cluster is skip (0: none)
// (each file as the listing comes to it: a listing keeps its place through
// a file's reads, fsro.h; fs_dir_next gives 1 for each entry)
static uint32_t take_folder(fs_t *fs, const char *home, uint32_t skip, uint8_t *buf, uint32_t max, void (*tick)(void),
                            uint32_t found) {
    fs_file_t e;
    if (found != PMROMS_ALL && fs_dir_open_path(fs, &dir, home) == FS_OK)
        while (found != PMROMS_ALL && fs_dir_next(fs, &dir, &e) == 1)
            if (!skip || e.first_clus != skip) take(fs, &e, buf, max, tick, &found);
    return found;
}

uint32_t pmcard_load_roms(fs_t *fs, uint8_t *buf, uint32_t max, void (*tick)(void)) {
#if PM_MS
    pmcard_wrong = 0;
#endif
    uint32_t found = take_folder(fs, PMCARD_HOME, 0, buf, max, tick, 0);
    fs_file_t e;
    if (found != PMROMS_ALL && fs_find(fs, PMCARD_ZIP, &e) == FS_OK) take(fs, &e, buf, max, tick, &found);
#if PM_MS
    pmcard_wrong &= ~found;
#endif
    return found;
}

// path's file f, then the rest of its folder
static uint32_t take_here(fs_t *fs, const char *path, const fs_file_t *f, uint8_t *buf, uint32_t max,
                          void (*tick)(void), uint32_t found) {
    static char folder[256];
    take(fs, f, buf, max, tick, &found);
    const char *slash = strrchr(path, '/');
    size_t len = slash ? (size_t)(slash - path) : sizeof folder;
    if (len >= sizeof folder) return found;
    memcpy(folder, path, len);
    folder[len] = 0;
    return take_folder(fs, len ? folder : "/", f->first_clus, buf, max, tick, found);
}

uint32_t pmcard_load_need(fs_t *fs, const char *path, const fs_file_t *f, const char *dflt, uint8_t *buf, uint32_t max,
                          void (*tick)(void)) {
#if PM_MS
    pmcard_wrong = 0;
#endif
    uint32_t found = 0;
    fs_file_t e;
    if (path) found = take_here(fs, path, f, buf, max, tick, found);
    else {
        if (dflt && fs_find(fs, dflt, &e) == FS_OK && !e.is_dir) found = take_here(fs, dflt, &e, buf, max, tick, found);
        found = take_folder(fs, PMCARD_HOME, 0, buf, max, tick, found);
        if (found != PMROMS_ALL && fs_find(fs, PMCARD_ZIP, &e) == FS_OK) take(fs, &e, buf, max, tick, &found);
    }
#if PM_MS
    pmcard_wrong &= ~found;
#endif
    return found;
}
