// Frog's OS Loader for AS01: patch the live ACPI tables in RAM, then start the chosen system.
// Writes no file or flash. UEFI variables: files refused by Secure Boot, files that the user allowed and their boot
// entries (Tools, D), OsIndications (Tools, E), and the system that the user picked last. EC writes: only the standby flag (EC RAM B0h).
// The menu items "Flash ... EC" start the vendor flash tool; this program never flashes by itself.
// Under Secure Boot every file goes through LoadImage, so the firmware checks its signature.
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef struct { int group; const u8 *old, *new; u32 size, count; } Patch;
typedef struct { const char *name, *signature, *table_id; } Group;
#include "patches.h"
#define COUNT(a) ((int)(sizeof(a) / sizeof((a)[0])))

static int same(const void *a, const void *b, u64 n) {
    const u8 *x = a, *y = b;
    while (n--) if (*x++ != *y++) return 0;
    return 1;
}

static u64 get(const u8 *p, int n) {  // little-endian, any alignment
    u64 v = 0;
    while (n--) v = v << 8 | p[n];
    return v;
}

static u8 sum(const u8 *p, u32 n) {
    u8 s = 0;
    while (n--) s += *p++;
    return s;
}

static int valid(const u8 *t) {
    u32 n = (u32)get(t + 4, 4);
    return n >= 36 && n < 0x100000 && !sum(t, n);
}

static int is_target(const u8 *t, int group) {
    const char *id = GROUPS[group].table_id;
    return same(t, GROUPS[group].signature, 4) && (!*id || same(t + 16, id, 8));
}

static void note(u32 at, const Patch *p);

// Check every match count of the group first, then write. Returns 1 when patched.
static int patch_table(u8 *t, int group) {
    u32 n = (u32)get(t + 4, 4);
    if (!valid(t) || !is_target(t, group)) return 0;
    for (int write = 0; write < 2; write++)
        for (int i = 0; i < COUNT(PATCHES); i++) {
            const Patch *p = &PATCHES[i];
            u32 found = 0;
            if (p->group != group) continue;
            for (u32 at = 36; at + p->size <= n; at++) {
                if (!same(t + at, p->old, p->size)) continue;
                found++;
                if (write) {
                    for (u32 k = 0; k < p->size; k++) t[at + k] = p->new[k];
                    note(at, p);
                }
                at += p->size - 1;
            }
            if (!write && found != p->count) return 0;
        }
    t[9] -= sum(t, n);
    return 1;
}

static void sha256(const u8 *data, u64 size, u8 *out) {
    static const u32 K[64] = {
        0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
        0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
        0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
        0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
        0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
        0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
    u32 h[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19}, w[64];
#define ROR(x, n) ((x) >> (n) | (x) << (32 - (n)))
    for (u64 at = 0, end = (size + 9 + 63) / 64 * 64; at < end; at += 64) {
        u32 v[8];
        for (u32 i = 0; i < 16; i++) {
            w[i] = 0;
            for (u64 k = at + 4 * i; k < at + 4 * i + 4; k++)
                w[i] = w[i] << 8 | (k < size ? data[k] : k == size ? 0x80 : k >= end - 8 ? (u8)(size * 8 >> 8 * (end - 1 - k)) : 0);
        }
        for (int i = 16; i < 64; i++)
            w[i] = w[i - 16] + w[i - 7] + (ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ w[i - 15] >> 3) +
                   (ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ w[i - 2] >> 10);
        for (int i = 0; i < 8; i++) v[i] = h[i];
        for (int i = 0; i < 64; i++) {
            u32 a = v[7] + (ROR(v[4], 6) ^ ROR(v[4], 11) ^ ROR(v[4], 25)) + ((v[4] & v[5]) ^ (~v[4] & v[6])) + K[i] + w[i];
            u32 b = (ROR(v[0], 2) ^ ROR(v[0], 13) ^ ROR(v[0], 22)) + ((v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]));
            for (int k = 7; k > 0; k--) v[k] = v[k - 1];
            v[4] += a;
            v[0] = a + b;
        }
        for (int i = 0; i < 8; i++) h[i] += v[i];
    }
    for (int i = 0; i < 32; i++) out[i] = (u8)(h[i / 4] >> (24 - 8 * (i % 4)));
}

static u8 in8(u16 port);
static void out8(u16 port, u8 v);
static void pause_us(u64 us);

static int ec_wait(u8 mask, u8 want) {  // at most 100 ms
    for (int i = 0; i < 2000; i++) {
        if ((in8(0x66) & mask) == want) return 1;
        pause_us(50);
    }
    return 0;
}

static int ec_read(u8 offset) {  // ACPI EC read command 80h, or -1
    if (!ec_wait(3, 0)) return -1;
    out8(0x66, 0x80);
    if (!ec_wait(2, 0)) return -1;
    out8(0x62, offset);
    return ec_wait(1, 1) ? in8(0x62) : -1;
}

static void ec_write(u8 offset, u8 value) {  // ACPI EC write command 81h
    if (!ec_wait(3, 0)) return;
    out8(0x66, 0x81);
    if (!ec_wait(2, 0)) return;
    out8(0x62, offset);
    if (ec_wait(2, 0)) out8(0x62, value);
}

// Which EC is running? Both images report version 0.1B.1. With the standby flag set, versions 5 and 6 of
// the modified EC keep the fan speed in EC RAM B9h, which the vendor EC never touches. The fan stops for
// a second or two. Set PROBE_MS well above the period of the EC fan task (about one second).
#define FLAG 0xB0
#define KEPT 0xB9
#define PROBE_MS 10000
enum { EC_UNKNOWN, EC_ORIGINAL, EC_MODDED, EC_PROBING };
static int ec_state = EC_UNKNOWN, probe_left;

static void flag_clear(void) {
    for (int i = 0; i < 5; i++) {
        ec_write(FLAG, 0);
        if (ec_read(FLAG) == 0) return;
    }
}

static void probe_start(void) {
    if (ec_read(0) != 0 || ec_read(1) != 0x1B || ec_read(2) != 1) return;  // not an AS01 EC we know
    ec_write(FLAG, 0x5A);
    ec_state = EC_PROBING;
    probe_left = PROBE_MS;
}

static int probe_step(int ms) {  // call every ms; returns 1 when the answer is known
    if (ec_state != EC_PROBING) return 0;
    if (ec_read(KEPT) > 0) ec_state = EC_MODDED;
    else if ((probe_left -= ms) <= 0) ec_state = EC_ORIGINAL;
    else return 0;
    flag_clear();
    return 1;
}

#if defined HOST_TEST || defined EC_MODEL  // a small EC for tests: EC_MODEL is for an emulator, which has none
// kind: 0 vendor, 1 modified, 2 silent, 3 other version
static u8 ram[256] = {[1] = 0x1B, [2] = 1, [0x6B] = 41, [0x80] = 3, [0x93] = 87};
static int kind = 1, pwm = 77, command, offset = -1, data = -1;
static u64 now;
static u8 in8(u16 port) {
    if (port == 0x4f) return 0;
    if (kind == 2) return 0xff;
    if (port == 0x66) return data >= 0;
    int v = data;
    data = -1;
    return (u8)v;
}
static void out8(u16 port, u8 v) {
    if (port == 0x66) command = v, offset = -1;
    else if (port != 0x62) return;
    else if (command == 0x80) data = ram[v];
    else if (offset < 0) offset = v;
    else ram[offset] = v;
}
static void model_time(u64 us) {
    u64 second = now / 1000000;
    now += us;
    if (now / 1000000 == second || kind != 1) return;  // the fan task, once a second
    if (ram[FLAG] == 0x5A) { if (!ram[KEPT]) ram[KEPT] = (u8)pwm, pwm = 0; }
    else if (ram[KEPT]) pwm = ram[KEPT], ram[KEPT] = 0;
}
#endif

#ifdef HOST_TEST
#include <stdio.h>
#include <stdlib.h>
static void note(u32 at, const Patch *p) { (void)at; (void)p; }
static void pause_us(u64 us) { model_time(us); }
// "ec KIND FLAG", or IN OUT GROUP to compare the result with patch_acpi.py, or IN - sha
int main(int argc, char **argv) {
    static u8 t[0x100000];
    if (argc == 4 && same(argv[1], "ec", 3)) {
        kind = atoi(argv[2]);
        ram[1] += kind == 3, ram[FLAG] = (u8)atoi(argv[3]);
        probe_start();
        for (int i = 0; i < 1000 && !probe_step(50); i++) pause_us(50000);
        u64 answer = now;
        pause_us(1000000); pause_us(1000000);
        printf("STATE %d FLAG %d PWM %d KEPT %d MS %d\n", ec_state, ram[FLAG], pwm, ram[KEPT], (int)(answer / 1000));
        return 0;
    }
    FILE *f = argc == 4 ? fopen(argv[1], "rb") : 0;
    if (!f) return 2;
    size_t n = fread(t, 1, sizeof t, f);
    fclose(f);
    if (same(argv[3], "sha", 4)) {
        u8 hash[32];
        sha256(t, n, hash);
        for (int i = 0; i < 32; i++) printf("%02x", hash[i]);
        return 0;
    }
    if (n < 36 || get(t + 4, 4) != n || !patch_table(t, atoi(argv[3]))) return 1;
    f = fopen(argv[2], "wb");
    return !f || fwrite(t, 1, n, f) != n || fclose(f);
}
#else

