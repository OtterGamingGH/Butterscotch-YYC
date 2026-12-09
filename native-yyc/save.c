#include "yyc_values.h"
#include <psp2/io/fcntl.h>
#include <psp2/io/stat.h>
#include <psp2/kernel/processmgr.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#define SONIC_SAVE_DIRECTORY "ux0:data/SonicSaves"
enum { SAVE_PATH_CAPACITY = 256 };

extern void room_report(const char *);
extern void unexpected_call(void);
extern Slot *save_file_name(void *, void *, Slot *, int, Slot **);
extern const char save_prefix_text[], save_suffix_text[];
Slot save_prefix, save_suffix;

// Save names from the original runner are single components, such as save1.ini.
// Keep asset lookup separate from the writable save directory.
int yyc_save_path(char *path, size_t capacity, const char *name) {
    if (!name || !*name || !strcmp(name, ".") || !strcmp(name, "..") ||
        strpbrk(name, "/\\:")) return 0;
    for (const unsigned char *c = (const unsigned char *)name; *c; ++c)
        if (*c < 32 || *c == 127) return 0;
    int length = snprintf(path, capacity, "%s/%s", SONIC_SAVE_DIRECTORY, name);
    return length > 0 && (size_t)length < capacity;
}

static int ensure_save_directory(void) {
    SceIoStat info;
    if (sceIoGetstat(SONIC_SAVE_DIRECTORY, &info) < 0) {
        sceIoMkdir(SONIC_SAVE_DIRECTORY, 0777);
        if (sceIoGetstat(SONIC_SAVE_DIRECTORY, &info) < 0) return 0;
    }
    return SCE_S_ISDIR(info.st_mode);
}

// Save operations run synchronously on the runner thread. Retain the old
// generation across the two renames required by Vita's EEXIST behavior.
static SceUID open_saved_file(const char *path) {
    SceUID fd = sceIoOpen(path, SCE_O_RDONLY, 0);
    if ((uint32_t)fd != UINT32_C(0x80010002)) return fd;
    char backup[SAVE_PATH_CAPACITY + 4];
    snprintf(backup, sizeof(backup), "%s.bak", path);
    return sceIoOpen(backup, SCE_O_RDONLY, 0);
}

static int commit_save(const char *staged, const char *path) {
    char backup[SAVE_PATH_CAPACITY + 4];
    snprintf(backup, sizeof(backup), "%s.bak", path);
    int status = sceIoRename(staged, path);
    if (status >= 0) {
        sceIoRemove(backup);
        return 1;
    }
    if ((uint32_t)status != UINT32_C(0x80010011)) return 0;
    SceIoStat previous;
    if (sceIoGetstat(path, &previous) < 0 || !SCE_S_ISREG(previous.st_mode)) return 0;
    sceIoRemove(backup);
    if (sceIoRename(path, backup) < 0) return 0;
    if (sceIoRename(staged, path) < 0) {
        sceIoRename(backup, path);
        return 0;
    }
    sceIoRemove(backup);
    return 1;
}

int yyc_save_read(const char *name, void *data, size_t capacity) {
    char path[SAVE_PATH_CAPACITY];
    if (capacity > INT_MAX || !yyc_save_path(path, sizeof(path), name)) return -1;
    SceUID fd = open_saved_file(path);
    if (fd < 0) return -1;
    size_t read = 0;
    int ok = 1;
    while (read < capacity) {
        int count = sceIoRead(fd, (char *)data + read, capacity - read);
        if (count < 0) { ok = 0; break; }
        if (!count) break;
        read += count;
    }
    if (read == capacity) {
        char extra;
        ok = sceIoRead(fd, &extra, 1) == 0;
    }
    if (sceIoClose(fd) < 0) ok = 0;
    return ok ? (int)read : -1;
}

int yyc_save_write(const char *name, const void *data, size_t size) {
    char path[SAVE_PATH_CAPACITY], staged[SAVE_PATH_CAPACITY + 16];
    if (size > INT_MAX || !yyc_save_path(path, sizeof(path), name) ||
        !ensure_save_directory()) return 0;
    snprintf(staged, sizeof(staged), "%s.%08x.tmp", path, (unsigned)sceKernelGetProcessTimeLow());
    SceUID fd = sceIoOpen(staged, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, 0666);
    if (fd < 0) return 0;
    int ok = 1;
    for (size_t offset = 0; offset < size;) {
        int count = sceIoWrite(fd, (const char *)data + offset, size - offset);
        if (count <= 0) { ok = 0; break; }
        offset += count;
    }
    if (sceIoClose(fd) < 0) ok = 0;
    if (ok) ok = commit_save(staged, path);
    if (!ok) sceIoRemove(staged);
    return ok;
}

