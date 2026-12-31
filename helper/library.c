// Files, the little JSON and XML that the lists need, and the plugins on this MPC. See library.h.

#define _GNU_SOURCE
#include "library.h"
#include "display.h"
#include "screens.h"

#include <dirent.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>

#define SYNTHS EFFECTS_ROOT "/usr/share/Akai/Content/Synths"
#define DRIVES EFFECTS_ROOT "/media"
#define FILE_MAX ((size_t)32 << 20)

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
    // Sold or handed out apart from MPC OS.
    {"AIR Delay Pro", DELAY, 0}, {"AIR Ether", DELAY, 0}, {"AIR Multitap Delay", DELAY, 0}, {"AIR Reverb Pro", DELAY, 0},
    {"AIR Expander", DYNAMICS, 0}, {"Color Compressor", DYNAMICS, 0}, {"AIR Vintage Filter", FILTER, 0},
    {"AIR Visual EQ4", FILTER, 0}, {"AIR Soft Clipper", HARMONIC, 0}, {"AIR Chorus", MODULATION, 0}, {"AIR Jura Chorus", MODULATION, 0},
    {"MPC3000", VOICE, 0x41437666}, {"MPC60", VOICE, 0x41437665}, {"SP1200", VOICE, 0x41437667}, {"SP1200 ring", VOICE, 0x41437668},
};
#define KNOWN ((int)(sizeof known / sizeof known[0]))

Effect *effects, *instruments;
int effect_count, instrument_count;

// ---------------------------------------------------------------- files
// zlib is part of the MPC. Loaded by name, so that the helper still runs should it ever be missing.
static void *(*gz_open)(const char *, const char *);
static int (*gz_read)(void *, void *, unsigned), (*gz_write)(void *, const void *, unsigned), (*gz_close)(void *);

int load_zlib(void) {
    void *z = dlopen("libz.so.1", RTLD_NOW);
    if (!z) return 0;
    *(void **)&gz_open = dlsym(z, "gzopen");
    *(void **)&gz_read = dlsym(z, "gzread");
    *(void **)&gz_write = dlsym(z, "gzwrite");
    *(void **)&gz_close = dlsym(z, "gzclose");
    return gz_open && gz_read && gz_write && gz_close;
}

// The first bytes of a file, unpacked, with a 0 after them. Returns how many, or -1.
int read_start(const char *path, char *to, unsigned size) {
    void *f = gz_open(path, "rb");
    int n = f ? gz_read(f, to, size - 1) : -1;
    if (f) gz_close(f);
    to[n < 0 ? 0 : n] = 0;
    return n;
}