#include "uphk.h"
#include "gp18.h"
#include "font.h"
typedef struct { const u16 *path; u32 size, crc; } KitFile;
#include "ecflash.h"

typedef void *Handle;
typedef struct { u32 a; u16 b, c; u8 d[8]; } Guid;
typedef struct Text {
    u64 (*reset)(struct Text *, u8);
    u64 (*print)(struct Text *, const u16 *);
    void *unused[4];
    u64 (*clear)(struct Text *);
} Text;
typedef struct { u16 scan, character; } Key;
typedef struct Input { u64 (*reset)(struct Input *, u8); u64 (*read)(struct Input *, Key *); } Input;
typedef struct {
    u8 header[24];
    void *unused0[5];
    u64 (*allocate_pool)(int, u64, void **);
    u64 (*free_pool)(void *);
    void *unused1[9];
    u64 (*handle_protocol)(Handle, const Guid *, void **);
    void *unused2[5];
    u64 (*load_image)(u8, Handle, void *, void *, u64, Handle *);
    u64 (*start_image)(Handle, u64 *, u16 **);
    void *exit;
    u64 (*unload_image)(Handle);
    void *unused3[2];
    u64 (*stall)(u64);
    u64 (*watchdog)(u64, u64, u64, const u16 *);
    u64 (*connect)(Handle, Handle *, void *, u8);
    void *unused5[5];
    u64 (*locate_handles)(int, const Guid *, void *, u64 *, Handle **);
    u64 (*locate_protocol)(const Guid *, void *, void **);
    void *unused6[2];
    u64 (*crc32)(const void *, u64, u32 *);
} Boot;
typedef struct {
    u8 header[24];
    void *unused0[6];
    u64 (*get_variable)(const u16 *, const Guid *, u32 *, u64 *, void *);
    void *next_variable;
    u64 (*set_variable)(const u16 *, const Guid *, u32, u64, const void *);
    void *next_count;
    void (*reset)(int, u64, u64, const void *);  // 0: cold
} Runtime;
typedef struct Security { u64 (*check)(const struct Security *, const u8 *, const u8 *, u64, u8); } Security;
typedef struct AcpiTable { u64 (*install)(struct AcpiTable *, const void *, u64, u64 *); u64 (*uninstall)(struct AcpiTable *, u64); } AcpiTable;
typedef struct { Guid guid; const u8 *table; } Config;
typedef struct {
    u8 header[24];
    u16 *vendor;
    u32 revision;
    Handle in_handle; Input *in;
    Handle out_handle; Text *out;
    Handle err_handle; void *err;
    Runtime *runtime;
    Boot *boot;
    u64 config_count;
    Config *config;
} System;
typedef struct {
    u32 revision; Handle parent; System *system; Handle device;
    void *path, *reserved;
    u32 options_size; const void *options;
} Loaded;
typedef struct File {
    u64 revision;
    u64 (*open)(struct File *, struct File **, const u16 *, u64, u64);
    u64 (*close)(struct File *);
    void *remove;
    u64 (*read)(struct File *, u64 *, void *);
    void *write;
    u64 (*get_position)(struct File *, u64 *);
    u64 (*set_position)(struct File *, u64);
} File;
typedef struct Volume { u64 revision; u64 (*open)(struct Volume *, File **); } Volume;
typedef struct { u32 version, width, height, rest[6]; } GopInfo;
typedef struct { u32 count, current; GopInfo *info; } GopMode;
typedef struct Gop {
    u64 (*query)(struct Gop *, u32, u64 *, GopInfo **);
    u64 (*set)(struct Gop *, u32);
    u64 (*blt)(struct Gop *, u32 *, int, u64, u64, u64, u64, u64, u64, u64);
    GopMode *mode;
} Gop;
_Static_assert(__builtin_offsetof(Boot, unload_image) == 24 + 25 * 8, "boot services layout");
_Static_assert(__builtin_offsetof(Boot, locate_handles) == 24 + 36 * 8, "boot services layout");
_Static_assert(__builtin_offsetof(Boot, watchdog) == 24 + 29 * 8, "boot services layout");
_Static_assert(__builtin_offsetof(Boot, crc32) == 24 + 40 * 8, "boot services layout");
_Static_assert(__builtin_offsetof(System, config) == 112, "system table layout");
_Static_assert(__builtin_offsetof(Loaded, options) == 56, "loaded image layout");

