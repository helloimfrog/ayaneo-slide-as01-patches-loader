// AS01 ACPI fixer: choose a patch level, patch the live ACPI tables in RAM, start Windows.
// Writes no file, UEFI variable or flash. Reads 9 bytes of EC RAM.
// EC writes: item F and the stuck fan check use the fan override and fan PWM, nothing else.
// Levels D and E add a table that Windows runs at standby (uphk.asl).
// Items 1 and 2 start the vendor flash tool from \\ecflash. This program never flashes by itself.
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
                if (write) for (u32 k = 0; k < p->size; k++) t[at + k] = p->new[k];
                at += p->size - 1;
            }
            if (!write && found != p->count) return 0;
        }
    t[9] -= sum(t, n);
    return 1;
}

static u8 in8(u16 port);
static void out8(u16 port, u8 v);
static void interrupts(int on);
static void pause_us(u64 us);
static void print(const char *s);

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

static void number(u32 v) {
    char s[11];
    int i = 10;
    s[i] = 0;
    do s[--i] = '0' + v % 10; while (v /= 10);
    print(s + i);
}

// The fan override (XDATA 91C8, host D1C8) or the fan PWM (1804). No other address is reachable.
// value < 0 reads. Same port sequence as the ayaneo-platform Linux driver.
enum { OVERRIDE, PWM };
static int fan_io(int what, int value) {
    u16 address = what == PWM ? 0x1804 : 0xD1C8;
    const u8 setup[] = {0x2e, 0x11, 0x2f, (u8)(address >> 8), 0x2e, 0x10, 0x2f, (u8)address, 0x2e, 0x12, 0x2f};
    interrupts(0);
    for (int i = 0; i < COUNT(setup); i++) out8(i & 1 ? 0x4f : 0x4e, setup[i]);
    if (value >= 0) out8(0x4f, (u8)value);
    else value = in8(0x4f);
    interrupts(1);
    return value;
}

static int fan_restore(int pwm) {
    for (int i = 0; i < 5; i++) {
        fan_io(PWM, pwm);
        fan_io(OVERRIDE, 0);
        if (fan_io(OVERRIDE, -1) == 0 && fan_io(PWM, -1) != 0) return 1;
        pause_us(100000);
    }
    return 0;
}

// After a crash in standby the fan can still be off. Returns 1 when it was, -1 when it still is.
static int recover(void) {
    if (ec_read(0xB0) == 0x5A) ec_write(0xB0, 0);  // standby flag for the modified EC
    if (fan_io(OVERRIDE, -1) != 0xA5) return 0;
    return fan_restore(0x4D) ? 1 : -1;
}

// Does the fan stop at PWM 0? Writes only after both registers read back as the stock
// EC code would leave them: override 0, PWM 4Dh (cool) or 80h (ACPI mode off).
static const char *fan_test(void) {
    const char *result = "DONE";
    int t = ec_read(0x6B), flag = fan_io(OVERRIDE, -1), pwm = 0;
    if (t <= 0) return "SKIPPED, no temperature";
    if (flag == 0xA5) {
        print("Manual fan mode was on, returning to automatic.\n");
        fan_io(OVERRIDE, 0);
    }
    for (int i = 0; i < 15; i++) {  // the EC updates the PWM only every few seconds
        flag = fan_io(OVERRIDE, -1);
        pwm = fan_io(PWM, -1);
        if (flag == 0 && (pwm == 0x4D || pwm == 0x80)) break;
        pause_us(1000000);
    }
    t = ec_read(0x6B);
    print("Temperature "); number((u32)(t < 0 ? 0 : t)); print(" C, override "); number((u32)flag);
    print(", PWM "); number((u32)pwm); print("\n");
    if (t <= 0 || t > 50) return "SKIPPED, too warm or no temperature";
    if (flag != 0 || (pwm != 0x4D && pwm != 0x80)) return "SKIPPED, unexpected fan values";
    fan_io(OVERRIDE, 0xA5);
    pause_us(100000);
    if (fan_io(OVERRIDE, -1) != 0xA5) result = "FAILED, override not accepted";
    else {
        fan_io(PWM, 0);
        print("\nFAN SET TO 0. LISTEN NOW: ");
        for (int i = 10; i > 0; i--) {
            number((u32)i); print(" ");
            pause_us(1000000);
            t = ec_read(0x6B);
            if (t <= 0 || t >= 60) { result = "STOPPED EARLY, temperature"; break; }
            if (fan_io(PWM, -1) != 0) { result = "NOT VALID, fan value changed"; break; }
        }
        print("\n");
    }
    return fan_restore(pwm) ? result : "FAILED, FAN IS NOT BACK TO AUTOMATIC. Press F again";
}

