// The effects of the current track, for the S61's Effects page.
//
// A script can save a track's four effects to a file and load such a file onto the current track, but it
// can neither read files nor name an effect. So the script saves now.xfx, this program changes one entry
// and writes next.xfx, and the script loads that. Everything else in the file stays as the MPC wrote it.
//
// Such a file is gzip: five lines, then JSON, in which data.inserts.effects lists the slots in use. An
// effect's preset is a small XML file (.xpl) with the effect's name, its id and the same state text that
// the JSON holds. The MPC's own effects have theirs under Content/Synths; an effect that the user has
// installed is a folder in VST2 Plugins on a drive, with a plugin.json.
//
// All of it runs on a thread of its own, so the knobs and buttons never wait for a drive.

#define _GNU_SOURCE
#include "effects.h"
#include "display.h"
#include "screens.h"

#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

void logf_(const char *fmt, ...);

#ifndef EFFECTS_FOLDER
#define EFFECTS_FOLDER "/tmp/s61fx"          /* must match the script */
#endif
#ifndef EFFECTS_ROOT
#define EFFECTS_ROOT ""
#endif
#define NOW EFFECTS_FOLDER "/now.xfx"
#define NEXT EFFECTS_FOLDER "/next.xfx"
#define SYNTHS EFFECTS_ROOT "/usr/share/Akai/Content/Synths"
#define RACKS EFFECTS_ROOT "/usr/share/Akai/SME0/FX Racks"
#define DRIVES EFFECTS_ROOT "/media"

#define SLOTS 4
#define ROWS 7                               /* of the list on the left screen */
#define ITEMS 6                              /* and on the right one */
#define BAR 194                              /* the height of the scroll bar */
#define FILE_MAX ((size_t)32 << 20)
#define NAME 96

enum { DELAY, DYNAMICS, FILTER, HARMONIC, MODULATION, VOICE, EXTERNAL, RACK, GROUPS };

// The type that the MPC lists each of its effects under. The files do not tell. Vocal and Vintage Effects
// share a button here. The four with an id have no preset files.
static const struct { const char *name; int group; unsigned id; } known[] = {
    {"AIR Delay", DELAY, 0}, {"AIR Diff Delay", DELAY, 0}, {"AIR Non-Lin Reverb", DELAY, 0}, {"AIR Reverb", DELAY, 0},
    {"AIR Spring Reverb", DELAY, 0}, {"Delay Analog", DELAY, 0}, {"Delay Analog Sync", DELAY, 0}, {"Delay HP", DELAY, 0},
    {"Delay LP", DELAY, 0}, {"Delay Mono", DELAY, 0}, {"Delay Mono Sync", DELAY, 0}, {"Delay Multi-Tap", DELAY, 0},
    {"Delay Ping Pong", DELAY, 0}, {"Delay Stereo", DELAY, 0}, {"Delay Sync", DELAY, 0}, {"Delay Tape Sync", DELAY, 0},
    {"Reverb In Gate", DELAY, 0}, {"Reverb Large", DELAY, 0}, {"Reverb Large 2", DELAY, 0}, {"Reverb Medium", DELAY, 0},
    {"Reverb Out Gate", DELAY, 0}, {"Reverb Small", DELAY, 0}, {"Sample Delay", DELAY, 0},
    {"AIR Channel Strip", DYNAMICS, 0}, {"AIR Compressor", DYNAMICS, 0}, {"AIR Limiter", DYNAMICS, 0},
    {"AIR Maximizer", DYNAMICS, 0}, {"AIR Noise Gate", DYNAMICS, 0}, {"AIR Pumper", DYNAMICS, 0}, {"AIR Transient", DYNAMICS, 0},
    {"Bus Compressor", DYNAMICS, 0}, {"Compressor Opto", DYNAMICS, 0}, {"Compressor VCA", DYNAMICS, 0},
    {"Compressor Vintage", DYNAMICS, 0}, {"Mother Ducker", DYNAMICS, 0}, {"Mother Ducker Input", DYNAMICS, 0},
    {"Transient Shaper", DYNAMICS, 0},
    {"AIR Enhancer", FILTER, 0}, {"AIR Filter", FILTER, 0}, {"AIR Filter Gate", FILTER, 0}, {"AIR Kill EQ", FILTER, 0},
    {"AIR Para EQ", FILTER, 0}, {"HP Filter", FILTER, 0}, {"HP Filter Sweep", FILTER, 0}, {"HP Filter Sync", FILTER, 0},
    {"HP Shelving Filter", FILTER, 0}, {"LP Filter", FILTER, 0}, {"LP Filter Sweep", FILTER, 0}, {"LP Filter Sync", FILTER, 0},
    {"LP Shelving Filter", FILTER, 0}, {"PEQ 2-Band, 2-Shelf", FILTER, 0}, {"PEQ 4-Band", FILTER, 0},
    {"AIR Amp Sim", HARMONIC, 0}, {"AIR Diode Clip", HARMONIC, 0}, {"AIR Distortion", HARMONIC, 0}, {"AIR Flavor", HARMONIC, 0},
    {"AIR Freq Shift", HARMONIC, 0}, {"AIR Lo-Fi", HARMONIC, 0}, {"AIR Talk Box", HARMONIC, 0}, {"AIR Tube Drive", HARMONIC, 0},
    {"Decimator", HARMONIC, 0}, {"Distortion Amp", HARMONIC, 0}, {"Distortion Custom", HARMONIC, 0},
    {"Distortion Fuzz", HARMONIC, 0}, {"Distortion Grimey", HARMONIC, 0}, {"Distortion Overdrive", HARMONIC, 0},
    {"Frequency Shifter", HARMONIC, 0}, {"Granulator", HARMONIC, 0}, {"Resampler", HARMONIC, 0}, {"TouchFX", HARMONIC, 0},
    {"AIR Ensemble", MODULATION, 0}, {"AIR Flanger", MODULATION, 0}, {"AIR Fuzz-Wah", MODULATION, 0},
    {"AIR Half Speed", MODULATION, 0}, {"AIR Multi-Chorus", MODULATION, 0}, {"AIR Phaser", MODULATION, 0},
    {"AIR Pitch Shifter", MODULATION, 0}, {"AIR Stereo Width", MODULATION, 0}, {"AIR Stutter", MODULATION, 0},
    {"Auto Wah", MODULATION, 0}, {"Autopan", MODULATION, 0}, {"Autopan Sync", MODULATION, 0}, {"Chorus 2-voice", MODULATION, 0},
    {"Chorus 4-voice", MODULATION, 0}, {"Flanger", MODULATION, 0}, {"Flanger Sync", MODULATION, 0}, {"Phaser 1", MODULATION, 0},
    {"Phaser 2", MODULATION, 0}, {"Phaser Sync", MODULATION, 0}, {"Tremolo", MODULATION, 0}, {"Tremolo Sync", MODULATION, 0},
    {"AIR Vocal Doubler", VOICE, 0}, {"AIR Vocal Harmonizer", VOICE, 0}, {"AIR Vocal Tuner", VOICE, 0},
    {"MPC3000", VOICE, 0x41437666}, {"MPC60", VOICE, 0x41437665}, {"SP1200", VOICE, 0x41437667}, {"SP1200 ring", VOICE, 0x41437668},
};
#define KNOWN ((int)(sizeof known / sizeof known[0]))