static const Guid ACPI2 = {0x8868e871, 0xe4f1, 0x11d3, {0xbc, 0x22, 0, 0x80, 0xc7, 0x3c, 0x88, 0x81}};
static const Guid ACPI_TABLE = {0xffe06bdd, 0x6107, 0x46a6, {0x7b, 0xb2, 0x5a, 0x9c, 0x7e, 0xc5, 0x27, 0x5c}};
static const Guid LOADED = {0x5b1b31a1, 0x9562, 0x11d2, {0x8e, 0x3f, 0, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static const Guid VOLUME = {0x964e5b22, 0x6459, 0x11d2, {0x8e, 0x39, 0, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static const Guid PATH = {0x09576e91, 0x6d3f, 0x11d2, {0x8e, 0x39, 0, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static const Guid GRAPHICS = {0x9042a9de, 0x23dc, 0x4a38, {0x96, 0xfb, 0x7a, 0xde, 0xd0, 0x80, 0x51, 0x6a}};
static const Guid GLOBAL = {0x8be4df61, 0x93ca, 0x11d2, {0xaa, 0x0d, 0, 0xe0, 0x98, 0x03, 0x2b, 0x8c}};
static const Guid ROTATION = {0xef9a6033, 0x6e54, 0x448c, {0xa3, 0x93, 0xee, 0xc4, 0xd6, 0x89, 0xdc, 0x62}};
static const Guid SECURITY2 = {0x94ab2f58, 0x1438, 0x4ef1, {0x91, 0x52, 0x18, 0x94, 0x1a, 0x3a, 0x0e, 0x68}};
static const Guid FROG = {0x5f0a51d1, 0x0a50, 0x4c1e, {0x9b, 0x7e, 0x46, 0x72, 0x6f, 0x67, 0x30, 0x31}};
static const u16 WINDOWS[] = L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi";
static const u16 FALLBACK[] = L"\\EFI\\BOOT\\BOOTX64.EFI";
static const u16 NAMES[] = L"\\EFI\\AS01\\names.txt";
static const u16 MEMTEST[] = L"\\EFI\\AS01\\memtest.efi";
// Looked for in every \EFI folder; the first one found in a folder counts.
static const u16 *const LOADERS[] = {
    L"shimx64.efi", L"steamcl.efi", L"systemd-bootx64.efi", L"grubx64.efi", L"refind_x64.efi", L"limine_x64.efi", L"limine.efi",
    L"bootx64.efi",
};
static const char MARK[] = "AS01-FROGS-BOOTLOADER";  // recognises other copies of this program, older ones too: never change it
static System *sys;
static int secure_boot;

// ---- Screen. Everything is drawn on a landscape canvas and turned while it is copied. The Slide panel is
// 1080x1920, and its BIOS turns the picture only inside its own menus: the ScreenRotation module takes its
// GOP hooks away just before a boot application starts (AGENTS.md 4.9).
enum { BLACK = 0, WHITE = 0xFFFFFF };  // black and white only; the highlight is black on white
#define SCALE 2  // text size: screen pixels per dot of the 8x16 font
enum { CELL_W = 8 * SCALE, CELL_H = 16 * SCALE };
_Static_assert(sizeof FONT == 95 * 16, "font.bin");
static const u32 PANEL[2] = {1080, 1920};
static Gop *gop;
static u32 W, H, *canvas, *strip;
static int turn;  // as in ScreenRotationPolicy: 0 upright, 1 right, 2 left (the left panel edge is up)

static void show(u32 x, u32 y, u32 w, u32 h) {
    if (!gop || x + w > W || y + h > H) return;
    for (u32 j = 0; j < h; j++)
        for (u32 i = 0; i < w; i++)
            strip[!turn ? j * w + i : turn == 1 ? i * h + h - 1 - j : (w - 1 - i) * h + j] = canvas[(y + j) * W + x + i];
    if (!turn) gop->blt(gop, strip, 2, 0, 0, x, y, w, h, 0);
    else if (turn == 1) gop->blt(gop, strip, 2, 0, 0, H - y - h, x, h, w, 0);
    else gop->blt(gop, strip, 2, 0, 0, y, W - x - w, h, w, 0);
}

static void fill(u32 x, u32 y, u32 w, u32 h, u32 color) {
    if (!gop) return;
    for (u32 j = y; j < y + h && j < H; j++)
        for (u32 i = x; i < x + w && i < W; i++) canvas[j * W + i] = color;
}

static void draw(u32 x, u32 y, char c, int inverse) {
    if (!gop || x + CELL_W > W || y + CELL_H > H) return;
    if (c < 0x20 || c > 0x7e) c = '?';
    const u8 *rows = FONT + (c - 0x20) * 16;
    for (u32 j = 0; j < CELL_H; j++)
        for (u32 i = 0; i < CELL_W; i++)
            canvas[(y + j) * W + x + i] = (rows[j / SCALE] >> (7 - i / SCALE) & 1) != inverse ? WHITE : BLACK;
}

static u32 text(u32 x, u32 y, const char *s, int inverse) {
    for (; *s; s++, x += CELL_W) draw(x, y, *s, inverse);
    return x;
}

static int variable(const u16 *name, const Guid *guid) {  // first byte, or -1
    u8 value[8];
    u64 size = sizeof value;
    return sys->runtime->get_variable(name, guid, 0, &size, value) || !size ? -1 : value[0];
}

static void screen_init(void) {
    if (sys->boot->handle_protocol(sys->out_handle, &GRAPHICS, (void **)&gop) &&
        sys->boot->locate_protocol(&GRAPHICS, 0, (void **)&gop)) { gop = 0; return; }
    // Sharp means the native mode of the Slide panel. On any other screen keep the mode that the BIOS chose.
    for (u32 i = 0; i < gop->mode->count && !same(&gop->mode->info->width, PANEL, sizeof PANEL); i++) {
        GopInfo *info;
        u64 size;
        if (gop->query(gop, i, &size, &info)) continue;
        if (same(&info->width, PANEL, sizeof PANEL)) gop->set(gop, i);
        sys->boot->free_pool(info);
    }
    W = gop->mode->info->width, H = gop->mode->info->height;
    if (W < H) {
        u32 w = W;
        W = H, H = w;
        turn = variable(L"ScreenRotationPolicy", &ROTATION) == 1 ? 1 : 2;
    }
    if (sys->boot->allocate_pool(2, (u64)W * H * 8, (void **)&canvas)) { gop = 0; return; }
    strip = canvas + (u64)W * H;
    fill(0, 0, W, H, BLACK);
    show(0, 0, W, H);
}

// ---- Log. print() goes to the screen at each newline, a little slower than it could.
#define LOG_TOP 64
#define LOG_LINE_US 30000
static u32 log_x, log_y;

static void print(const char *s) {
    if (!gop) {  // no graphics: plain text console
        for (u16 c[2] = {0, 0}; *s; s++) {
            if (*s == '\n') sys->out->print(sys->out, L"\r");
            c[0] = (u8)*s;
            sys->out->print(sys->out, c);
        }
        return;
    }
    for (; *s; s++) {
        if (*s != '\n' && log_x + CELL_W <= W) { draw(log_x, log_y, *s, 0); log_x += CELL_W; }
        if (*s != '\n') continue;
        show(0, log_y, W, CELL_H);
        pause_us(LOG_LINE_US);
        log_x = 24;
        if (log_y + 2 * CELL_H <= H) { log_y += CELL_H; continue; }
        for (u32 i = LOG_TOP * W; i < log_y * W; i++) canvas[i] = canvas[i + CELL_H * W];
        fill(0, log_y, W, CELL_H, BLACK);
        show(0, LOG_TOP, W, H - LOG_TOP);
    }
}

static void log_open(const char *title) {
    if (!gop) sys->out->clear(sys->out);
    fill(0, 0, W, H, BLACK);
    text(24, 16, title, 0);
    show(0, 0, W, H);
    log_x = 24, log_y = LOG_TOP;
}

#define OK() print("[  OK  ] ")
#define INFO() print("[ INFO ] ")
#define SKIP() print("[ SKIP ] ")
#define FAIL() print("[FAILED] ")

static void number(u32 v) {
    char s[11];
    int i = 10;
    s[i] = 0;
    do s[--i] = '0' + v % 10; while (v /= 10);
    print(s + i);
}

static void hex(u64 v, int digits) {
    char s[2] = {0, 0};
    while (digits--) { s[0] = "0123456789ABCDEF"[v >> 4 * digits & 15]; print(s); }
}

static void wide(const u16 *s) {
    for (char c[2] = {0, 0}; s && *s; s++) { c[0] = *s < 0x80 ? (char)*s : '?'; print(c); }
}

static void note(u32 at, const Patch *p) {  // one line per patched place
    u32 shown = p->size > 6 ? 6 : p->size;
    print("           +"); hex(at, 5); print("  ");
    for (u32 i = 0; i < shown; i++) { hex(p->old[i], 2); print(" "); }
    print(p->size > shown ? "... -> " : "-> ");
    for (u32 i = 0; i < shown; i++) { hex(p->new[i], 2); print(" "); }
    if (p->size > shown) { print("... ("); number(p->size); print(" bytes)"); }
    print("\n");
}

static const u8 *find_xsdt(void) {
    const u8 *rsdp = 0, *xsdt;
    for (u64 i = 0; i < sys->config_count; i++)
        if (same(&sys->config[i].guid, &ACPI2, sizeof ACPI2)) rsdp = sys->config[i].table;
    if (!rsdp || !same(rsdp, "RSD PTR ", 8) || rsdp[15] < 2) return 0;
    xsdt = (const u8 *)get(rsdp + 24, 8);
    return xsdt && same(xsdt, "XSDT", 4) && valid(xsdt) ? xsdt : 0;
}

static void list_tables(void) {
    const u8 *xsdt = find_xsdt();
    if (!xsdt) { FAIL(); print("ACPI: no valid XSDT\n"); return; }
    OK(); print("ACPI: XSDT at "); hex((u64)xsdt, 8); print(", "); number(((u32)get(xsdt + 4, 4) - 36) / 8); print(" tables:");
    for (u32 at = 36; at + 8 <= get(xsdt + 4, 4); at += 8) {
        const u8 *t = (const u8 *)get(xsdt + at, 8);
        char name[6] = {' '};
        for (int i = 0; t && i < 4; i++) name[i + 1] = (char)t[i];
        if (log_x + 6 * CELL_W > W) print("\n        ");
        print(name);
    }
    print("\n");
}

static const char *patch_live(int group) {
    const u8 *xsdt = find_xsdt(), *fadt = 0;
    u8 *target = 0;
    int targets = 0;
    if (!xsdt) return "bad XSDT";
    for (u32 at = 36; at + 8 <= get(xsdt + 4, 4); at += 8) {
        u8 *t = (u8 *)get(xsdt + at, 8);
        if (!t) continue;
        if (same(t, "FACP", 4)) fadt = t;
        else if (is_target(t, group)) target = t, targets++;
    }
    if (!fadt || get(fadt + 4, 4) < 148) return "bad FADT";
    if (same(GROUPS[group].signature, "DSDT", 4)) {
        u64 low = get(fadt + 40, 4), high = get(fadt + 140, 8);
        if (low && high && low != high) return "two DSDTs";
        target = (u8 *)(high ? high : low);
        targets = target != 0;
    }
    if (targets != 1) return "table not found";
    // The button fix would double every press in S3 mode (fixed power button).
    if (same(GROUPS[group].name, "button", 6) && (get(fadt + 112, 4) & 0x200010) != 0x200010)
        return "Modern Standby is off";
    return patch_table(target, group) ? 0 : "table does not match";
}

static int in_dsdt(const char *name) {
    const u8 *xsdt = find_xsdt();
    for (u32 at = 36; xsdt && at + 8 <= get(xsdt + 4, 4); at += 8) {
        const u8 *t = (const u8 *)get(xsdt + at, 8);
        if (!t || !same(t, "FACP", 4)) continue;
        t = (const u8 *)(get(t + 4, 4) >= 148 && get(t + 140, 8) ? get(t + 140, 8) : get(t + 40, 4));
        for (u32 i = 36; t && i + 4 <= get(t + 4, 4); i++) if (same(t + i, name, 4)) return 1;
    }
    return 0;
}

// Let the firmware add a table, then check that it is really listed.
static const char *add_table(const u8 *aml, u32 size, u64 *key) {
    AcpiTable *acpi;
    const u8 *xsdt;
    if (sys->boot->locate_protocol(&ACPI_TABLE, 0, (void **)&acpi)) return "no ACPI table service";
    if (acpi->install(acpi, aml, size, key)) return "table refused";
    if (!(xsdt = find_xsdt())) return "bad XSDT";
    for (u32 at = 36; at + 8 <= get(xsdt + 4, 4); at += 8) {
        const u8 *t = (const u8 *)get(xsdt + at, 8);
        if (t && same(t, aml, size)) return 0;
    }
    return "table not listed";
}

#ifdef EC_MODEL
static void pause_us(u64 us) { sys->boot->stall(us); model_time(us); }
#else
static void pause_us(u64 us) { sys->boot->stall(us); }
static u8 in8(u16 port) { u8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static void out8(u16 port, u8 v) { __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port)); }
#endif

// XDATA 91C8 (host D1C8), read only: A5h means that software keeps the fan in manual mode.
// Same port sequence as the ayaneo-platform Linux driver. Used only before flashing the EC.
static int fan_override(void) {
    static const u8 SETUP[] = {0x2e, 0x11, 0x2f, 0xD1, 0x2e, 0x10, 0x2f, 0xC8, 0x2e, 0x12, 0x2f};
    __asm__ volatile("cli");
    for (int i = 0; i < COUNT(SETUP); i++) out8(i & 1 ? 0x4f : 0x4e, SETUP[i]);
    int value = in8(0x4f);
    __asm__ volatile("sti");
    return value;
}

static char lower(u16 c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c < 0x80 ? (char)c : '?'; }

// ---- Files that the user allowed (Tools, D). Secure Boot refuses a file that no trusted key has signed. The user can
// allow exactly that file, by its SHA-256, on this screen. Same idea as the hashes of shim and MokManager: the list
// is a variable without runtime access, so a running system cannot change it. The firmware always checks first.
// A boot manager may refuse to go on, or hang, when one of its own files is refused. So the refused files are kept
// over a restart too, with the system that was being started.
#define ALLOWED L"FrogAllowedFiles"
#define REFUSED L"FrogRefusedFiles"
typedef struct { u8 hash[32]; char path[80], system[44]; } Refused;
static u8 allowed[16][32];
static int allowed_count, refused_count, keep_refused = 1, by_user;  // by_user: the last file was accepted through the list
static Refused refused[8];
static const char *starting;  // name of the system being started, or 0
static u64 (*firmware_check)(const Security *, const u8 *, const u8 *, u64, u8);

static void path_text(const u8 *path, char *out, u32 room) {  // the file part of a device path
    u32 n = 0;
    for (; path && path[0] != 0x7f && get(path + 2, 2) >= 4; path += get(path + 2, 2))
        for (u32 k = 4; path[0] == 4 && path[1] == 4 && k + 1 < get(path + 2, 2) && n + 1 < room; k += 2) {
            u16 c = (u16)get(path + k, 2);
            if (c) out[n++] = c < 0x80 ? (char)c : '?';
        }
    out[n] = 0;
}

static u64 check_file(const Security *this, const u8 *path, const u8 *data, u64 size, u8 policy) {
    u8 hash[32];
    u64 status = firmware_check(this, path, data, size, policy);
    if (!status || !data || !size) return status;
    sha256(data, size, hash);
    for (int i = 0; i < allowed_count; i++) if (same(allowed[i], hash, 32)) { by_user = 1; return 0; }
    for (int i = 0; i < refused_count; i++) if (same(refused[i].hash, hash, 32)) return status;
    if (!keep_refused || refused_count == COUNT(refused)) return status;
    for (int i = 0; i < 32; i++) refused[refused_count].hash[i] = hash[i];
    Refused *new = &refused[refused_count++];
    path_text(path, new->path, sizeof new->path);
    for (u32 i = 0; i < sizeof new->system; i++) new->system[i] = 0;
    if (!starting) return status;
    for (u32 i = 0; i + 1 < sizeof new->system && starting[i]; i++) new->system[i] = starting[i];
    sys->runtime->set_variable(REFUSED, &FROG, 3, (u64)refused_count * sizeof *new, refused);
    return status;
}

static void allow_init(void) {
    Security *security;
    u32 attributes = 0;
    u64 size = sizeof allowed;
    if (!secure_boot || sys->boot->locate_protocol(&SECURITY2, 0, (void **)&security)) return;
    // With runtime access (4) a running system wrote it, not this program.
    if (!sys->runtime->get_variable(ALLOWED, &FROG, &attributes, &size, allowed) && attributes == 3) allowed_count = (int)(size / 32);
    size = sizeof refused, attributes = 0;
    if (!sys->runtime->get_variable(REFUSED, &FROG, &attributes, &size, refused) && attributes == 3) refused_count = (int)(size / sizeof *refused);
    for (int i = 0; i < refused_count; i++) refused[i].path[sizeof refused[i].path - 1] = refused[i].system[sizeof refused[i].system - 1] = 0;
    firmware_check = security->check;
    security->check = check_file;
}

static u64 allow_save(void) {  // a different variable of this name has to go first
    sys->runtime->set_variable(ALLOWED, &FROG, 0, 0, 0);
    return allowed_count ? sys->runtime->set_variable(ALLOWED, &FROG, 3, (u64)allowed_count * 32, allowed) : 0;
}

// ---- Files
static const char *error_text(u64 status) {
    switch (status & 0xff) {
    case 26: case 15: return secure_boot ? "INVALID SIGNATURE, refused by Secure Boot" : "ACCESS DENIED";
    case 14: return "FILE NOT FOUND";
    case 1: case 3: return "NOT A VALID EFI PROGRAM";
    case 7: return "DEVICE ERROR";
    case 9: return "OUT OF MEMORY";
    default: return "IT ENDED AND CAME BACK";
    }
}

static File *open_root(Handle device) {
    Volume *volume;
    File *root;
    return sys->boot->handle_protocol(device, &VOLUME, (void **)&volume) || volume->open(volume, &root) ? 0 : root;
}

static u64 file_size(File *root, const u16 *path) {  // 0: missing or empty
    File *file;
    u64 size = 0;
    if (root->open(root, &file, path, 1, 0)) return 0;
    if (file->set_position(file, ~0ull) || file->get_position(file, &size)) size = 0;
    file->close(file);
    return size;
}

static u8 *read_file(File *root, const u16 *path, u64 size) {  // exactly size bytes, or 0
    File *file;
    u8 *data;
    u64 n = size;
    if (!size || file_size(root, path) != size || root->open(root, &file, path, 1, 0)) return 0;
    if (!sys->boot->allocate_pool(2, size, (void **)&data) && (file->read(file, &n, data) || n != size)) {
        sys->boot->free_pool(data);
        data = 0;
    }
    file->close(file);
    return data;
}

// Load a file by its full device path. The firmware checks the signature here.
static u64 load(Handle self, Handle device, const u16 *name, Handle *image) {
    Boot *b = sys->boot;
    u8 *path, *full;
    u32 n = 0, size = 2;
    *image = 0;
    if (b->handle_protocol(device, &PATH, (void **)&path)) return 14;
    for (const u16 *c = name; *c; c++) size += 2;
    while (path[n] != 0x7f && get(path + n + 2, 2) >= 4) n += (u32)get(path + n + 2, 2);
    if (path[n] != 0x7f || b->allocate_pool(2, n + 8 + size, (void **)&full)) return 9;
    for (u32 k = 0; k < n; k++) full[k] = path[k];
    full[n] = full[n + 1] = 4;  // media, file path
    full[n + 2] = (u8)(4 + size);
    full[n + 3] = 0;
    for (u32 k = 0; k < size; k++) full[n + 4 + k] = ((const u8 *)name)[k];
    n += 4 + size;
    full[n] = 0x7f, full[n + 1] = 0xff, full[n + 2] = 4, full[n + 3] = 0;
    u64 status = b->load_image(0, self, full, 0, 0, image);
    if (status && *image) b->unload_image(*image);  // loaded, but its signature is not accepted
    return status;
}

// ---- Systems
typedef struct { Handle device; u16 path[96]; char name[44]; u64 size; } Os;
static Os found[24];
static int found_count;
static char names[2049];  // \EFI\AS01\names.txt: "folder=Name" lines, written by the installer or by hand

static u32 append(u16 *to, u32 at, const u16 *from) {
    while (*from) to[at++] = *from++;
    to[at] = 0;
    return at;
}

static int is_folder(const u16 *name, const char *want) {
    while (*want && lower(*name) == *want) name++, want++;
    return !*want && !*name;
}

// The name from names.txt, or the standard one, or the folder name. A second one of the same name gets "#2".
static void set_name(Os *os, const u16 *folder, const char *standard) {
    const u32 room = sizeof os->name - 4;
    u32 n = 0, copies = 1;
    for (const char *line = names; *line && !n;) {
        const u16 *f = folder;
        while (*f && lower((u8)*line) == lower(*f)) line++, f++;
        if (!*f && *line == '=')
            while (*++line >= ' ' && n < room) os->name[n++] = *line;
        while (*line && *line++ != '\n') {}
    }
    if (!n && standard) for (; standard[n]; n++) os->name[n] = standard[n];
    if (!n) {
        for (; folder[n] && n < room; n++) os->name[n] = folder[n] < 0x80 ? (char)folder[n] : '?';
        if (os->name[0] >= 'a' && os->name[0] <= 'z') os->name[0] -= 32;
    }
    for (int i = 0; i < found_count; i++) copies += same(found[i].name, os->name, n) && (!found[i].name[n] || found[i].name[n] == ' ');
    if (copies > 1) os->name[n++] = ' ', os->name[n++] = '#', os->name[n++] = (char)('0' + copies % 10);
    os->name[n] = 0;
}

static int add_file(Handle device, File *root, const u16 *path, const u16 *folder, const char *standard) {
    u64 size = found_count < COUNT(found) ? file_size(root, path) : 0;
    if (!size) return 0;
    Os *os = &found[found_count];
    os->device = device;
    os->size = size;
    append(os->path, 0, path);
    set_name(os, folder, standard);
    found_count++;
    return 1;
}

static void find_in_folders(Handle device, File *root) {
    static u64 info[128];  // EFI_FILE_INFO: attributes at 72, name at 80
    File *dir;
    if (root->open(root, &dir, L"\\EFI", 1, 0)) return;
    for (;;) {
        u64 size = sizeof info - 2;
        const u16 *name = (const u16 *)((u8 *)info + 80);
        u16 path[96];
        u32 length = 0;
        info[127] = 0;
        if (dir->read(dir, &size, info) || !size) break;
        while (length < 61 && name[length]) length++;
        if (!(info[9] & 0x10) || name[0] == '.' || length > 60 || is_folder(name, "boot") || is_folder(name, "as01")) continue;
        u32 at = append(path, append(path, append(path, 0, L"\\EFI\\"), name), L"\\");
        for (int i = 0; i < COUNT(LOADERS); i++) {
            append(path, at, LOADERS[i]);
            if (add_file(device, root, path, name, 0)) break;
        }
    }
    dir->close(dir);
}

// \EFI\BOOT is usually a copy of a system that is already listed, or this program. Show it only when it is not.
static void find_fallback(Handle device, File *root) {
    u64 size = file_size(root, FALLBACK);
    u8 *data = size < 0x800000 ? read_file(root, FALLBACK, size) : 0;
    for (int i = 0; data && size && i < found_count; i++) {
        u8 *other = found[i].device == device && found[i].size == size ? read_file(root, found[i].path, size) : 0;
        if (other && same(data, other, size)) size = 0;
        if (other) sys->boot->free_pool(other);
    }
    for (u64 i = 0; data && i + sizeof MARK <= size; i++)
        if (data[i] == MARK[0] && same(data + i, MARK, sizeof MARK)) size = 0;
    if (data) sys->boot->free_pool(data);
    if (size) add_file(device, root, FALLBACK, L"BOOT", "Other system (EFI\\BOOT)");
}

// Windows first: it is selected until the user picks another system.
static void find_systems(void) {
    Handle *handles;
    u64 count;
    found_count = 0;
    for (u64 i = 0; i < sizeof found; i++) ((volatile u8 *)found)[i] = 0;
    if (sys->boot->locate_handles(2, &VOLUME, 0, &count, &handles)) return;
    for (int pass = 0; pass < 3; pass++)
        for (u64 i = 0; i < count; i++) {
            File *root = open_root(handles[i]);
            if (!root) continue;
            if (pass == 0) add_file(handles[i], root, WINDOWS, L"Microsoft", "Windows");
            if (pass == 1) find_in_folders(handles[i], root);
            if (pass == 2) find_fallback(handles[i], root);
            root->close(root);
        }
    sys->boot->free_pool(handles);
}

static void connect_all(void) {  // fast boot may leave drives unconnected
    Handle *all;
    u64 count;
    if (sys->boot->locate_handles(0, 0, 0, &count, &all)) return;
    for (u64 i = 0; i < count; i++) sys->boot->connect(all[i], 0, 0, 1);
    sys->boot->free_pool(all);
}

static u16 wait_key(void) {
    Key key;
    while (sys->in->read(sys->in, &key)) { probe_step(50); pause_us(50000); }
    return key.character;
}

// ---- The boot menu of the BIOS (F7). The BIOS refuses an unsigned system before this program can help. So "Fix Invalid
// Signature" changes the boot entry of an allowed system: it starts this signed program, and its optional data hold a
// mark and the whole original entry. This program then starts that system without showing the menu.
// Boot#### value: attributes (4), length of the device paths (2), description (UCS-2), device paths, optional data.
#define MARK_SIZE 8
static const char CHANGED[] = "FROGBOOT", ADDED[] = "FROGNEW1";  // ADDED: there was no entry before
static const Loaded *me;
static u8 entry[4096], new_entry[4096 + 512];

static int path_ok(const u8 *path, u64 room) {  // well-formed device path that ends inside room bytes
    for (u64 at = 0; at + 4 <= room; at += get(path + at + 2, 2)) {
        if (path[at] == 0x7f && path[at + 1] == 0xff) return 1;
        if (get(path + at + 2, 2) < 4) return 0;
    }
    return 0;
}

static const u8 *drive_node(const u8 *path) {  // the partition: number, place and GUID, 42 bytes
    for (; path[0] != 0x7f; path += get(path + 2, 2))
        if (path[0] == 4 && path[1] == 1 && get(path + 2, 2) == 42) return path;
    return 0;
}

static const u8 *entry_path(const u8 *value, u64 size) {  // the device path of a Boot#### value, or 0
    for (u64 at = 6; at + 2 <= size; at += 2)
        if (!get(value + at, 2)) return path_ok(value + at + 2, size - at - 2) ? value + at + 2 : 0;
    return 0;
}

// The original entry inside a changed one, and its size; 0 when this is not a changed entry.
static const u8 *original_entry(const u8 *data, u64 size, u64 *rest) {
    if (size <= MARK_SIZE || (!same(data, CHANGED, MARK_SIZE) && !same(data, ADDED, MARK_SIZE))) return 0;
    *rest = size - MARK_SIZE;
    return entry_path(data + MARK_SIZE, *rest) ? data + MARK_SIZE : 0;
}

static int entry_starts(const u8 *path, const Os *os) {
    const u8 *own, *drive = drive_node(path);
    char file[96];
    u32 i = 0;
    if (!drive || sys->boot->handle_protocol(os->device, &PATH, (void **)&own) || !(own = drive_node(own)) || !same(own, drive, 42)) return 0;
    path_text(path, file, sizeof file);
    while (file[i] && lower((u8)file[i]) == lower(os->path[i])) i++;
    return !file[i] && !os->path[i];
}

static void entry_name(u16 *name, u32 n) {
    append(name, 0, L"Boot0000");
    for (int i = 0; i < 4; i++) name[4 + i] = (u16)"0123456789ABCDEF"[n >> (12 - 4 * i) & 15];
}

static u64 read_entry(u32 n) {  // into entry[]; returns the size, 0 when missing
    u16 name[9];
    u64 size = sizeof entry;
    entry_name(name, n);
    return sys->runtime->get_variable(name, &GLOBAL, 0, &size, entry) ? 0 : size;
}

static u64 write_entry(u32 n, const u8 *value, u64 size) {
    u16 name[9];
    entry_name(name, n);
    return sys->runtime->set_variable(name, &GLOBAL, 7, size, value);
}

static u32 read_order(u16 *order, u32 room) {
    u64 size = room * 2;
    return sys->runtime->get_variable(L"BootOrder", &GLOBAL, 0, &size, order) ? 0 : (u32)(size / 2);
}

static u32 path_size(const u8 *path) {
    u32 n = 0;
    while (path[n] != 0x7f || path[n + 1] != 0xff) n += (u32)get(path + n + 2, 2);
    return n + 4;
}

// Make a Boot#### value in new_entry: head and description of old, then path, then mark and old.
static u64 wrap_entry(const u8 *old, u64 size, const u8 *drive, const u8 *file, const char *mark) {
    u64 n = 0, text_end = (u64)(entry_path(old, size) - old);
    const u32 file_size = path_size(file);
    for (; n < text_end; n++) new_entry[n] = old[n];
    new_entry[4] = (u8)(42 + file_size), new_entry[5] = (u8)((42 + file_size) >> 8);
    for (u32 i = 0; i < 42; i++) new_entry[n++] = drive[i];
    for (u32 i = 0; i < file_size; i++) new_entry[n++] = file[i];
    for (u32 i = 0; mark && i < MARK_SIZE; i++) new_entry[n++] = (u8)mark[i];
    for (u64 i = 0; mark && i < size; i++) new_entry[n++] = old[i];
    return n;
}

static void file_node(u8 *node, const u16 *path) {  // a file path node and the end node; path is at most 96 characters
    u32 n = 0;
    for (; path[n]; n++) node[4 + 2 * n] = (u8)path[n], node[5 + 2 * n] = (u8)(path[n] >> 8);
    node[4 + 2 * n] = node[5 + 2 * n] = 0;
    n = 6 + 2 * n;
    node[0] = node[1] = 4, node[2] = (u8)n, node[3] = 0;
    node[n] = 0x7f, node[n + 1] = 0xff, node[n + 2] = 4, node[n + 3] = 0;
}

// Returns how many entries of the BIOS boot menu start this system through this program, or -1.
static int repair_entry(const Os *os) {
    static u8 direct[1024], node[256], os_node[256];
    u16 order[128];
    const u8 *own, *drive, *os_drive;
    char file[96];
    u32 count = read_order(order, COUNT(order) - 1);
    int good = 0;
    path_text(me->path, file, sizeof file);
    for (u32 i = 0; i < sizeof file && file[i]; i++) file[i] = lower((u8)file[i]);
    if (!same(file, "\\efi\\as01\\loader.efi", 21)) return -1;  // started from a USB drive
    file_node(node, L"\\EFI\\AS01\\loader.efi");
    if (sys->boot->handle_protocol(me->device, &PATH, (void **)&own) || !(drive = drive_node(own))) return -1;
    for (u32 i = 0; i < count; i++) {
        u64 size = read_entry(order[i]), rest;
        const u8 *path = size ? entry_path(entry, size) : 0, *old;
        if (!path) continue;
        path += get(entry + 4, 2);
        if (path <= entry + size && (old = original_entry(path, (u64)(entry + size - path), &rest))) {
            good += entry_starts(entry_path(old, rest), os);
            continue;
        }
        if (size > 2048 || !entry_starts(entry_path(entry, size), os)) continue;
        good += !write_entry(order[i], new_entry, wrap_entry(entry, size, drive, node, CHANGED));
    }
    if (good) return good;
    // The BIOS has no entry for this system: add one, last in the order.
    u32 at = 6, free = 0;
    if (sys->boot->handle_protocol(os->device, &PATH, (void **)&own) || !(os_drive = drive_node(own))) return -1;
    file_node(os_node, os->path);
    direct[0] = 1;
    for (const char *c = os->name; *c; c++, at += 2) direct[at] = (u8)*c, direct[at + 1] = 0;
    direct[at] = direct[at + 1] = 0;
    direct[at + 2] = 0x7f, direct[at + 3] = 0xff, direct[at + 4] = 4, direct[at + 5] = 0;  // empty path, replaced below
    u64 size = wrap_entry(direct, at + 6, os_drive, os_node, 0);
    for (u64 i = 0; i < size; i++) direct[i] = new_entry[i];
    while (free < 0x100 && read_entry(free)) free++;
    if (count >= COUNT(order) - 1 || write_entry(free, new_entry, wrap_entry(direct, size, drive, node, ADDED))) return -1;
    order[count++] = (u16)free;
    return sys->runtime->set_variable(L"BootOrder", &GLOBAL, 7, count * 2, order) ? -1 : 1;
}

static int restore_entries(void) {  // undo every repair_entry; returns the number of failures
    u16 order[128];
    u32 count = read_order(order, COUNT(order)), kept = 0;
    int failed = 0;
    for (u32 i = 0; i < count; i++) {
        u64 size = read_entry(order[i]), rest;
        const u8 *path = size ? entry_path(entry, size) : 0, *old = 0;
        if (path && (path += get(entry + 4, 2)) <= entry + size) old = original_entry(path, (u64)(entry + size - path), &rest);
        if (old && same(old - MARK_SIZE, ADDED, MARK_SIZE)) { failed += write_entry(order[i], 0, 0) != 0; continue; }
        if (old) failed += write_entry(order[i], old, rest) != 0;
        order[kept++] = order[i];
    }
    if (kept != count) failed += sys->runtime->set_variable(L"BootOrder", &GLOBAL, 7, kept * 2, order) != 0;
    return failed;
}

static int chosen_in_bios(void) {  // which system this program was started for, or -1
    u64 rest;
    const u8 *old = me->options ? original_entry(me->options, me->options_size, &rest) : 0;
    for (int i = 0; old && i < found_count; i++)
        if (entry_starts(entry_path(old, rest), &found[i])) return i;
    return -1;
}

// ---- The system that the user picked last is selected in the menu next time. Kept as a device path (partition and file),
// because the order and the handles change with the drives that are connected.
#define LAST L"FrogLastSystem"
static const Os *picked;  // picked in the menu and about to start, or 0

static int last_system(void) {  // index in found[]; -1: nothing saved, -2: saved, but not found now
    static u8 path[512];
    u64 size = sizeof path;
    if (sys->runtime->get_variable(LAST, &FROG, 0, &size, path) || !path_ok(path, size)) return -1;
    for (int i = 0; i < found_count; i++) if (entry_starts(path, &found[i])) return i;
    return -2;
}

static void remember(const Os *os) {
    static u8 path[42 + 256];
    const u8 *own, *drive;
    if (os - found == last_system()) return;  // no needless write
    u64 status = sys->boot->handle_protocol(os->device, &PATH, (void **)&own);
    if (!status && (drive = drive_node(own))) {
        for (int i = 0; i < 42; i++) path[i] = drive[i];
        file_node(path + 42, os->path);
        status = sys->runtime->set_variable(LAST, &FROG, 3, 42 + path_size(path + 42), path);
    } else status = 1;
    if (status) SKIP(); else OK();
    print(status ? "This choice could not be saved for the next start\n" : "Saved: this system starts by itself next time\n");
}

// ---- Start a system
static void show_machine(void) {
    static const char *const LABEL[] = {"flag ", ", screen off ", ", standby ", ", low power ",
                                        ", wake ", ", at wake ", " C, flag at wake ", ", highest ", " C, asleep "};
    INFO(); print("Firmware: "); wide(sys->vendor); print(", Secure Boot "); print(secure_boot ? "ON\n" : "off\n");
    INFO(); print("Screen: "); number(W); print("x"); number(H); print(turn ? ", turned for the panel\n" : "\n");
    if (ec_state == EC_PROBING) {
        INFO(); print("EC: asking it whether it is modified ...\n");
        while (!probe_step(50)) pause_us(50000);
    }
    if (ec_state == EC_UNKNOWN) { SKIP(); print("EC: no known AS01 EC answered\n"); return; }
    OK(); print("EC: 0.1B.1, "); print(ec_state == EC_MODDED ? "modified" : "original"); print(", chip ");
    number((u32)ec_read(0x6B)); print(" C, battery "); number((u32)ec_read(0x93)); print(ec_read(0x80) & 1 ? " %, charger in\n" : " %\n");
    int v[9], sum = 0;  // written by uphk.asl
    for (int i = 0; i < 9; i++) sum |= v[i] = ec_read((u8)(FLAG + i));
    if (sum <= 0) return;
    INFO(); print("Last standby: ");
    for (int i = 0; i < 9; i++) { print(LABEL[i]); number((u32)v[i]); }
    print(" s\n");
}

// Linux hangs when it wakes unless this port stays on (gp18.asl). Windows wakes without it, so it never gets the
// table, also not when another system was tried first. Returns 1 when the fix is missing.
#ifndef PORT  // a test build can name another device
#define PORT "GP18"
#endif
static int keep_port_on(int windows) {
    static u64 key;
    static int added;
    AcpiTable *acpi;
    const char *error = 0;
    if (windows) {
        if (added && !sys->boot->locate_protocol(&ACPI_TABLE, 0, (void **)&acpi) && !acpi->uninstall(acpi, key)) added = 0;
        INFO(); print(added ? "SSDT GP18: could not be removed, restart before using Windows\n" : "SSDT GP18: not for Windows, left out\n");
        return added;
    }
    if (!added && !(error = in_dsdt(PORT) ? add_table(AML_gp18, sizeof AML_gp18, &key) : "port not found")) added = 1;
    if (error) SKIP(); else OK();
    print("SSDT GP18: wake from sleep in Linux"); if (error) { print(": "); print(error); } print("\n");
    return error != 0;
}

// Once per power-on; returns the number of skipped fixes. If one system fails to load and the user then picks one of
// the other kind, that one keeps the brightness curve of the first: usable, only less even.
static int apply_patches(int windows) {
    static int done;
    u64 key;
    int skipped = 0;
    if (done++) { INFO(); print("ACPI: already patched\n"); return 0; }
    list_tables();
    // The new table first: adding it may rebuild the XSDT, so patch what is listed afterwards.
    if (ec_state == EC_MODDED) {
        // A patched BIOS (build_bios_acpi.py, "signal") has this method in its DSDT. Never define it twice.
        const char *error = in_dsdt("UPHK") ? "already in this BIOS" : add_table(AML_uphk, sizeof AML_uphk, &key);
        if (error) { SKIP(); skipped++; } else OK();
        print("SSDT UPHK: fan off in sleep, "); number(sizeof AML_uphk); print(" bytes"); if (error) { print(": "); print(error); } print("\n");
    } else { INFO(); print("SSDT UPHK: fan off in sleep needs the modified EC, left out\n"); }
    for (int g = COUNT(GROUPS); g-- > 0;) {
        // The two drivers read the points of the brightness curve differently.
        if (windows ? same(GROUPS[g].name, "backlight-linux", 16) : same(GROUPS[g].name, "backlight", 10)) continue;
        INFO(); print(GROUPS[g].signature); print(" fix \""); print(GROUPS[g].name); print("\"\n");
        const char *error = patch_live(g);
        if (error) { SKIP(); skipped++; print(error); } else { OK(); print("patched, new checksum"); }
        print("\n");
    }
    return skipped;
}

// Pin 32 of the GPIO controller is the interrupt of the touch screen. An AS01 was seen to start with it on (18043B00h).
// Windows never clears a pin that it did not enable itself, so the pin then interrupts without end and Windows stops
// with 0x133 (AGENTS.md 4.9). Bit 12 delivers the interrupt. Bit 11 stayed set after the write; that is harmless,
// the AMD driver masks a pin with bit 12 off and bit 11 on. Windows turns the pin on later.
#ifndef TOUCH_PIN  // a test build can give another address
#define TOUCH_PIN 0xFED81580
#endif
static int touch_pin_off(void) {  // returns 1 if the pin may still be on
    if (ec_state == EC_UNKNOWN) return 0;  // not an AS01
    volatile u32 *reg = (volatile u32 *)TOUCH_PIN;
    u32 old = *reg, now = old;
    if (old == 0xFFFFFFFF) { SKIP(); print("GPIO pin 32, touch screen: no answer\n"); return 1; }
    if (old & 0x1000) { *reg = old & ~0x1800u; now = *reg; }
    if (now & 0x1000) SKIP(); else OK();
    print("GPIO pin 32, touch screen: "); hex(old, 8);
    if (old & 0x1000) { print(", interrupt was on, now "); hex(now, 8); }
    print(now & 0x1000 ? ", STILL ON\n" : ", off\n");
    return (now & 0x1000) != 0;
}

static const char *start(Handle self, Handle device, const u16 *path, const char *options) {
    static u16 wide_options[64];
    Handle image;
    Loaded *loaded;
    INFO(); print("LoadImage "); wide(path); print("\n");
    u64 status = load(self, device, path, &image);
    if (!status) {
        OK(); print(secure_boot ? "Signature accepted by Secure Boot\n" : "Loaded, Secure Boot is off: signature not checked\n");
        if (picked) remember(picked);  // only now: a system that cannot load must not be selected next time
        if (options && !sys->boot->handle_protocol(image, &LOADED, (void **)&loaded)) {
            u32 n = 0;
            for (; options[n]; n++) wide_options[n] = (u8)options[n];
            wide_options[n] = 0;
            loaded->options = wide_options, loaded->options_size = 2 * (n + 1);
        }
        OK(); print("StartImage. See you on the other side.\n");
        pause_us(700000);
        status = sys->boot->start_image(image, 0, 0);
    }
    const char *error = error_text(status);
    FAIL(); print(error); print("\n");
    if (secure_boot && refused_count) print("         Tools, D. Fix Invalid Signature can allow it.\n");
    print("\nPress any key for the menu.\n");
    wait_key();
    return error;
}

// ---- Tools
static const char *flash_ready(Handle device, int kit) {
    const u16 *image = KIT_FILES[kit][3].path;
    Handle *handles;
    u64 count;
    int own = 0;
    // The kit script looks for its drive by file name, so every drive that has this kit must have this version.
    if (sys->boot->locate_handles(2, &VOLUME, 0, &count, &handles)) return "no drive can be read";
    for (u64 i = 0; i < count; i++) {
        File *root = open_root(handles[i]);
        if (!root) continue;
        for (int k = 0; (handles[i] == device || file_size(root, image)) && k < COUNT(KIT_FILES[kit]); k++) {
            const KitFile *want = &KIT_FILES[kit][k];
            u8 *data = read_file(root, want->path, want->size);
            u32 crc = 0;
            if (!data || sys->boot->crc32(data, want->size, &crc) || crc != want->crc)
                return handles[i] == device ? "a file in \\EFI\\AS01\\ecflash is missing or damaged"
                                            : "another drive has a different \\EFI\\AS01\\ecflash, remove it";
            sys->boot->free_pool(data);
            own |= handles[i] == device;
        }
        root->close(root);
    }
    if (!own) return "this drive cannot be read";
    int power = ec_read(0x80), percent = ec_read(0x93);
    if (ec_read(0) != 0 || ec_read(1) != 0x1B || ec_read(2) != 1) return "EC does not answer as version 0.1B.1";
    if (power < 0 || (power & 3) != 3) return "plug in the charger";
    if (percent < 50 || percent > 100) return "charge the battery to 50 % or more";
    if (fan_override() != 0) return "the fan is not in automatic mode";
    return 0;
}

static const char *flash(Handle self, Handle device, int kit) {
    static const char WORD[] = "FLASH";
    Handle image;
    log_open(kit ? "Flash the original vendor EC" : "Flash the modified EC, version 6");
    show_machine();  // also ends the EC probe
    const char *error = flash_ready(device, kit);
    if (!error) {
        OK(); print("All six files of the flash kit are intact\n");
        keep_refused = 0;  // the shell runs anything, so never offer to allow it
        u64 status = load(self, device, KIT_FILES[kit][0].path, &image);
        keep_refused = 1;
        if (status) error = error_text(status);
    }
    if (error) {
        FAIL(); print(error); print("\n         Nothing was written.\n");
        if (secure_boot) print("         EC flash tools are not signed on purpose. Turn Secure Boot off in the BIOS to use them.\n");
        print("\nPress any key for the menu.\n");
        wait_key();
        return error;
    }
    print("\nWARNING: if this fails, the machine may never turn on again.\n"
          "There is no known way to repair the EC from outside.\n"
          "Keep the charger in. Never press the power button while it is writing.\n\n");
    print("Type FLASH to continue. Any other key goes back to the menu.\n");
    for (int i = 0; WORD[i]; i++) {
        u16 c = wait_key();
        char echo[2] = {WORD[i], 0};
        if ((c & ~0x20) != WORD[i]) { sys->boot->unload_image(image); return 0; }
        print(echo);
        show(0, log_y, W, CELL_H);
    }
    print("\nStarting the shell. It reads and compares the EC first.\n");
    sys->boot->watchdog(0, 0, 0, 0);
    sys->out->reset(sys->out, 0);
    sys->out->clear(sys->out);
    sys->boot->start_image(image, 0, 0);
    gop = 0;  // the shell owns the screen: go on in plain text
    print("\nThe shell did not start or has ended. Hold the power button to turn off.\n");
    for (;;) pause_us(1000000);
}

static const char *fix_signature(Handle self) {
    log_open("Fix Invalid Signature");
    if (!secure_boot || !firmware_check) {
        INFO(); print(secure_boot ? "This BIOS has no place to add a check\n" : "Secure Boot is off: no signature is checked, nothing to fix\n");
        print("\nPress any key for the menu.\n");
        wait_key();
        return 0;
    }
    for (int i = 0; i < found_count; i++) {  // load every system once, without starting it
        Handle image;
        u64 status = load(self, found[i].device, found[i].path, &image);
        if (status) FAIL(); else { OK(); sys->boot->unload_image(image); }
        print(found[i].name); print("  "); wide(found[i].path); print(": "); print(status ? error_text(status) : "accepted"); print("\n");
    }
    int changed = 0;
    for (int i = 0; i < refused_count; i++) {
        print("\nRefused: "); print(refused[i].path);
        if (refused[i].system[0]) { print(", when starting "); print(refused[i].system); }
        print("\nSHA-256: ");
        for (int k = 0; k < 32; k++) hex(refused[i].hash[k], 2);
        print("\nIt has no signature that this machine trusts, or it was revoked.\n"
              "Allow it only if you installed or updated this system yourself. After its next update you may have to allow it again.\n"
              "Press Y to allow exactly this file. Any other key: no.\n");
        if (lower(wait_key()) != 'y') { INFO(); print("Still refused\n"); refused[i].system[0] = 0; continue; }
        if (allowed_count == COUNT(allowed)) {  // full: forget the oldest one
            for (u32 k = 0; k < sizeof allowed - 32; k++) allowed[0][k] = allowed[0][k + 32];
            allowed_count--;
        }
        for (int k = 0; k < 32; k++) allowed[allowed_count][k] = refused[i].hash[k];
        allowed_count++, changed++;
        OK(); print("Allowed\n");
    }
    int unsaved = changed && allow_save();
    if (unsaved) { FAIL(); print("The BIOS did not save the list. It is valid until the next restart.\n"); }
    for (int i = 0; i < found_count; i++) {
        Handle image;
        by_user = 0;
        if (load(self, found[i].device, found[i].path, &image)) continue;
        sys->boot->unload_image(image);
        for (int k = 0; k < refused_count; k++) by_user |= same(refused[k].system, found[i].name, sizeof found[i].name);
        if (!by_user) continue;
        int entries = repair_entry(&found[i]);
        if (entries > 0) { OK(); print("BIOS boot menu (F7): \""); print(found[i].name); print("\" now starts through this program\n"); }
        else { FAIL(); print("BIOS boot menu (F7): "); print(found[i].name); print(" was not changed. Install this program on the internal drive and start it from there\n"); }
    }
    refused_count = 0;
    sys->runtime->set_variable(REFUSED, &FROG, 0, 0, 0);
    print("\nFiles allowed by you: "); number((u32)allowed_count); print(allowed_count ? ". Press X to forget them all, any other key to go on.\n" : ". Press any key to go on.\n");
    if (lower(wait_key()) == 'x' && allowed_count) {
        allowed_count = 0;
        if (allow_save() + (u64)restore_entries()) { FAIL(); print("The BIOS did not accept every change.\n"); }
        else { OK(); print("Forgotten. The BIOS boot menu is as it was before.\n"); }
        unsaved = 0;
    }
    if (unsaved) return "The list is valid until the next restart.";
    // Every file that was loaded above changed what the TPM measured: BitLocker would ask for its recovery key.
    INFO(); print("Restarting ...\n");
    pause_us(1500000);
    sys->runtime->reset(0, 0, 0, 0);
    return 0;
}

static const char *const TOOLS[] = {"Memtest", "Flash Original EC", "Flash Modded EC", "Fix Invalid Signature", "Enter UEFI Firmware Settings"};

static const char *open_firmware_settings(void) {  // the standard request that Windows and systemd use too
    u64 supported = 0, wanted = 0, size = 8;
    if (sys->runtime->get_variable(L"OsIndicationsSupported", &GLOBAL, 0, &size, &supported) || !(supported & 1))
        return "This BIOS cannot open its settings on request. Hold Esc or Del at power-on.";
    size = 8;
    if (sys->runtime->get_variable(L"OsIndications", &GLOBAL, 0, &size, &wanted)) wanted = 0;
    wanted |= 1;
    if (sys->runtime->set_variable(L"OsIndications", &GLOBAL, 7, 8, &wanted)) return "The BIOS refused the request. Hold Esc or Del at power-on.";
    sys->runtime->reset(0, 0, 0, 0);
    return 0;
}

static const char *tool(Handle self, Handle device, int n) {
    if (n == 4) return open_firmware_settings();
    if (n == 3) return fix_signature(self);
    if (n) return flash(self, device, n == 1);
    log_open("Memtest86+");
    show_machine();
    return start(self, device, MEMTEST, turn == 1 ? "screen.mode=bios screen.rhs-up" : turn ? "screen.mode=bios screen.lhs-up" : "screen.mode=bios");
}

// ---- Menu
#define TIMEOUT 5  // seconds
static int menu(const char *message, int *ticks) {  // ticks: 50 ms steps until the selected system starts by itself, -1: never
    static int at = -1;
    static const char *const EC_NAME[] = {"Frog's OS Loader For AS01 (Unknown EC)", "Frog's OS Loader For AS01 (Original EC)",
                                          "Frog's OS Loader For AS01 (Modded EC)", "Frog's OS Loader For AS01 (Checking EC...)"};
    const u32 line = CELL_H + 4, left = 48, footer = H - 2 * line - 12;
    int rows = (int)((H - 40) / line) - 10, first = 0, drawn = 0;  // rows for systems: the rest is title, tools and footer
    Key key;
    if (rows < 1) rows = 1;
    for (int redraw = 1;;) {
        if (redraw) {
            if (at < 0) at = last_system();
            if (at < 0) at = 0;
            u32 y = 20;
            fill(0, 0, W, H, BLACK);
            text(left, y, EC_NAME[ec_state], 0);
            y += line + line / 2;
            if (at < found_count && at < first) first = at;
            if (at < found_count && at >= first + rows) first = at - rows + 1;
            for (int i = first; i < found_count + COUNT(TOOLS); i++) {
                if (i >= first + rows && i < found_count) i = found_count;
                if (i == found_count) {
                    if (!found_count) { text(left, y, "No system was found.", 0); y += line; }
                    y += line / 2;
                    text(left, y, "Tools:", 0);
                    y += line;
                }
                int is_tool = i >= found_count, n = is_tool ? i - found_count : i + 1;
                                char label[5] = {' ', ' ', '.', ' ', 0};
                if (is_tool) label[1] = (char)('A' + n);
                else { label[1] = (char)('0' + n % 10); if (n > 9) label[0] = (char)('0' + n / 10); }
                fill(0, y - 2, W, line, i == at ? WHITE : BLACK);
                text(text(left, y, label, i == at), y, is_tool ? TOOLS[n] : found[i].name, i == at);
                y += line;
            }
            if (message) text(left, footer, message, 0);
            text(left, H - CELL_H - 12, "Up/Down  Enter  Tab: tools  R: search all drives again", 0);
            redraw = 0;
            if (*ticks >= 0) {
                char wait[] = "Starts by itself in 0 s. Any key stops this.";
                wait[20] = (char)('0' + (*ticks + 19) / 20);
                text(left, footer, wait, 0);
            }
            show(0, 0, W, H);
            if (!gop && !drawn++) print(message ? message : *ticks >= 0 ? "No graphics. The system of last time starts in 5 seconds. Any key stops this.\n"
                                                                        : "No graphics. Enter starts the system of last time, or the first one.\n");
        }
        if (!*ticks) return at;
        redraw = probe_step(50);
        pause_us(50000);
        if (sys->in->read(sys->in, &key)) {
            if (*ticks > 0 && --*ticks % 20 == 0) redraw = 1;
            continue;
        }
        *ticks = -1;  // any key, before it is handled: only the system of last time can start by itself, never a tool
        redraw = 1;
        int c = lower(key.character), count = found_count + COUNT(TOOLS);
        if (c == '\r') return at;
        if (c == '\t') at = at < found_count ? found_count : 0;
        else if (c >= '1' && c <= '9' && c - '1' < found_count) return at = c - '1';
        else if (c >= 'a' && c < 'a' + COUNT(TOOLS)) return at = found_count + c - 'a';
        else if (c == 'r') { connect_all(); find_systems(); at = -1; }
        if (key.scan == 1) at = (at + count - 1) % count;
        if (key.scan == 2) at = (at + 1) % count;
    }
}

u64 efi_main(Handle self, System *system) {
    Key key;
    const char *message = 0;
    sys = system;
    sys->boot->watchdog(0, 0, 0, 0);  // no firmware reset while waiting here or flashing
    if (sys->boot->handle_protocol(self, &LOADED, (void **)&me)) return 1;
    secure_boot = variable(L"SecureBoot", &GLOBAL) == 1;
    screen_init();
    allow_init();
    probe_start();
    File *root = open_root(me->device);
    if (root) {
        u64 size = file_size(root, NAMES);
        u8 *data = size < sizeof names ? read_file(root, NAMES, size) : 0;
        for (u64 i = 0; data && i < size; i++) names[i] = (char)data[i];
        root->close(root);
    }
    find_systems();
    if (!found_count || last_system() == -2) { connect_all(); find_systems(); }
    // Drop the Enter that picked this program in the firmware boot menu.
    sys->in->reset(sys->in, 0);
    pause_us(200000);
    while (!sys->in->read(sys->in, &key)) {}
    int ticks = last_system() >= 0 ? TIMEOUT * 20 : -1;  // nothing saved, or its drive is missing: wait for the user
    for (int direct = chosen_in_bios();; direct = -1) {
        int pick = direct >= 0 ? direct : menu(message, &ticks);
        ticks = -1;  // once per power-on: a system that fails must not start again and again
        if (pick >= found_count) { message = tool(self, me->device, pick - found_count); continue; }
        const Os *os = &found[pick];
        log_open("Booting");
        text(24 + 8 * CELL_W, 16, os->name, 0);
        show(0, 0, W, LOG_TOP);
        show_machine();
        // First the new table: adding one may rebuild the list of tables.
        int windows = same(os->path, WINDOWS, sizeof WINDOWS);
        int skipped = keep_port_on(windows);
        if (skipped + apply_patches(windows)) pause_us(3000000);
        if (touch_pin_off()) pause_us(3000000);
        starting = os->name;
        picked = direct < 0 ? os : 0;
        message = start(self, os->device, os->path, 0);
        starting = 0, picked = 0;
    }
}
#endif