// save_file_name materializes a script static scope without accessing it.
void *save_static(int script) {
    if (script != 2) unexpected_call();
    static Slot scope;
    return &scope;
}

Slot *save_to_string(void *self, void *other, Slot *out, int argc, int id, Slot **argv) {
    if (self != other || argc != 1 || id != 1 || argv[0]->kind != 0 ||
        !isfinite(argv[0]->real) || trunc(argv[0]->real) != argv[0]->real ||
        argv[0]->real < INT_MIN || argv[0]->real > INT_MAX) unexpected_call();
    char number[16];
    snprintf(number, sizeof(number), "%d", (int)argv[0]->real);
    yyc_release(out);
    *out = yyc_string_new(number);
    return out;
}

void save_debug_name(const Slot *value) {
    (void)yyc_string_text(value);
}

int test_save_storage(void) {
    save_prefix = yyc_string_new(save_prefix_text);
    save_suffix = yyc_string_new(save_suffix_text);
    int passed = 1;
    for (int i = 0; i < 4; ++i) {
        Slot index = {.real = i}, *args[] = {&index}, name = {.kind = 5};
        save_file_name(NULL, NULL, &name, 1, args);
        char expected[SAVE_PATH_CAPACITY], actual[SAVE_PATH_CAPACITY];
        snprintf(expected, sizeof(expected), "%s/save%d.ini", SONIC_SAVE_DIRECTORY, i);
        passed &= yyc_save_path(actual, sizeof(actual), yyc_string_text(&name)) &&
                  strcmp(actual, expected) == 0;
        yyc_release(&name);
    }
    yyc_release(&save_prefix);
    yyc_release(&save_suffix);
    passed &= yyc_live_strings() == 0;
    char path[SAVE_PATH_CAPACITY], name[48];
    passed &= !yyc_save_path(path, sizeof(path), "../outside") &&
              !yyc_save_path(path, sizeof(path), "ux0:data/save1.ini");
    if (!passed || !ensure_save_directory()) return 0;

    // Reserve a private test filename before writing it. Real save files are
    // never opened for writing by this diagnostic.
    snprintf(name, sizeof(name), ".stt-yyc-test-%08x", (unsigned)sceKernelGetProcessTimeLow());
    if (!yyc_save_path(path, sizeof(path), name)) return 0;
    SceUID fd = sceIoOpen(path, SCE_O_WRONLY | SCE_O_CREAT | SCE_O_EXCL, 0666);
    if (fd < 0) return 0;
    passed = sceIoClose(fd) >= 0;
    const char first[] = "YYC save probe";
    const char second[] = "YYC rewritten";
    char contents[sizeof(first)];
    passed = passed && yyc_save_write(name, first, sizeof(first)) &&
             yyc_save_read(name, contents, sizeof(contents)) == sizeof(first) &&
             memcmp(contents, first, sizeof(first)) == 0 &&
             yyc_save_write(name, second, sizeof(second)) &&
             yyc_save_read(name, contents, sizeof(contents)) == sizeof(second) &&
             memcmp(contents, second, sizeof(second)) == 0;
    if (passed) {
        char backup[SAVE_PATH_CAPACITY + 4];
        snprintf(backup, sizeof(backup), "%s.bak", path);
        passed = sceIoRename(path, backup) >= 0;
        if (passed) {
            passed = yyc_save_read(name, contents, sizeof(contents)) == sizeof(second) &&
                     memcmp(contents, second, sizeof(second)) == 0;
            // A successful write after an interrupted replacement supersedes
            // the backup. Verify that only the new generation remains.
            passed = passed && yyc_save_write(name, first, sizeof(first)) &&
                     yyc_save_read(name, contents, sizeof(contents)) == sizeof(first) &&
                     memcmp(contents, first, sizeof(first)) == 0;
        }
        SceIoStat info;
        if (sceIoGetstat(backup,&info) >= 0) {
            passed = 0;
            sceIoRemove(backup);
        }
    }
    if (sceIoRemove(path) < 0) passed = 0;
    if (passed)
        room_report("PASS: original save_file_name, isolated SonicSaves create/read/replace and recovery\n");
    return passed;
}
