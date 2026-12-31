// Reads the notes and automation of a clip from the file that the MPC saves a track to, and writes them as a
// Lua table for the script:
//   return { type = 0, pads = { 36, ... }, names = { 3, "Doubling", ... }, clips = { { key = 0, from = 0, to = 7680,
//     beats = 4, beat = 960, others = 0, notes = { ... }, automation = { ... } } } }
// type is the track's: 0 = drum, 1 = keygroup, 3 = plugin, 4 = MIDI. pads, only for a drum track: the note of
// each pad. names: the plugin's parameters, number and name. clips: the one clip, or each sequence with events.
// Each note is seven values: time, note, velocity, length, probability, ratchet, and its modifiers. These are 0 for
// none, a text such as "0=0.5;2=0.7" with the number and value of each, 1 for a muted note, or 2 for modifiers that
// scripts cannot set. The MPC finds a note only by a text that agrees in the modifier touched last, too, so that one
// comes last. Many notes have a modifier that is on and changes nothing. Each automation event is six: time, type, what it belongs to, parameter, value, and 1 for
// one that the MPC added itself.

#include "notes.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define READ_TRIES 20
#define READ_WAIT_US 100000

// The MPC copies the track's samples into a folder next to the file. A file with the folder's name prevents
// that: on the MPC /tmp is memory.
void notes_start(void) {
    static const char *const folders[] = {TRACK_FILE "_[TrackData]", EFFECTS_FOLDER "/track.xty_[TrackData]"};
    for (int i = 0; i < 2; i++) {
        FILE *f = fopen(folders[i], "w");
        if (f) fclose(f);
    }
}

// The first and the next item of a JSON list.
static const char *item(const char *p) {
    if (!p || *(p = space(p)) != '[') return NULL;
    p = space(p + 1);
    return *p == ']' ? NULL : p;
}
static const char *next_item(const char *p) {
    if (!(p = behind(p)) || *(p = space(p)) != ',') return NULL;
    return space(p + 1);
}

static void put_number(Text *t, long long n) {
    char s[32];
    snprintf(s, sizeof s, "%lld", n);
    put(t, s);
}
static void put_member(Text *t, const char *in, const char *name, long long otherwise) {
    put_number(t, number_at(member(in, name), otherwise));
    put(t, ",");
}
// A number with all its digits: a velocity that is a little off would make another note of it.
static void put_exact(Text *t, const char *p) {
    size_t n = p ? strspn(p, "0123456789.eE+-") : 0;
    if (n) put_n(t, p, n);
    else put(t, "0");
    put(t, ",");
}
static void put_quoted(Text *t, const char *s) {
    char hex[8];
    put(t, "\"");
    for (; *s; s++) {
        snprintf(hex, sizeof hex, "\\%03u", (unsigned char)*s);
        put(t, hex);
    }
    put(t, "\"");
}

static void put_modifiers(Text *t, const char *event, const char *note) {
    static const char *const names[16] = {"Tuning (coarse)", "Tuning (fine)", "Cutoff", "Resonance", "Filter Env Amount", "Pan", "Level",
        "Env Attack", "Env Decay", "Env Release", NULL, NULL, NULL, NULL, "Sample Layer", NULL};    // a slice cannot be found again
    const char *selected = member(note, "EnumCerealisationWrapper(selectedModifierType)");
    char name[32];
    int on = 0, last = -1, unknown = 0;
    for (int i = 0; i < 16; i++) {
        snprintf(name, sizeof name, "modifierActiveState%d", i);
        if (!true_at(member(note, name))) continue;
        on |= 1 << i;
        if (!names[i]) unknown = 1;
        else if (!selected ? i == 0 : *selected == '"' && !strncmp(selected + 1, names[i], strlen(names[i])) && selected[1 + strlen(names[i])] == '"') last = i;
    }
    if (true_at(member(event, "muted"))) {
        put(t, "1,\n");
        return;
    } else if (!on) {
        put(t, "0,\n");
        return;
    } else if (unknown || last < 0 || !(on & 1 << 5) != !(on & 1 << 6)) {    // scripts set pan and level together
        put(t, "2,\n");
        return;
    }
    put(t, "\"");
    for (int k = 0; k <= 16; k++) {
        int i = k == 16 ? last : k;
        if (!(on & 1 << i) || k == last) continue;
        snprintf(name, sizeof name, "modifierValue%d", i);
        const char *value = member(note, name);
        put_number(t, i);
        put(t, "=");
        put_n(t, value ? value : "0", value ? strspn(value, "0123456789.eE+-") : 1);
        put(t, ";");
    }
    put(t, "\",\n");
}