typedef struct { char *name, *path; } Entry;             /* the name as shown, the file */
typedef struct { Entry *entry; int count; } List;
typedef struct {
    char name[NAME], maker[NAME], format[8], file[NAME + 8], folder[PATH_MAX];
    unsigned id;
    int group;
    List presets;
    int have_presets;                        /* the list has been read */
} Effect;

static Effect *effects;                      /* sorted by type, then by name */
static int effect_count;

// What is in the current track's slots.
static struct {
    int used, on;
    char name[NAME], preset[NAME];
    unsigned id;
    int edited;                              /* the preset's settings have been changed */
    int effect;                              /* its number, or -1 if it is not one we know */
    int now, wanted;                         /* the preset's number, or -1; the one to load, or -1 */
} slots[SLOTS];

static struct {
    int open, slot, group, row, side, item;  /* side 1: on the presets, or inside a folder of racks */
    List folders, racks;
    int folder;                              /* whose racks are listed, or -1 */
    Entry *rack_read;                        /* whose effects are in chain */
    char chain[SLOTS][NAME];
} list;

// ---------------------------------------------------------------- files
// zlib is part of the MPC. Loaded by name, so that the helper still runs should it ever be missing.
static void *(*gz_open)(const char *, const char *);
static int (*gz_read)(void *, void *, unsigned), (*gz_write)(void *, const void *, unsigned), (*gz_close)(void *);

static int load_zlib(void) {
    void *z = dlopen("libz.so.1", RTLD_NOW);
    if (!z) return 0;
    *(void **)&gz_open = dlsym(z, "gzopen");
    *(void **)&gz_read = dlsym(z, "gzread");
    *(void **)&gz_write = dlsym(z, "gzwrite");
    *(void **)&gz_close = dlsym(z, "gzclose");
    return gz_open && gz_read && gz_write && gz_close;
}

// A file's content, unpacked if it is gzip, with a 0 after it. NULL if it cannot be read.
static char *read_file(const char *path) {
    void *f = gz_open(path, "rb");
    if (!f) return NULL;
    size_t size = 0, room = 65536;
    char *data = malloc(room + 1);
    for (;;) {
        int n = data ? gz_read(f, data + size, (unsigned)(room - size)) : -1;
        if (n < 0 || size + (size_t)(n < 0 ? 0 : n) > FILE_MAX) {
            free(data);
            data = NULL;
            break;
        }
        if (n == 0) break;
        size += (size_t)n;
        if (size < room) continue;
        room *= 2;
        char *more = realloc(data, room + 1);
        if (!more) free(data);
        data = more;
    }
    gz_close(f);
    if (data) data[size] = 0;
    return data;
}

static int write_next(const char *data, size_t size) {
    void *f = gz_open(NEXT, "wb1");
    if (!f) return 0;
    int good = 1;
    while (good && size > 0) {
        unsigned n = size < 1 << 20 ? (unsigned)size : 1 << 20;
        good = gz_write(f, data, n) == (int)n;
        data += n;
        size -= n;
    }
    return gz_close(f) == 0 && good;
}

// ---------------------------------------------------------------- text
static void copy(char *to, size_t size, const char *from, size_t n) {
    if (n >= size) n = size - 1;
    memcpy(to, from, n);
    to[n] = 0;
}

typedef struct { char *data; size_t size, room; int failed; } Text;
static void put_n(Text *t, const char *s, size_t n) {
    if (t->failed) return;
    if (t->size + n + 1 > t->room) {
        size_t room = (t->size + n + 1) * 2;
        char *more = realloc(t->data, room);
        if (!more) { t->failed = 1; return; }
        t->data = more;
        t->room = room;
    }
    memcpy(t->data + t->size, s, n);
    t->size += n;
    t->data[t->size] = 0;
}
static void put(Text *t, const char *s) { put_n(t, s, strlen(s)); }
static void put_string(Text *t, const char *s) {         /* as JSON */
    put(t, "\"");
    for (; *s; s++) {
        char hex[8];
        if (*s == '"' || *s == '\\') put_n(t, "\\", 1);
        if ((unsigned char)*s < 32) {
            snprintf(hex, sizeof hex, "\\u%04x", (unsigned char)*s);
            put(t, hex);
        } else {
            put_n(t, s, 1);
        }
    }
    put(t, "\"");
}