char *read_file(const char *path) {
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

// Whether nobody has written to a file since the last look.
int same_file(const struct stat *a, const struct stat *b) {
    return a->st_ino == b->st_ino && a->st_size == b->st_size && a->st_mtim.tv_sec == b->st_mtim.tv_sec &&
           a->st_mtim.tv_nsec == b->st_mtim.tv_nsec;
}

void *open_packed(const char *path) { return gz_open(path, "rb"); }
int read_packed(void *file, char *to, unsigned size) { return gz_read(file, to, size); }
int close_packed(void *file) { return gz_close(file); }

int write_file(const char *path, const char *data, size_t size) {
    void *f = gz_open(path, "wb1");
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

int write_scale(const char *path, const char *root, const char *name) {
    char next[PATH_MAX];
    if (strpbrk(root, "\\\"\n") || strpbrk(name, "\\\"\n")) return 0;
    snprintf(next, sizeof next, "%s.new", path);
    FILE *f = fopen(next, "w");
    if (!f) return 0;
    fprintf(f, "return { \"%s\", \"%s\" }\n", root, name);
    return fclose(f) == 0 && rename(next, path) == 0;
}

// ---------------------------------------------------------------- text
void copy(char *to, size_t size, const char *from, size_t n) {
    if (n >= size) n = size - 1;
    memcpy(to, from, n);
    to[n] = 0;
}

void put_n(Text *t, const char *s, size_t n) {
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
void put(Text *t, const char *s) { put_n(t, s, strlen(s)); }
void put_string(Text *t, const char *s) {         /* as JSON */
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
void show(int slot, const char *t) {
    char out[SLOT_SIZE];
    unsigned n = 0;
    for (const unsigned char *p = (const unsigned char *)t; *p && n < sizeof out - 1; p++) {
        if (*p < 128) out[n++] = (char)*p;
        else if ((*p == 0xC2 || *p == 0xC3) && (p[1] & 0xC0) == 0x80) { out[n++] = (char)(*p << 6 | (p[1] & 0x3F)); p++; }
        else if (*p >= 0xC0) out[n++] = '?';
    }
    display_set((unsigned)slot, out, n);
}
void show_number(int slot, int value) {
    char t[16];
    snprintf(t, sizeof t, "%d", value);
    show(slot, t);
}

// ---------------------------------------------------------------- JSON, as little of it as this needs
const char *space(const char *p) {
    while (*p == ' ' || *p == '\n' || *p == '\r' || *p == '\t') p++;
    return p;
}
// Behind the value that starts at p, or NULL if it does not end.
const char *behind(const char *p) {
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
const char *member(const char *p, const char *name) {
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
long long number_at(const char *p, long long otherwise) { return p && (*p == '-' || (*p >= '0' && *p <= '9')) ? strtoll(p, NULL, 10) : otherwise; }
int true_at(const char *p) { return p && strncmp(p, "true", 4) == 0; }
void string_at(const char *p, char *to, size_t size) {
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

// ---------------------------------------------------------------- the effects there are
int is_folder(const char *path) {
    struct stat s;
    return stat(path, &s) == 0 && S_ISDIR(s.st_mode);
}

void clear_list(List *l) {
    for (int i = 0; i < l->count; i++) { free(l->entry[i].name); free(l->entry[i].path); }
    free(l->entry);
    *l = (List){0};
}

static int by_path(const void *a, const void *b) { return strcmp(((const Entry *)a)->path, ((const Entry *)b)->path); }

// The files in a folder with this ending, or its folders if there is none, in the order of their names,
// which start with a number that is not shown. deeper: also those one folder further in.
void read_list(List *l, const char *folder, const char *ending, int deeper) {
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

List *presets_of(Effect *e) {
    if (!e->have_presets) {
        char path[PATH_MAX];
        if ((size_t)snprintf(path, sizeof path, "%s/Presets", e->folder) < sizeof path) read_list(&e->presets, path, ".xpl", 1);
        e->have_presets = 1;
    }
    return &e->presets;
}

void unescape(char *to, size_t size, const char *from, const char *end) {
    static const struct { const char *code, c; } codes[] = {{"&amp;", '&'}, {"&lt;", '<'}, {"&gt;", '>'}, {"&quot;", '"'}, {"&apos;", '\''}};
    size_t out = 0;
    for (; from < end && out < size - 1; from++) {
        char c = *from;
        for (size_t i = 0; c == '&' && i < sizeof codes / sizeof codes[0]; i++) {
            size_t code = strlen(codes[i].code);
            if (strncmp(from, codes[i].code, code) == 0) { c = codes[i].c; from += code - 1; break; }
        }
        to[out++] = c;
    }
    to[out] = 0;
}

// An attribute of the PLUGIN element of a preset file.
static int attribute(const char *xml, const char *name, char *to, size_t size) {
    const char *p = strstr(xml, "<PLUGIN"), *end = p ? strchr(p, '>') : NULL;
    size_t n = strlen(name);
    to[0] = 0;
    while (p && end && (p = strstr(p + 1, name)) != NULL && p < end) {
        if (p[-1] != ' ' || p[n] != '=' || p[n + 1] != '"') continue;
        const char *close = strchr(p + n + 2, '"');
        unescape(to, size, p + n + 2, close ? close : p + n + 2);
        return 1;
    }
    return 0;
}

static void add_to(Effect **all, int *count, const Effect *e) {
    for (int i = 0; i < *count; i++)
        if ((*all)[i].id == e->id && strcmp((*all)[i].name, e->name) == 0) return;
    Effect *more = realloc(*all, (size_t)(*count + 1) * sizeof *more);
    if (!more) return;
    *all = more;
    more[(*count)++] = *e;
}

static int group_of(const char *name) {
    for (int i = 0; i < KNOWN; i++)
        if (strcmp(known[i].name, name) == 0) return known[i].group;
    return EXTERNAL;
}

// Where an effect of the MPC's that is not in the table belongs, as far as its name tells.
static int group_by_words(const char *name) {
    static const struct { const char *word; int group; } words[] = {
        {"vocal", VOICE}, {"reverb", DELAY}, {"delay", DELAY}, {"echo", DELAY}, {"compressor", DYNAMICS}, {"limiter", DYNAMICS},
        {"expander", DYNAMICS}, {"gate", DYNAMICS}, {"maximizer", DYNAMICS}, {"channel strip", DYNAMICS}, {"filter", FILTER}, {" eq", FILTER},
        {"distortion", HARMONIC}, {"clip", HARMONIC}, {"saturat", HARMONIC}, {"chorus", MODULATION}, {"flanger", MODULATION},
        {"phaser", MODULATION}, {"tremolo", MODULATION},
    };
    for (size_t i = 0; i < sizeof words / sizeof words[0]; i++)
        if (strcasestr(name, words[i].word)) return words[i].group;
    return EXTERNAL;
}

// A plugin as the MPC keeps its own: what it is stands in its presets. A few of those call an effect of
// ours an instrument, so for the ones in the table that does not count.
static void look_at_synth(const char *folder) {
    Effect e = {0};
    copy(e.folder, sizeof e.folder, folder, strlen(folder));
    List *presets = presets_of(&e);
    char *xml = presets->count > 0 ? read_file(presets->entry[0].path) : NULL;
    char id[16], kind[8] = "";
    if (xml && attribute(xml, "name", e.name, sizeof e.name) && attribute(xml, "uid", id, sizeof id) &&
        attribute(xml, "file", e.file, sizeof e.file) && attribute(xml, "format", e.format, sizeof e.format)) {
        attribute(xml, "manufacturer", e.maker, sizeof e.maker);
        attribute(xml, "isInstrument", kind, sizeof kind);
        e.id = (unsigned)strtoul(id, NULL, 16);
        e.group = group_of(e.name);
        int is_effect = e.group != EXTERNAL || strcmp(kind, "0") == 0, before = effect_count + instrument_count;
        if (e.group == EXTERNAL && strcmp(e.format, "MPC") == 0) e.group = group_by_words(e.name);
        if (is_effect) {
            add_to(&effects, &effect_count, &e);
        } else if (strcmp(kind, "1") == 0) {
            e.group = strcmp(e.format, "MPC") != 0 ? OWN : strncmp(e.name, "DrumSynth", 9) == 0 ? DRUMSYNTH : SYNTH;
            add_to(&instruments, &instrument_count, &e);
        }
        if (effect_count + instrument_count > before) presets = NULL;        // the list belongs to it now
    }
    free(xml);
    if (presets) clear_list(presets);
}

// A plugin that the user has installed.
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
        if (e.name[0] && e.id) {
            snprintf(e.file, sizeof e.file, "VST:%s", e.name);
            copy(e.folder, sizeof e.folder, folder, strlen(folder));
            if (instrument) e.group = OWN;
            if (instrument) add_to(&instruments, &instrument_count, &e);
            else add_to(&effects, &effect_count, &e);
        }
    }
    free(json);
}

void look_in(const char *folder, void (*look)(const char *)) {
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

static void forget_all(Effect **all, int *count) {
    for (int i = 0; i < *count; i++) clear_list(&(*all)[i].presets);
    free(*all);
    *all = NULL;
    *count = 0;
}

void find_plugins(void) {
    forget_all(&effects, &effect_count);
    forget_all(&instruments, &instrument_count);
    look_in(SYNTHS, look_at_synth);
    for (int i = 0; i < KNOWN; i++) {
        if (!known[i].id) continue;
        Effect e = {.id = known[i].id, .group = known[i].group, .format = "MPC", .maker = "Akai Professional", .have_presets = 1};
        copy(e.name, sizeof e.name, known[i].name, strlen(known[i].name));
        copy(e.file, sizeof e.file, known[i].name, strlen(known[i].name));
        add_to(&effects, &effect_count, &e);
    }
    look_in(DRIVES, look_at_drive);
    look_at_drive(EFFECTS_ROOT "/storage");
    look_at_drive(EFFECTS_ROOT "/sdcard");
    if (effect_count > 1) qsort(effects, (size_t)effect_count, sizeof *effects, by_group);
    if (instrument_count > 1) qsort(instruments, (size_t)instrument_count, sizeof *instruments, by_group);
}

// The first of `shown` rows, with the marked one near the middle.
int top_of(int marked, int count, int shown) {
    int top = marked - shown / 2;
    if (top > count - shown) top = count - shown;
    return top < 0 ? 0 : top;
}