#ifdef HOST_TEST  // acpifix-test IN OUT GROUP, compared with patch_acpi.py
#include <stdio.h>
#include <stdlib.h>
// "fan TEMP FLAG PWM MODE": fan_test against a simulated EC. Prints every EC write.
// MODE 0 normal, 1 heats up, 2 ignores the override, 3 ports closed, 4 EC silent, 5 runs recover().
static int temp, flag, pwm, mode, reg, step, address, data = -1, command;
static u64 now;
static u8 in8(u16 port) {
    if (port == 0x66) return mode == 4 ? 0xff : data >= 0;
    if (port == 0x62) { int v = data; data = -1; return (u8)v; }
    if (mode == 3) return 0xff;
    return (u8)(address == 0x1804 ? pwm : address == 0xD1C8 ? flag : 0xff);
}
static void out8(u16 port, u8 v) {
    if (port == 0x66) command = v;
    else if (port == 0x62) data = command == 0x80 && v == 0x6B ? temp : 0;
    else if (port == 0x4e) reg = v;
    else if (reg == 0x2e) step = v;
    else if (step == 0x11) address = (address & 0xff) | v << 8;
    else if (step == 0x10) address = (address & 0xff00) | v;
    else {
        printf("W %04X %02X\n", address, v);
        if (mode != 3) { if (address == 0x1804) pwm = v; else if (address == 0xD1C8) flag = v; }
    }
}
static void interrupts(int on) { (void)on; }
static void pause_us(u64 us) {
    u64 second = now / 1000000;
    now += us;
    if (now / 1000000 == second) return;
    if (mode == 1 && pwm == 0) temp += 6;
    if (flag != 0xA5 || mode == 2) pwm = temp <= 50 ? 0x4D : temp < 70 ? (u8)(9 * temp + 0x8B) : 0xff;
}
static void print(const char *s) { (void)s; }
int main(int argc, char **argv) {
    static u8 t[0x100000];
    if (argc == 6) {
        temp = atoi(argv[2]), flag = atoi(argv[3]), pwm = atoi(argv[4]), mode = atoi(argv[5]);
        if (mode == 5) { int first = recover(); printf("RECOVER %d %d\nEND %d %d\n", first, recover(), flag, pwm); return 0; }
        const char *result = fan_test();
        printf("%s\nEND %d %d\n", result, flag, pwm);
        return 0;
    }
    FILE *f = argc == 4 ? fopen(argv[1], "rb") : 0;
    if (!f) return 2;
    size_t n = fread(t, 1, sizeof t, f);
    fclose(f);
    if (n < 36 || get(t + 4, 4) != n || !patch_table(t, atoi(argv[3]))) return 1;
    f = fopen(argv[2], "wb");
    return !f || fwrite(t, 1, n, f) != n || fclose(f);
}
#else

#include "uphk.h"
typedef struct { const u16 *path; u32 size, crc; } KitFile;
#include "ecflash.h"