// Show a text. Names in files are UTF-8, the screens take Latin-1.
static void show(int slot, const char *t) {
    char out[SLOT_SIZE];
    unsigned n = 0;
    for (const unsigned char *p = (const unsigned char *)t; *p && n < sizeof out - 1; p++) {
        if (*p < 128) out[n++] = (char)*p;
        else if ((*p == 0xC2 || *p == 0xC3) && (p[1] & 0xC0) == 0x80) { out[n++] = (char)(*p << 6 | (p[1] & 0x3F)); p++; }
        else if (*p >= 0xC0) out[n++] = '?';
    }
    display_set((unsigned)slot, out, n);
}
static void show_number(int slot, int value) {
    char t[16];
    snprintf(t, sizeof t, "%d", value);
    show(slot, t);
}

// ---------------------------------------------------------------- JSON, as little of it as this needs
static const char *space(const char *p) {
    while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
    return p;
}
// Behind the value that starts at p, or NULL if it does not end.
static const char *behind(const char *p) {
    int depth = 0;
    for (p = space(p); *p; p++) {
        if (*p == '"') {
            for (p++; *p != '"'; p++) {
                if (*p == '\\') p++;
                if (!*p) return NULL;
            }
        } else if (*p == '{' || *p == '[') {
            depth++;
            continue;
        } else if (*p == '}' || *p == ']') {
            depth--;
        } else if (depth > 0) {
            continue;
        } else {
            while (*p && !strchr(",}] \n\r\t", *p)) p++;             // a number or a word
            return p;
        }
        if (depth <= 0) return depth < 0 ? NULL : p + 1;
    }
    return NULL;
}
// The value of a key in the object at p, or NULL.
static const char *member(const char *p, const char *name) {
    if (!p || *(p = space(p)) != '{') return NULL;
    for (p = space(p + 1); *p == '"'; p = space(p + 1)) {
        const char *key = p, *end = behind(p);
        if (!end || *(p = space(end)) != ':') return NULL;
        p = space(p + 1);
        if ((size_t)(end - key) == strlen(name) + 2 && strncmp(key + 1, name, strlen(name)) == 0) return p;
        if (!(p = behind(p)) || *(p = space(p)) != ',') return NULL;
    }
    return NULL;
}
static long long number_at(const char *p, long long otherwise) { return p && (*p == '-' || (*p >= '0' && *p <= '9')) ? strtoll(p, NULL, 10) : otherwise; }
static int true_at(const char *p) { return p && strncmp(p, "true", 4) == 0; }
static void string_at(const char *p, char *to, size_t size) {
    size_t n = 0;
    if (p && *p == '"') {
        for (p++; *p && *p != '"' && n < size - 1; p++) {
            if (*p == '\\' && p[1]) {
                p++;
                if (*p == 'u' && strspn(p + 1, "0123456789abcdefABCDEF") >= 4) {
                    char digits[5] = {p[1], p[2], p[3], p[4], 0};
                    unsigned c = (unsigned)strtoul(digits, NULL, 16);
                    p += 4;
                    if (c < 32 || (c >= 0xD800 && c < 0xE000)) c = '?';
                    if (n + 3 >= size) break;
                    if (c > 0x7FF) { to[n++] = (char)(0xE0 | c >> 12); to[n++] = (char)(0x80 | (c >> 6 & 0x3F)); }
                    else if (c > 127) to[n++] = (char)(0xC0 | c >> 6);
                    to[n++] = (char)(c > 127 ? 0x80 | (c & 0x3F) : c);
                    continue;
                }
            }
            to[n++] = *p;
        }
    }
    to[n] = 0;
}

// The effects in a file: where each one's text is, by slot, and where the list of them is.
typedef struct { const char *from[SLOTS], *to[SLOTS], *open, *close; } Chain;
// 0 if there is none, if the file ends too early, or if something is in it that a change would lose.
static int find_chain(const char *data, Chain *c) {
    memset(c, 0, sizeof *c);
    const char *p = strncmp(data, "ACVS\n", 5) == 0 ? strstr(data, "\n{") : NULL;
    p = p && behind(p) ? member(member(member(p, "data"), "inserts"), "effects") : NULL;
    if (!p || *p != '[' || !(c->close = behind(p))) return 0;
    c->open = p + 1;
    c->close--;
    for (p = space(p + 1); *p == '{'; p = space(p + 1)) {
        const char *end = behind(p);
        if (!end) return 0;
        long long slot = number_at(member(p, "index"), -1);
        if (slot < 0 || slot >= SLOTS || c->from[slot]) return 0;
        c->from[slot] = p;
        c->to[slot] = end;
        p = space(end);
        if (*p != ',') break;
    }
    return p == c->close;
}

// ---------------------------------------------------------------- the effects there are
static int is_folder(const char *path) {
    struct stat s;
    return stat(path, &s) == 0 && S_ISDIR(s.st_mode);
}

static void clear_list(List *l) {
    for (int i = 0; i < l->count; i++) { free(l->entry[i].name); free(l->entry[i].path); }
    free(l->entry);
    *l = (List){0};
}

static int by_path(const void *a, const void *b) { return strcmp(((const Entry *)a)->path, ((const Entry *)b)->path); }