static void put_clip(Text *t, long long key, const char *clip) {
    static const char *const places[][2] = {{"from", "startPulses"}, {"to", "endPulses"}, {"loopFrom", "loopStartPulses"}, {"loopTo", "loopEndPulses"}};
    const char *signature = item(member(member(clip, "timeSignatureList"), "timeSignatures"));
    const char *events = item(member(member(clip, "eventList"), "events"));
    int others = 0;
    put(t, "{key=");
    put_number(t, key);
    for (int i = 0; i < 4; i++) {
        put(t, ",");
        put(t, places[i][0]);
        put(t, "=");
        put_number(t, number_at(member(clip, places[i][1]), 0));
    }
    put(t, ",beats=");
    put_number(t, number_at(member(signature, "beatsPerBar"), 4));
    put(t, ",beat=");
    put_number(t, number_at(member(signature, "beatLength"), 960));
    put(t, ",\nnotes={");
    for (const char *e = events; e; e = next_item(e)) {
        const char *note = member(e, "note");
        if (!note) continue;
        put_member(t, e, "time", 0);
        put_member(t, note, "note", 0);
        put_exact(t, member(note, "velocity"));
        put_member(t, note, "length", 1);
        put_member(t, note, "probability", 100);
        put_member(t, note, "ratchet", 1);
        put_modifiers(t, e, note);
    }
    put(t, "},\nautomation={");
    for (const char *e = events; e; e = next_item(e)) {
        const char *automation = member(e, "automation");
        if (!automation) {
            others += member(e, "note") == NULL;
            continue;
        }
        put_member(t, e, "time", 0);
        put_member(t, e, "type", 0);
        put_member(t, automation, "note", 0);
        put_member(t, automation, "parameter", 0);
        put_exact(t, member(automation, "value"));
        put(t, true_at(member(e, "invented")) ? "1,\n" : "0,\n");
    }
    put(t, "},others=");
    put_number(t, others);
    put(t, "},\n");
}

static void put_played(Text *t, const char *map, int arrangement) {
    static const char *const places[][2] = {{"from", "startPulses"}, {"to", "endPulses"}, {"loopFrom", "loopStartPulses"}, {"loopTo", "loopEndPulses"}};
    for (const char *p = item(map); p; p = next_item(p)) {
        const char *clip = member(p, "value");
        int count = 0;
        put(t, arrangement ? "{row=0,sequence=" : "{row=");
        put_member(t, p, "key", -1);
        for (int i = 0; i < 4; i++) {
            put(t, places[i][0]);
            put(t, "=");
            put_member(t, clip, places[i][1], 0);
        }
        put(t, "notes={");
        for (const char *e = item(member(member(clip, "eventList"), "events")); e; e = next_item(e)) {
            const char *note = member(e, "note");
            count++;
            if (!note || true_at(member(e, "muted"))) continue;
            put_member(t, e, "time", 0);
            put_member(t, note, "note", 0);
            put_member(t, note, "length", 1);
        }
        put(t, "},count=");
        put_number(t, count);
        put(t, "},\n");
    }
}

void notes_play(const char *track) {
    unlink(PLAY_FILE);
    if (!track) return;
    Text t = {0};
    put(&t, number_at(member(member(track, "program"), "type"), -1) == 0 ? "return {drum=true,clips={\n" : "return {drum=false,clips={\n");
    put_played(&t, member(track, "arrangementClipMap"), 1);
    put_played(&t, member(track, "sharedClipMap"), 0);
    put(&t, "}}\n");
    FILE *f = t.failed ? NULL : fopen(PLAY_FILE ".new", "w");
    int good = f && fwrite(t.data, 1, t.size, f) == t.size;
    if (f && fclose(f) != 0) good = 0;
    if (!good || rename(PLAY_FILE ".new", PLAY_FILE) != 0) logf_("notes: cannot write what plays");
    free(t.data);
}

int notes_command(int row) {
    unlink(NOTES_FILE);
    char *file = NULL;
    const char *data = NULL;
    // The MPC can still be writing the file when it says that it is done.
    struct stat before = {0}, now;
    for (int tries = 0; tries < READ_TRIES && !data; tries++) {
        if (tries) usleep(READ_WAIT_US);
        if (stat(TRACK_FILE, &now) != 0 || same_file(&before, &now)) continue;
        before = now;
        free(file);
        file = read_file(TRACK_FILE);
        data = file ? strchr(file, '{') : NULL;
        if (data && !behind(data)) data = NULL;                 // cut off
    }
    unlink(TRACK_FILE);
    data = member(data, "data");
    const char *program = member(data, "program");
    Text t = {0};
    put(&t, "return {type=");
    long long type = number_at(member(program, "type"), -1);
    put_number(&t, type);
    if (type == 0) {
        const char *pads = member(member(program, "padNoteMap"), "noteForPad");
        put(&t, ",pads={");
        for (int i = 0; i < 128; i++) {
            char name[32];
            snprintf(name, sizeof name, "value%d", i);
            put_member(&t, pads, name, -1);
        }
        put(&t, "}");
    }
    put(&t, ",\nnames={");
    for (const char *p = item(member(member(program, "customisable"), "mapping")); p; p = next_item(p)) {
        char name[NAME];
        string_at(member(p, "name"), name, sizeof name);
        long long number = number_at(member(p, "automationIndex"), -1);
        if (number < 0 || !name[0]) continue;
        put_number(&t, number);
        put(&t, ",");
        put_quoted(&t, name);
        put(&t, ",");
    }
    put(&t, "},\nclips={");
    int found = 0;
    for (const char *p = item(member(data, row ? "sharedClipMap" : "arrangementClipMap")); p; p = next_item(p)) {
        long long key = number_at(member(p, "key"), -1);
        const char *clip = member(p, "value");
        if (row && key != row) continue;                        // of the arrangement those of all sequences, also the empty ones
        put_clip(&t, key, clip);
        found++;
    }
    put(&t, "}}\n");
    FILE *f = found && !t.failed ? fopen(NOTES_FILE ".new", "w") : NULL;
    int good = f && fwrite(t.data, 1, t.size, f) == t.size;
    if (f && fclose(f) != 0) good = 0;
    good = good && rename(NOTES_FILE ".new", NOTES_FILE) == 0;
    if (!good) logf_("notes: %s", file ? "no such clip in the file" : "no file");
    free(t.data);
    free(file);
    return good ? NOTES_READ : NOTES_FAILED;
}