typedef void *Handle;
typedef struct { u32 a; u16 b, c; u8 d[8]; } Guid;
typedef struct Text {
    void *reset;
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
    void *unused1[10];
    u64 (*handle_protocol)(Handle, const Guid *, void **);
    void *unused2[5];
    u64 (*load_image)(u8, Handle, void *, void *, u64, Handle *);
    u64 (*start_image)(Handle, u64 *, u16 **);
    void *unused3[4];
    u64 (*stall)(u64);
    u64 (*watchdog)(u64, u64, u64, const u16 *);
    u64 (*connect)(Handle, Handle *, void *, u8);
    void *unused5[5];
    u64 (*locate_handles)(int, const Guid *, void *, u64 *, Handle **);
    u64 (*locate_protocol)(const Guid *, void *, void **);
    void *unused6[2];
    u64 (*crc32)(const void *, u64, u32 *);
} Boot;
typedef struct AcpiTable { u64 (*install)(struct AcpiTable *, const void *, u64, u64 *); } AcpiTable;
typedef struct { Guid guid; const u8 *table; } Config;
typedef struct {
    u8 header[24];
    u16 *vendor;
    u32 revision;
    Handle in_handle; Input *in;
    Handle out_handle; Text *out;
    Handle err_handle; void *err;
    void *runtime;
    Boot *boot;
    u64 config_count;
    Config *config;
} System;
typedef struct { u32 revision; Handle parent; System *system; Handle device; } Loaded;
typedef struct File {
    u64 revision;
    u64 (*open)(struct File *, struct File **, const u16 *, u64, u64);
    u64 (*close)(struct File *);
    void *remove;
    u64 (*read)(struct File *, u64 *, void *);
} File;
typedef struct Volume { u64 revision; u64 (*open)(struct Volume *, File **); } Volume;
_Static_assert(__builtin_offsetof(Boot, locate_handles) == 24 + 36 * 8, "boot services layout");
_Static_assert(__builtin_offsetof(Boot, watchdog) == 24 + 29 * 8, "boot services layout");
_Static_assert(__builtin_offsetof(Boot, crc32) == 24 + 40 * 8, "boot services layout");
_Static_assert(__builtin_offsetof(System, config) == 112, "system table layout");