// The files in a folder with this ending, or its folders if there is none, in the order of their names,
// which start with a number that is not shown. deeper: also those one folder further in.
static void read_list(List *l, const char *folder, const char *ending, int deeper) {
    DIR *d = opendir(folder);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        char path[PATH_MAX];
        size_t n = strlen(e->d_name), tail = ending ? strlen(ending) : 0;
        if (e->d_name[0] == '.' || (size_t)snprintf(path, sizeof path, "%s/%s", folder, e->d_name) >= sizeof path) continue;
        int is_dir = is_folder(path);
        if (is_dir && deeper) read_list(l, path, ending, 0);
        if (ending ? is_dir || n <= tail || strcasecmp(e->d_name + n - tail, ending) != 0 : !is_dir) continue;
        const char *name = e->d_name;
        size_t digits = strspn(name, "0123456789");
        if (digits > 0 && name[digits] == '-' && digits + 1 < n - tail) { name += digits + 1; n -= digits + 1; }
        Entry *more = realloc(l->entry, (size_t)(l->count + 1) * sizeof *more);
        if (!more) break;
        l->entry = more;
        more[l->count] = (Entry){strndup(name, n - tail), strdup(path)};
        if (more[l->count].name && more[l->count].path) l->count++;
    }
    closedir(d);
    if (l->count > 1) qsort(l->entry, (size_t)l->count, sizeof *l->entry, by_path);
}

static List *presets_of(Effect *e) {
    if (!e->have_presets) {
        char path[PATH_MAX];
        if ((size_t)snprintf(path, sizeof path, "%s/Presets", e->folder) < sizeof path) read_list(&e->presets, path, ".xpl", 1);
        e->have_presets = 1;
    }
    return &e->presets;
}

