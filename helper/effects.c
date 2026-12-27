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
#include "instruments.h"
#include "library.h"
#include "screens.h"

#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#define NOW EFFECTS_FOLDER "/now.xfx"
#define NEXT EFFECTS_FOLDER "/next.xfx"
#define KEEP EFFECTS_FOLDER "/keep.xfx"
#define RACKS EFFECTS_ROOT "/usr/share/Akai/SME0/FX Racks"

#define SLOTS 4
#define ROWS 7                               /* of the list on the left screen */
#define ITEMS 6                              /* and on the right one */
#define BAR 194                              /* the height of the scroll bar */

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
    find_plugins();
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
    int answer = !good || t.failed ? EFFECTS_FAILED : !changed ? EFFECTS_CHANGED : write_file(NEXT, t.data, t.size) ? EFFECTS_LOAD : EFFECTS_FAILED;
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
    int good = data && write_file(NEXT, data, strlen(data));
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

static int any_effects(void) {
    char *data = read_file(KEEP);
    Chain c;
    int answer = data && find_chain(data, &c) ? INSTRUMENTS_NO_EFFECTS : INSTRUMENTS_FAILED;
    for (int i = 0; i < SLOTS && answer == INSTRUMENTS_NO_EFFECTS; i++)
        if (c.from[i]) answer = INSTRUMENTS_EFFECTS;
    free(data);
    return answer;
}

// Carry out a command. Returns an answer, or 0.
static int carry_out(char command, int a, int b) {
    if (command == 'E') return any_effects();
    if (command == 'I') {
        a = instruments_command(command, a);
        match_slots();                       // it has read the plugins again
        return a;
    }
    if (command == 'Y' || (instruments_open() && command == 'P')) unlink(KEEP);          // the script has it written again
    if (command == 'Y') return instruments_command(command, a);
    if (instruments_open() && strchr("TFRLPC", command)) return instruments_command(command, a);
    if (command == 'O') {
        if (instruments_open()) instruments_command('C', 0);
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
        while (queued == 0) {
            pthread_mutex_unlock(&lock);
            int more = instruments_work();
            pthread_mutex_lock(&lock);
            if (!more && queued == 0) pthread_cond_wait(&arrived, &lock);
        }
        char command = queue[0].command;
        int a = queue[0].a, b = queue[0].b;
        memmove(queue, queue + 1, (size_t)--queued * sizeof queue[0]);
        int last = queued == 0;
        pthread_mutex_unlock(&lock);
        unsigned char answer = (unsigned char)carry_out(command, a, b);
        if (last) {                          // while more commands wait, the next one shows it
            show_slots();
            if (instruments_open()) instruments_show();
            else if (list.open) show_list();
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