static const Guid ACPI2 = {0x8868e871, 0xe4f1, 0x11d3, {0xbc, 0x22, 0, 0x80, 0xc7, 0x3c, 0x88, 0x81}};
static const Guid ACPI_TABLE = {0xffe06bdd, 0x6107, 0x46a6, {0x7b, 0xb2, 0x5a, 0x9c, 0x7e, 0xc5, 0x27, 0x5c}};
static const Guid LOADED = {0x5b1b31a1, 0x9562, 0x11d2, {0x8e, 0x3f, 0, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static const Guid VOLUME = {0x964e5b22, 0x6459, 0x11d2, {0x8e, 0x39, 0, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static const Guid PATH = {0x09576e91, 0x6d3f, 0x11d2, {0x8e, 0x39, 0, 0xa0, 0xc9, 0x69, 0x72, 0x3b}};
static const u16 WINDOWS[] = L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi";
static const u16 FALLBACK[] = L"\\EFI\\BOOT\\BOOTX64.EFI";
// Looked for in every \EFI folder; the first one found in a folder counts.
static const u16 *const LOADERS[] = {
    L"shimx64.efi", L"steamcl.efi", L"systemd-bootx64.efi", L"grubx64.efi", L"refind_x64.efi", L"limine_x64.efi", L"limine.efi",
};
static System *sys;

static void print(const char *s) {
    u16 c[2] = {0, 0};
    for (; *s; s++) {
        if (*s == '\n') sys->out->print(sys->out, L"\r");
        c[0] = (u8)*s;
        sys->out->print(sys->out, c);
    }
}

static const u8 *find_xsdt(void) {
    const u8 *rsdp = 0, *xsdt;
    for (u64 i = 0; i < sys->config_count; i++)
        if (same(&sys->config[i].guid, &ACPI2, sizeof ACPI2)) rsdp = sys->config[i].table;
    if (!rsdp || !same(rsdp, "RSD PTR ", 8) || rsdp[15] < 2) return 0;
    xsdt = (const u8 *)get(rsdp + 24, 8);
    return xsdt && same(xsdt, "XSDT", 4) && valid(xsdt) ? xsdt : 0;
}

static const char *patch_live(int group) {
    const u8 *xsdt = find_xsdt(), *fadt = 0;
    u8 *target = 0;
    int targets = 0;
    if (!xsdt) return "SKIPPED, bad XSDT";
    for (u32 at = 36; at + 8 <= get(xsdt + 4, 4); at += 8) {
        u8 *t = (u8 *)get(xsdt + at, 8);
        if (!t) continue;
        if (same(t, "FACP", 4)) fadt = t;
        else if (is_target(t, group)) target = t, targets++;
    }
    if (!fadt || get(fadt + 4, 4) < 148) return "SKIPPED, bad FADT";
    if (same(GROUPS[group].signature, "DSDT", 4)) {
        u64 low = get(fadt + 40, 4), high = get(fadt + 140, 8);
        if (low && high && low != high) return "SKIPPED, two DSDTs";
        target = (u8 *)(high ? high : low);
        targets = target != 0;
    }
    if (targets != 1) return "SKIPPED, table not found";
    // The button fix would double every press in S3 mode (fixed power button).
    if (same(GROUPS[group].name, "button", 6) && (get(fadt + 112, 4) & 0x200010) != 0x200010)
        return "SKIPPED, Modern Standby is off";
    return patch_table(target, group) ? 0 : "SKIPPED, table does not match";
}

// Let the firmware add a standby table, then check that it is really listed.
static const char *add_table(const u8 *aml, u32 size) {
    AcpiTable *acpi;
    const u8 *xsdt;
    u64 key;
    // A patched BIOS (build_bios_acpi.py, "signal") has this method in its DSDT. Never define it twice.
    if (!(xsdt = find_xsdt())) return "SKIPPED, bad XSDT";
    for (u32 at = 36; at + 8 <= get(xsdt + 4, 4); at += 8) {
        const u8 *t = (const u8 *)get(xsdt + at, 8);
        if (!t || !same(t, "FACP", 4)) continue;
        t = (const u8 *)(get(t + 4, 4) >= 148 && get(t + 140, 8) ? get(t + 140, 8) : get(t + 40, 4));
        for (u32 i = 36; t && i + 4 <= get(t + 4, 4); i++)
            if (same(t + i, "UPHK", 4)) return "SKIPPED, already in this BIOS";
    }
    if (sys->boot->locate_protocol(&ACPI_TABLE, 0, (void **)&acpi)) return "SKIPPED, no ACPI table service";
    if (acpi->install(acpi, aml, size, &key)) return "SKIPPED, table refused";
    if (!(xsdt = find_xsdt())) return "FAILED, bad XSDT";
    for (u32 at = 36; at + 8 <= get(xsdt + 4, 4); at += 8) {
        const u8 *t = (const u8 *)get(xsdt + at, 8);
        if (t && same(t, aml, size)) return 0;
    }
    return "FAILED, table not listed";
}

static void interrupts(int on) { if (on) __asm__ volatile("sti"); else __asm__ volatile("cli"); }
static void pause_us(u64 us) { sys->boot->stall(us); }
static u8 in8(u16 port) { u8 v; __asm__ volatile("inb %1, %0" : "=a"(v) : "Nd"(port)); return v; }
static void out8(u16 port, u8 v) { __asm__ volatile("outb %0, %1" : : "a"(v), "Nd"(port)); }

static void show_last_standby(void) {  // written by uphk.asl
    static const char *const LABEL[] = {"Last standby: flag ", ", screen off ", ", standby ", ", low power ",
                                        ", wake ", "\n  at wake ", " C, flag at wake "};
    int v[9];
    for (int i = 0; i < 9; i++)
        if ((v[i] = ec_read((u8)(0xB0 + i))) < 0) { print("Last standby: EC did not answer\n"); return; }
    for (int i = 0; i < 7; i++) { print(LABEL[i]); number((u32)v[i]); }
    print(", highest "); number((u32)v[7]); print(" C, asleep "); number((u32)v[8]); print(v[8] == 255 ? " s or more\n" : " s\n");
}

static Volume *volume_of(Handle device) {
    Volume *volume;
    return sys->boot->handle_protocol(device, &VOLUME, (void **)&volume) ? 0 : volume;
}

// Start a file by its full device path. Returns only if it could not start or has ended.
static u64 start_file(Handle self, Handle device, const u16 *name) {
    Boot *b = sys->boot;
    Handle image;
    Volume *volume = volume_of(device);
    File *root, *file;
    u8 *path, *full;
    u32 n = 0, size = 2;
    if (!volume || volume->open(volume, &root)) return 1;
    u64 missing = root->open(root, &file, name, 1, 0);
    if (!missing) file->close(file);
    root->close(root);
    if (missing || b->handle_protocol(device, &PATH, (void **)&path)) return 1;
    for (const u16 *c = name; *c; c++) size += 2;
    while (path[n] != 0x7f && get(path + n + 2, 2) >= 4) n += (u32)get(path + n + 2, 2);
    if (path[n] != 0x7f || b->allocate_pool(2, n + 8 + size, (void **)&full)) return 1;
    for (u32 k = 0; k < n; k++) full[k] = path[k];
    full[n] = full[n + 1] = 4;  // media, file path
    full[n + 2] = (u8)(4 + size);
    full[n + 3] = 0;
    for (u32 k = 0; k < size; k++) full[n + 4 + k] = ((const u8 *)name)[k];
    n += 4 + size;
    full[n] = 0x7f, full[n + 1] = 0xff, full[n + 2] = 4, full[n + 3] = 0;
    if (b->load_image(0, self, full, 0, 0, &image)) return 1;
    return b->start_image(image, 0, 0);
}

typedef struct { Handle device; u16 path[96]; } Os;
static Os found[9];
static int found_count;

static u32 append(u16 *to, u32 at, const u16 *from) {
    while (*from) to[at++] = *from++;
    to[at] = 0;
    return at;
}

static int found_file(Handle device, File *root, const u16 *path) {
    File *file;
    if (found_count == COUNT(found) || root->open(root, &file, path, 1, 0)) return 0;
    file->close(file);
    found[found_count].device = device;
    append(found[found_count++].path, 0, path);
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
        if (!(info[9] & 0x10) || name[0] == '.' || length > 60) continue;
        // The BOOT folder is only a copy, and its shim may restart the machine, which would undo the patches.
        if (length == 4 && (name[0] | 32) == 'b' && (name[1] | 32) == 'o' && (name[2] | 32) == 'o' && (name[3] | 32) == 't') continue;
        u32 at = append(path, append(path, append(path, 0, L"\\EFI\\"), name), L"\\");
        for (int i = 0; i < COUNT(LOADERS); i++) {
            append(path, at, LOADERS[i]);
            if (found_file(device, root, path)) break;
        }
    }
    dir->close(dir);
}

// Windows first, so that it stays the default. The fallback path only when nothing else exists.
static void find_systems(Handle own_device) {
    Handle *handles;
    u64 count;
    found_count = 0;
    if (sys->boot->locate_handles(2, &VOLUME, 0, &count, &handles)) return;
    for (int pass = 0; pass < 3; pass++) {
        if (pass == 2 && found_count) return;
        for (u64 i = 0; i < count; i++) {
            Volume *volume = handles[i] == own_device ? 0 : volume_of(handles[i]);
            File *root;
            if (!volume || volume->open(volume, &root)) continue;
            if (pass == 1) find_in_folders(handles[i], root);
            else found_file(handles[i], root, pass ? FALLBACK : WINDOWS);
            root->close(root);
        }
    }
}

static int choose_system(int ticks) {
    int at = 0;
    Key key;
    print("\nStart which system?\n");
    for (int i = 0; i < found_count; i++) {
        print("  "); number((u32)i + 1); print("  "); sys->out->print(sys->out, found[i].path); print("\n");
    }
    print("Press a number, or use Up/Down and Enter.\n");
    for (int draw = 1;;) {
        if (draw || (ticks > 0 && ticks % 20 == 0)) {
            print("\rSelected: "); number((u32)at + 1);
            if (ticks > 0) { print(", starts in "); number((u32)ticks / 20); print(" s "); } else print("                 ");
            draw = 0;
        }
        if (ticks > 0 && !--ticks) return at;
        sys->boot->stall(50000);
        if (sys->in->read(sys->in, &key)) continue;
        ticks = 0;
        draw = 1;
        if (key.character > '0' && key.character <= '0' + found_count) return key.character - '1';
        if (key.character == '\r') return at;
        if (key.scan == 1 && at > 0) at--;
        if (key.scan == 2 && at < found_count - 1) at++;
    }
}

static int file_ok(File *root, const KitFile *want) {
    File *file;
    u8 *data;
    u64 n = want->size + 1;  // one more, to notice a longer file
    u32 crc = 0;
    if (root->open(root, &file, want->path, 1, 0)) return 0;
    if (sys->boot->allocate_pool(2, n, (void **)&data)) return 0;
    u64 error = file->read(file, &n, data);
    file->close(file);
    return !error && n == want->size && !sys->boot->crc32(data, n, &crc) && crc == want->crc;
}

static const char *flash_ready(Handle device, int kit) {
    Volume *volume = volume_of(device);
    File *root;
    if (!volume || volume->open(volume, &root)) return "USB drive cannot be read";
    for (int i = 0; i < COUNT(KIT_FILES[kit]); i++)
        if (!file_ok(root, &KIT_FILES[kit][i])) return "a file in \\ecflash is missing or damaged";
#ifndef CHAIN_TEST  // emulator only: no EC there
    int power = ec_read(0x80), percent = ec_read(0x93), t = ec_read(0x6B);
    if (ec_read(0) != 0 || ec_read(1) != 0x1B || ec_read(2) != 1) return "EC does not answer as version 0.1B.1";
    print("Charger/battery bits "); number((u32)power & 3); print(", battery "); number((u32)percent);
    print(" %, "); number((u32)(t < 0 ? 0 : t)); print(" C\n");
    if (power < 0 || (power & 3) != 3) return "plug in the charger";
    if (percent < 50 || percent > 100) return "charge the battery to 50 % or more";
    if (fan_io(OVERRIDE, -1) != 0) return "the fan is not in automatic mode";
#endif
    return 0;
}

static u16 wait_key(void) {
    Key key;
    while (sys->in->read(sys->in, &key)) sys->boot->stall(50000);
    return key.character;
}

// Returns only when nothing was started.
static void flash(Handle self, Handle device, int kit) {
    static const char WORD[] = "FLASH";
    sys->out->clear(sys->out);
    print(kit ? "WRITE THE ORIGINAL VENDOR EC\n\n" : "WRITE THE MODIFIED EC version 6 (fan off in sleep, on only from 90 C; low battery fan fix)\n\n");
    const char *error = flash_ready(device, kit);
    if (error) {
        print("STOP, nothing was written: "); print(error); print("\n\nPress any key for the menu.\n");
        wait_key();
        return;
    }
    print("WARNING: if this fails, the machine may never turn on again.\n"
          "There is no known way to repair the EC from outside.\n"
          "Keep the charger in. Never press the power button while it is writing.\n\n"
          "Type FLASH to continue. Any other key goes back to the menu.\n");
    for (int i = 0; WORD[i]; i++) {
        u16 c = wait_key();
        char echo[2] = {WORD[i], 0};
        if ((c & ~0x20) != WORD[i]) return;
        print(echo);
    }
    print("\nStarting the shell. It reads and compares the EC first.\n");
    sys->boot->watchdog(0, 0, 0, 0);
    start_file(self, device, KIT_FILES[kit][0].path);
    print("\nThe shell did not start or has ended. Hold the power button to turn off.\n");
    for (;;) sys->boot->stall(1000000);
}

// Levels are cumulative: level N applies the first N groups. D and E add one standby table each.
static const char *const MENU[] = {
    "0  No patch", "A  Battery/charger", "B  A + touchscreen", "C  B + power button", "D  C + fan off in sleep, original EC, Windows only",
    "E  C + fan off in sleep, only with the modified EC",
};
#define DEFAULT_LEVEL 2  // Safe unattended: covers an enabled touchscreen, idle if it is disabled.
#define TIMEOUT 10       // seconds

static int choose(Handle self, Handle device) {
    int level = DEFAULT_LEVEL, draw = 1, ticks = TIMEOUT * 20, stuck = recover();
    Key key;
    // Drop the Enter that picked the USB drive in the firmware boot menu.
    sys->in->reset(sys->in, 0);
    sys->boot->stall(300000);
    while (!sys->in->read(sys->in, &key)) {}
    for (;;) {
        if (draw) {
            sys->out->clear(sys->out);
            print("AS01 acpifix - saves nothing, except items 1 and 2\n\n");
            for (int i = 0; i < COUNT(MENU); i++) {
                print(i == level ? " > " : "   "); print(MENU[i]); print("\n");
            }
            print("\n   F  Fan stop test, 10 seconds\n   1  Flash the modified EC\n   2  Flash the original vendor EC\n");
            print("\nPress a letter, or use Up/Down and Enter.\n\n");
            show_last_standby();
            if (stuck) print(stuck > 0 ? "The fan was in manual mode (AYASpace?). It is automatic again.\n"
                                       : "WARNING: THE FAN IS STUCK. Do not use the machine. Press F.\n");
            draw = 0;
        }
        if (ticks > 0 && ticks % 20 == 0) {
            char left[] = {'\r', '0' + ticks / 200, '0' + ticks / 20 % 10, 0};
            print(left); print(" s until the marked choice starts ");
        }
        if (ticks > 0 && !--ticks) return level;
        sys->boot->stall(50000);
        if (sys->in->read(sys->in, &key)) continue;
        ticks = 0;  // any key stops the countdown
        draw = 1;
        u16 c = key.character | 0x20;
        if (key.character == '0') return 0;
        if (c >= 'a' && c <= 'e') return c - 'a' + 1;
        if (key.character == '1' || key.character == '2') { flash(self, device, key.character - '1'); continue; }
        if (c == 'f') {
            sys->out->clear(sys->out);
            print("Fan stop test\n\n");
            const char *result = fan_test();
            print("\nRESULT: "); print(result); print("\n\nPress any key for the menu.\n");
            while (!sys->in->read(sys->in, &key)) {}
            wait_key();
            stuck = recover();
            continue;
        }
        if (key.character == '\r') return level;
        if (key.scan == 1 && level > 0) level--;
        if (key.scan == 2 && level < COUNT(MENU) - 1) level++;
    }
}

u64 efi_main(Handle self, System *system) {
    Loaded *loaded;
    Handle *all;
    u64 count, skipped = 0;
    sys = system;
    sys->boot->watchdog(0, 0, 0, 0);  // no firmware reset while waiting here or flashing
    if (sys->boot->handle_protocol(self, &LOADED, (void **)&loaded)) return 1;
    int level = choose(self, loaded->device);
    print("\n\nSelected: "); print(MENU[level]); print("\n");
    // Highest first: adding the table may rebuild the XSDT, so patch what is listed afterwards.
    for (int g = level > COUNT(GROUPS) ? COUNT(GROUPS) + 1 : level; g-- > 0;) {
        int table = g == COUNT(GROUPS);
        const char *error = !table ? patch_live(g) : level == COUNT(GROUPS) + 1 ? add_table(AML_direct, sizeof AML_direct)
                                                                               : add_table(AML_signal, sizeof AML_signal);
        print("  "); print(table ? "fan in sleep" : GROUPS[g].name); print(": "); print(error ? error : "OK"); print("\n");
        skipped |= error != 0;
    }
    sys->boot->stall(skipped ? 10000000 : 2000000);
    find_systems(loaded->device);
    // Fast boot may leave the internal drive unconnected.
    if (!found_count && !sys->boot->locate_handles(0, 0, 0, &count, &all)) {
        for (u64 i = 0; i < count; i++) sys->boot->connect(all[i], 0, 0, 1);
        find_systems(loaded->device);
    }
    // One system starts without a question. Ask when there are more, or after one has failed.
    for (int failed = 0; found_count; failed = 1) {
        const Os *os = &found[found_count > 1 || failed ? choose_system(failed ? 0 : TIMEOUT * 20) : 0];
        print("\nStarting "); sys->out->print(sys->out, os->path); print("\n");
        start_file(self, os->device, os->path);
        print("It did not start.\n");
    }
    print("No system to start was found. Remove the USB drive and restart.\n");
    sys->boot->stall(10000000);
    return 1ull << 63 | 14;  // EFI_NOT_FOUND
}
#endif