// An attribute of the PLUGIN element of a preset file.
static int attribute(const char *xml, const char *name, char *to, size_t size) {
    static const struct { const char *code, c; } codes[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
    const char *p = strstr(xml, "<PLUGIN"), *end = p ? strchr(p, '>') : NULL;
    size_t n = strlen(name);
    to[0] = 0;
    while (p && end && (p = strstr(p + 1, name)) != NULL && p < end) {
        if (p[-1] != ' ' || p[n] != '=' || p[n + 1] != '"') continue;
        size_t out = 0;
        for (p += n + 2; *p && *p != '"' && out < size - 1; p++) {
            char c = *p;
            for (size_t i = 0; c == '&' && i < sizeof codes / sizeof codes[0]; i++) {
                size_t code = strlen(codes[i].code);
                if (strncmp(p, codes[i].code, code) == 0) { c = codes[i].c; p += code - 1; break; }
            }
            to[out++] = c;
        }
        to[out] = 0;
        return 1;
    }
    return 0;
}

static void add_effect(const Effect *e) {
    for (int i = 0; i < effect_count; i++)
        if (effects[i].id == e->id && strcmp(effects[i].name, e->name) == 0) return;
    Effect *more = realloc(effects, (size_t)(effect_count + 1) * sizeof *more);
    if (!more) return;
    effects = more;
    effects[effect_count++] = *e;
}

static int group_of(const char *name) {
    for (int i = 0; i < KNOWN; i++)
        if (strcmp(known[i].name, name) == 0) return known[i].group;
    return EXTERNAL;
}

// An effect as the MPC keeps its own: what it is stands in its presets. A few of those call an effect of
// ours an instrument, so for the ones in the table that does not count.
static void look_at_synth(const char *folder) {
    Effect e = {0};
    copy(e.folder, sizeof e.folder, folder, strlen(folder));
    List *presets = presets_of(&e);
    char *xml = presets->count > 0 ? read_file(presets->entry[0].path) : NULL;
    char id[16], instrument[8];
    if (xml && attribute(xml, "name", e.name, sizeof e.name) && attribute(xml, "uid", id, sizeof id) &&
        attribute(xml, "file", e.file, sizeof e.file) && attribute(xml, "format", e.format, sizeof e.format) &&
        (group_of(e.name) != EXTERNAL || (attribute(xml, "isInstrument", instrument, sizeof instrument) && strcmp(instrument, "0") == 0))) {
        attribute(xml, "manufacturer", e.maker, sizeof e.maker);
        e.id = (unsigned)strtoul(id, NULL, 16);
        e.group = group_of(e.name);
        int before = effect_count;
        add_effect(&e);
        if (effect_count > before) presets = NULL;       // the list belongs to it now
    }
    free(xml);
    if (presets) clear_list(presets);
}

// An effect that the user has installed.
static void look_at_plugin(const char *folder) {
    Effect e = {.group = EXTERNAL, .format = "VST"};
    char path[PATH_MAX], id[32], kind[32];
    if ((size_t)snprintf(path, sizeof path, "%s/plugin.json", folder) >= sizeof path) return;
    char *json = read_file(path);
    const char *top = json ? space(strncmp(json, "\xEF\xBB\xBF", 3) == 0 ? json + 3 : json) : NULL;
    if (top && behind(top)) {
        const char *uid = member(top, "uid");
        string_at(member(top, "name"), e.name, sizeof e.name);
        string_at(member(top, "manufacturer"), e.maker, sizeof e.maker);
        string_at(member(top, "kind"), kind, sizeof kind);
        string_at(uid, id, sizeof id);
        if (strlen(id) == 4) e.id = (unsigned)(unsigned char)id[0] << 24 | (unsigned)(unsigned char)id[1] << 16 | (unsigned)(unsigned char)id[2] << 8 | (unsigned char)id[3];
        else e.id = id[0] ? (unsigned)strtoul(id, NULL, 0) : (unsigned)number_at(uid, 0);
        int instrument = kind[0] ? strcmp(kind, "effect") != 0 : true_at(member(top, "isInstrument"));
        if (e.name[0] && e.id && !instrument) {
            snprintf(e.file, sizeof e.file, "VST:%s", e.name);
            copy(e.folder, sizeof e.folder, folder, strlen(folder));
            add_effect(&e);
        }
    }
    free(json);
}

static void look_in(const char *folder, void (*look)(const char *)) {
    DIR *d = opendir(folder);
    if (!d) return;
    struct dirent *e;
    while ((e = readdir(d)) != NULL) {
        char path[PATH_MAX];
        if (e->d_name[0] == '.' || (size_t)snprintf(path, sizeof path, "%s/%s", folder, e->d_name) >= sizeof path) continue;
        if (is_folder(path)) look(path);
    }
    closedir(d);
}
static void look_at_drive(const char *drive) {
    char path[PATH_MAX];
    if ((size_t)snprintf(path, sizeof path, "%s/VST2 Plugins", drive) < sizeof path) look_in(path, look_at_plugin);
    if ((size_t)snprintf(path, sizeof path, "%s/Synths", drive) < sizeof path) look_in(path, look_at_synth);
}

static int by_group(const void *a, const void *b) {
    const Effect *x = a, *y = b;
    return x->group != y->group ? x->group - y->group : strcasecmp(x->name, y->name);
}

static int find_effect(const char *name, unsigned id) {
    for (int i = 0; i < effect_count; i++)
        if (effects[i].id == id && strcmp(effects[i].name, name) == 0) return i;
    return -1;
}

// The preset that has this name, or -1. The number in front of it counts for nothing. likely: the one it
// was before, because two presets of a VST can have the same name.
static int find_preset(const List *presets, const char *name, int likely) {
    size_t digits = strspn(name, "0123456789");
    if (digits > 0 && name[digits] == '-') name += digits + 1;
    if (likely >= 0 && likely < presets->count && strcmp(presets->entry[likely].name, name) == 0) return likely;
    for (int i = 0; i < presets->count; i++)
        if (strcmp(presets->entry[i].name, name) == 0) return i;
    return -1;
}

// Find what every slot's effect and preset are in the lists.
static void match_slots(void) {
    for (int i = 0; i < SLOTS; i++) {
        slots[i].effect = slots[i].used ? find_effect(slots[i].name, slots[i].id) : -1;
        const List *presets = slots[i].effect >= 0 ? presets_of(&effects[slots[i].effect]) : NULL;
        slots[i].now = presets ? find_preset(presets, slots[i].preset, slots[i].now) : -1;
        if (!presets || slots[i].wanted >= presets->count) slots[i].wanted = -1;      // its drive has gone
    }
}

// Read which effects there are. Again each time the list opens: a drive may have come or gone.
static void find_effects(void) {
    for (int i = 0; i < effect_count; i++) clear_list(&effects[i].presets);
    free(effects);
    effects = NULL;
    effect_count = 0;
    look_in(SYNTHS, look_at_synth);
    for (int i = 0; i < KNOWN; i++) {
        if (!known[i].id) continue;
        Effect e = {.id = known[i].id, .group = known[i].group, .format = "MPC", .maker = "Akai Professional", .have_presets = 1};
        copy(e.name, sizeof e.name, known[i].name, strlen(known[i].name));
        copy(e.file, sizeof e.file, known[i].name, strlen(known[i].name));
        add_effect(&e);
    }
    look_in(DRIVES, look_at_drive);
    look_at_drive(EFFECTS_ROOT "/storage");
    look_at_drive(EFFECTS_ROOT "/sdcard");
    if (effect_count > 1) qsort(effects, (size_t)effect_count, sizeof *effects, by_group);
    match_slots();
}

static int unknown = 1;                      /* nobody has told what the track has */

// ---------------------------------------------------------------- the current track
static int read_slots(void) {
    char *data = read_file(NOW);
    unlink(NOW);
    Chain c;
    int good = data && find_chain(data, &c), before[SLOTS];
    char name_before[SLOTS][NAME];
    for (int i = 0; i < SLOTS; i++) {
        before[i] = slots[i].now;
        copy(name_before[i], NAME, slots[i].name, strlen(slots[i].name));
    }
    memset(slots, 0, sizeof slots);
    for (int i = 0; i < SLOTS; i++) {
        slots[i].effect = slots[i].now = slots[i].wanted = -1;
        const char *plugin = good && c.from[i] ? member(c.from[i], "plugin") : NULL, *description = member(plugin, "description");
        if (!description) continue;
        slots[i].used = 1;
        slots[i].on = true_at(member(c.from[i], "enable"));
        slots[i].id = (unsigned)number_at(member(description, "uid"), 0);
        slots[i].edited = true_at(member(plugin, "presetEdited"));
        string_at(member(description, "name"), slots[i].name, sizeof slots[i].name);
        if (strcmp(slots[i].name, name_before[i]) == 0) slots[i].now = before[i];
        string_at(member(plugin, "presetName"), slots[i].preset, sizeof slots[i].preset);
    }
    if (!good) logf_("effects: no list in " NOW);
    free(data);
    match_slots();
    int answer = EFFECTS_SHOWN;
    for (int i = 0; i < SLOTS; i++) answer += slots[i].used << i;
    unknown = !good;
    return good ? answer : EFFECTS_UNREAD;
}

// The number of its preset, also of one that a knob was turned to and that is not loaded yet, or -1.
static int preset_in(int slot) { return slots[slot].wanted >= 0 ? slots[slot].wanted : slots[slot].now; }

static void show_slots(void) {
    for (int i = 0; i < SLOTS; i++) {
        List none = {0}, *presets = slots[i].effect >= 0 ? presets_of(&effects[slots[i].effect]) : &none;
        int at = preset_in(i);
        char number[16] = "", name[NAME + 2] = "";
        if (at >= 0) snprintf(number, sizeof number, "%03d", at);
        if (at < 0) snprintf(name, sizeof name, "%s", !slots[i].used ? "" : slots[i].preset[0] ? slots[i].preset : "Custom");
        else snprintf(name, sizeof name, "%s%s", presets->entry[at].name, slots[i].edited && slots[i].wanted < 0 ? "*" : "");
        show(S_FX_NAME + i, unknown ? " " : slots[i].used ? slots[i].name : "");
        show(S_FX_NUMBER + i, number);
        for (int k = -1; k <= 1; k++)
            show(S_FX_PRESET + 3 * i + k + 1, k == 0 ? name : at >= 0 && at + k >= 0 && at + k < presets->count ? presets->entry[at + k].name : "");
        show(S_FX_COUNT + i, "");
        if (presets->count > 0) show_number(S_FX_COUNT + i, presets->count);
    }
}

static void turn_preset(int slot, int count) {
    if (slot < 0 || slot >= SLOTS || slots[slot].effect < 0) return;
    int presets = presets_of(&effects[slots[slot].effect])->count, at = preset_in(slot);
    if (presets == 0) return;
    // From settings that are no preset of the list, the first click goes to its first one.
    at = at < 0 ? 0 : at + count;
    slots[slot].wanted = at < 0 ? 0 : at >= presets ? presets - 1 : at;
    if (slots[slot].wanted == slots[slot].now && !slots[slot].edited) slots[slot].wanted = -1;
}

// ---------------------------------------------------------------- the list
static int first_of(int group) {
    int i = 0;
    while (i < effect_count && effects[i].group < group) i++;
    return i;
}
static int size_of(int group) { return first_of(group + 1) - first_of(group); }

static int row_count(void) {
    if (list.group == RACK) return list.side ? list.racks.count : list.folders.count;
    return 1 + size_of(list.group);          // the first is "None"
}
static int marked_effect(void) { return list.group != RACK && list.row > 0 && list.row < row_count() ? first_of(list.group) + list.row - 1 : -1; }

static void leave_folder(void) {
    clear_list(&list.racks);
    list.rack_read = NULL;
    list.folder = -1;
}

// On a marked effect that the slot already has, the preset in use is the one marked.
static void mark_preset(void) {
    int e = marked_effect(), s = list.slot;
    list.item = e >= 0 && slots[s].effect == e && preset_in(s) >= 0 ? preset_in(s) : 0;
}

static void open_group(int group) {
    list.group = group;
    list.side = 0;
    list.row = 0;
    leave_folder();
    if (group == RACK && list.folders.count == 0) read_list(&list.folders, RACKS, NULL, 0);
    int e = slots[list.slot].effect;
    if (group != RACK && row_count() > 1) list.row = e >= 0 && effects[e].group == group ? 1 + e - first_of(group) : 1;
    mark_preset();
}

static void open_list(int slot) {
    if (slot < 0 || slot >= SLOTS) return;
    find_effects();
    list.open = 1;
    list.slot = slot;
    open_group(slots[slot].effect >= 0 ? effects[slots[slot].effect].group : list.group);
}

static void go_in(void) {
    int e = marked_effect();
    if (list.group != RACK) {
        if (e >= 0 && presets_of(&effects[e])->count > 0) list.side = 1;
    } else if (!list.side && list.row < list.folders.count) {
        list.folder = list.row;
        read_list(&list.racks, list.folders.entry[list.folder].path, ".xfx", 0);
        list.side = 1;
        list.row = 0;
    }
}

// Returns 0 if there was nothing to leave but the list itself.
static int go_back(void) {
    if (!list.side) return 0;
    list.side = 0;
    if (list.group == RACK) {
        list.row = list.folder;
        leave_folder();
    }
    return 1;
}

static void move_in_list(int count) {
    int e = marked_effect(), presets = list.side && list.group != RACK && e >= 0;
    int *at = presets ? &list.item : &list.row, last = (presets ? presets_of(&effects[e])->count : row_count()) - 1;
    *at += count;
    if (*at > last) *at = last;
    if (*at < 0) *at = 0;
    if (!presets) mark_preset();
}

static void read_rack(Entry *rack) {
    if (list.rack_read == rack) return;
    list.rack_read = rack;
    memset(list.chain, 0, sizeof list.chain);
    char *data = read_file(rack->path);
    Chain c;
    if (data && find_chain(data, &c))
        for (int i = 0; i < SLOTS; i++)
            if (c.from[i]) string_at(member(member(member(c.from[i], "plugin"), "description"), "name"), list.chain[i], NAME);
    free(data);
}

// The first of `shown` rows, with the marked one near the middle.
static int top_of(int marked, int count, int shown) {
    int top = marked - shown / 2;
    if (top > count - shown) top = count - shown;
    return top < 0 ? 0 : top;
}

static void show_list(void) {
    int count = row_count(), top = top_of(list.row, count, ROWS), first = first_of(list.group), e = marked_effect();
    char bar[24] = "";
    show_number(S_FX_GROUP, list.group);
    show_number(S_FX_LIST_SLOT, list.slot + 1);
    show_number(S_FX_ROW, count > (list.group != RACK) ? list.row - top : -1);
    for (int i = 0; i < ROWS; i++) {
        int at = top + i;
        const List *files = list.side ? &list.racks : &list.folders;
        show(S_FX_LIST + i, at >= count || (list.group != RACK && count == 1) ? "" : list.group == RACK ? files->entry[at].name : at == 0 ? "None" : effects[first + at - 1].name);
    }
    if (count > ROWS) snprintf(bar, sizeof bar, "%d %d", BAR * top / count, BAR * ROWS / count);
    show(S_FX_BAR, bar);
    show_number(S_FX_SIDE, list.side);

    const char *kind = "", *title = "", *item[ITEMS] = {0};
    char note[NAME] = "";
    int mark = -1;
    if (list.group != RACK && e >= 0) {
        List *presets = presets_of(&effects[e]);
        int from = top_of(list.item, presets->count, ITEMS);
        kind = "presets";
        title = effects[e].name;
        mark = presets->count > 0 ? list.item - from : -1;
        if (presets->count > 0) snprintf(note, sizeof note, "%d %s", presets->count, presets->count == 1 ? "PRESET" : "PRESETS");
        for (int i = 0; i < ITEMS && from + i < presets->count; i++) item[i] = presets->entry[from + i].name;
    } else if (list.group == RACK && list.side && list.row < list.racks.count) {
        read_rack(&list.racks.entry[list.row]);
        kind = "rack";
        title = list.racks.entry[list.row].name;
        snprintf(note, sizeof note, "%s", list.folders.entry[list.folder].name);
        for (int i = 0; i < SLOTS; i++) item[i] = list.chain[i];
    } else if (list.group == RACK) {
        kind = "folder";
    } else {
        kind = count > 1 ? "none" : "empty";
    }
    show(S_FX_KIND, kind);
    show(S_FX_TITLE, title);
    show(S_FX_NOTE, note);
    show_number(S_FX_PICK, mark);
    for (int i = 0; i < ITEMS; i++) show(S_FX_ITEM + i, item[i] ? item[i] : "");
}

// ---------------------------------------------------------------- the change
// The settings in a preset as the effects file has them: how many bytes, a point, and 6 bits a character,
// the low ones first. <state> has just that; <state64>, in the presets made with Akai's SDK, is base 64 as
// everywhere else. Returns 0 if there are none.
static int put_state(Text *t, const char *xml) {
    const char *p = strstr(xml, "<state>"), *end = p ? strstr(p, "</state>") : NULL;
    if (end) {
        p += 7;
        for (const char *c = p; c < end; c++)
            if (*c == '"' || *c == '\\' || *c == '&' || (unsigned char)*c < 32) return 0;
        put_n(t, p, (size_t)(end - p));
        return 1;
    }
    p = strstr(xml, "<state64>");
    end = p ? strstr(p, "</state64>") : NULL;
    if (!end) return 0;
    static const char common[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    static const char theirs[] = ".ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+";
    unsigned char *bytes = malloc((size_t)(end - p));
    size_t size = 0;
    unsigned held = 0, bits = 0;
    if (!bytes) return 0;
    for (p += 9; p < end && *p != '='; p++) {
        const char *at = strchr(common, *p);
        if (*p == ' ' || (*p >= '\t' && *p <= '\r')) continue;
        if (!at) { free(bytes); return 0; }
        held = (held << 6 | (unsigned)(at - common)) & 0xFFFF;
        bits += 6;
        if (bits >= 8) bytes[size++] = (unsigned char)(held >> (bits -= 8));
    }
    char number[16];
    snprintf(number, sizeof number, "%u.", (unsigned)size);
    put(t, number);
    held = bits = 0;
    for (size_t i = 0; i < size || bits > 0;) {
        if (bits < 6 && i < size) { held |= (unsigned)bytes[i++] << bits; bits += 8; }
        put_n(t, &theirs[held & 63], 1);
        held >>= 6;
        bits = bits > 6 ? bits - 6 : 0;
    }
    free(bytes);
    return 1;
}

// The text of one effect for the file, with a preset, or as it starts if there is none.
static int put_effect(Text *t, int slot, const Effect *e, const Entry *preset, int on) {
    char number[16], *xml = preset ? read_file(preset->path) : NULL;
    Text state = {0};
    if (preset && (!xml || !put_state(&state, xml) || state.failed)) {
        free(state.data);
        logf_("effects: cannot read %s", preset->path);
        free(xml);
        return 0;
    }
    put(t, "{\"index\": ");
    snprintf(number, sizeof number, "%d", slot);
    put(t, number);
    put(t, ", \"plugin\": {\"version\": 2, \"is64Bits\": true, \"description\": {\"version\": 1, \"name\": ");
    put_string(t, e->name);
    put(t, ", \"descriptiveName\": ");
    put_string(t, e->name);
    put(t, ", \"pluginFormatName\": ");
    put_string(t, e->format);
    put(t, ", \"category\": \"\", \"manufacturerName\": ");
    put_string(t, e->maker);
    put(t, ", \"fileOrIdentifier\": ");
    put_string(t, e->file);
    snprintf(number, sizeof number, "%u", e->id);
    put(t, ", \"uid\": ");
    put(t, number);
    put(t, ", \"isInstrument\": false, \"numInputChannels\": 2, \"numOutputChannels\": 2}, \"state\": \"");
    if (state.data) put(t, state.data);
    free(state.data);
    put(t, "\", \"programNumber\": ");
    snprintf(number, sizeof number, "%d", preset && strcmp(e->format, "MPC") == 0 ? (int)(preset - e->presets.entry) : 0);
    put(t, number);
    put(t, ", \"presetName\": ");
    put_string(t, preset ? preset->name : "");
    put(t, ", \"presetEdited\": false}, \"enable\": ");
    put(t, on ? "true}" : "false}");
    free(xml);
    return 1;
}

// Write next.xfx: now.xfx with the effect chosen in the list, or without the slot's effect, or else with
// the presets that the knobs were turned to. Returns the answer for the script.
static int make_change(int choice) {
    char *data = read_file(NOW);
    Chain c;
    unlink(NOW);
    if (!data || !find_chain(data, &c)) {
        free(data);
        return EFFECTS_FAILED;
    }
    Text t = {0};
    int good = 1, changed = 0, some = 0;
    put_n(&t, data, (size_t)(c.open - data));
    for (int i = 0; i < SLOTS && good; i++) {
        const Effect *e = NULL;
        const Entry *preset = NULL;
        int on = 1, chosen = choice && i == list.slot;
        if (chosen) {
            int number = marked_effect();
            changed = 1;
            if (number < 0) continue;                    // "None"
            e = &effects[number];
            if (e->presets.count > 0) preset = &e->presets.entry[list.item < e->presets.count ? list.item : 0];
        } else if (!c.from[i]) {
            continue;
        } else if (!choice && slots[i].effect >= 0 && slots[i].wanted >= 0) {
            // Only if the slot still has the effect that the list of presets belongs to.
            char name[NAME];
            const char *description = member(member(c.from[i], "plugin"), "description");
            string_at(member(description, "name"), name, sizeof name);
            if (find_effect(name, (unsigned)number_at(member(description, "uid"), 0)) == slots[i].effect) {
                e = &effects[slots[i].effect];
                preset = &e->presets.entry[slots[i].wanted];
                on = true_at(member(c.from[i], "enable"));
                changed = 1;
            }
        }
        if (some++) put(&t, ",");
        put(&t, "\n");
        if (e) good = put_effect(&t, i, e, preset, on);
        else put_n(&t, c.from[i], (size_t)(c.to[i] - c.from[i]));
    }
    put(&t, "\n");
    put(&t, c.close);
    free(data);
    int answer = !good || t.failed ? EFFECTS_FAILED : !changed ? EFFECTS_CHANGED : write_next(t.data, t.size) ? EFFECTS_LOAD : EFFECTS_FAILED;
    free(t.data);
    int e = marked_effect(), s = list.slot;
    if (answer == EFFECTS_LOAD && choice && e >= 0) {
        slots[s].used = 1;                   // until the script saves them again
        slots[s].effect = e;
        slots[s].id = effects[e].id;
        copy(slots[s].name, NAME, effects[e].name, strlen(effects[e].name));
        slots[s].now = list.item < effects[e].presets.count ? list.item : -1;
        slots[s].wanted = -1;
        slots[s].edited = 0;
    }
    for (int i = 0; i < SLOTS && answer == EFFECTS_LOAD; i++) {
        if (choice || slots[i].wanted < 0) continue;
        slots[i].now = slots[i].wanted;      // until the script saves them again
        slots[i].wanted = -1;
        slots[i].edited = 0;
    }
    return answer;
}

// A rack is loaded as it is.
static int take_rack(const Entry *rack) {
    char *data = read_file(rack->path);
    int good = data && write_next(data, strlen(data));
    free(data);
    return good ? EFFECTS_LOAD : EFFECTS_FAILED;
}

static int choose(void) {
    if (list.group == RACK) {
        if (list.side && list.row < list.racks.count) return take_rack(&list.racks.entry[list.row]);
        go_in();
        return EFFECTS_OPENED;
    }
    return row_count() > 1 ? EFFECTS_SAVE : EFFECTS_OPENED;
}

// Carry out a command. Returns an answer, or 0.
static int carry_out(char command, int a, int b) {
    if (command == 'O') {
        open_list(a);
        return EFFECTS_GROUP + list.group;
    } else if (command == 'X') {
        memset(slots, 0, sizeof slots);
        for (int i = 0; i < SLOTS; i++) slots[i].effect = slots[i].now = slots[i].wanted = -1;
        unknown = 1;
    } else if (command == 'N') {
        if (!effects) find_effects();
        return read_slots();
    } else if (command == 'K') {
        turn_preset(a, b);
    } else if (command == 'G') {
        if (!a || list.open) return make_change(a);
        return EFFECTS_FAILED;
    } else if (command == 'C') {
        list.open = 0;
    } else if (list.open) {
        if (command == 'T') move_in_list(a);
        else if (command == 'F' && a >= 0 && a < GROUPS) return open_group(a), EFFECTS_GROUP + a;
        else if (command == 'R') go_in();
        else if (command == 'L') return go_back() ? 0 : EFFECTS_CLOSED;
        else if (command == 'P') return choose();
    }
    return 0;
}

// ---------------------------------------------------------------- the thread
#define QUEUE 64
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t arrived = PTHREAD_COND_INITIALIZER;
static struct { char command; signed char a, b; } queue[QUEUE];
static int queued;
static int answers[2] = {-1, -1};            /* a pipe */

static void *run(void *unused) {
    (void)unused;
    for (;;) {
        pthread_mutex_lock(&lock);
        while (queued == 0) pthread_cond_wait(&arrived, &lock);
        char command = queue[0].command;
        int a = queue[0].a, b = queue[0].b;
        memmove(queue, queue + 1, (size_t)--queued * sizeof queue[0]);
        int last = queued == 0;
        pthread_mutex_unlock(&lock);
        unsigned char answer = (unsigned char)carry_out(command, a, b);
        if (last) {                          // while more commands wait, the next one shows it
            show_slots();
            if (list.open) show_list();
        }
        if (answer && write(answers[1], &answer, 1) != 1) logf_("effects: answer lost");
    }
    return NULL;
}

int effects_start(void) {
    pthread_t thread;
    if (!load_zlib()) return 0;
    if (mkdir(EFFECTS_FOLDER, 0700) != 0 && errno != EEXIST) return 0;
    if (pipe2(answers, O_CLOEXEC | O_NONBLOCK) != 0) return 0;
    carry_out('X', 0, 0);
    list.folder = -1;
    if (pthread_create(&thread, NULL, run, NULL) == 0) return 1;
    close(answers[0]);
    close(answers[1]);
    answers[0] = answers[1] = -1;
    return 0;
}

void effects_command(const unsigned char *bytes, unsigned n) {
    if (answers[0] < 0 || n < 1 || n > 3) return;
    int a = n > 1 ? bytes[1] - 64 : 0, b = n > 2 ? bytes[2] - 64 : 0;
    pthread_mutex_lock(&lock);
    if (queued < QUEUE) {
        queue[queued].command = (char)bytes[0];
        queue[queued].a = (signed char)a;
        queue[queued].b = (signed char)b;
        queued++;
        pthread_cond_signal(&arrived);
    } else {
        logf_("effects: too many commands");
    }
    pthread_mutex_unlock(&lock);
}

int effects_fd(void) { return answers[0]; }
int effects_answer(void) {
    unsigned char answer = 0;
    return answers[0] >= 0 && read(answers[0], &answer, 1) == 1 ? answer : 0;
}
