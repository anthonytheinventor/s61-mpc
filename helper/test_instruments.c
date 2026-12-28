// Tests instruments.c on a PC with a folder that looks like an MPC's drives. Run helper/test.sh.
#include "library.c"
#include "instruments.c"
#include "notes.c"
#include <fcntl.h>
#include <unistd.h>

static char shown[SLOT_COUNT][SLOT_SIZE];
void display_set(unsigned slot, const char *text, unsigned length) {
    if (slot >= SLOT_COUNT) abort();
    copy(shown[slot], SLOT_SIZE, text, length);
}
void logf_(const char *fmt, ...) { (void)fmt; }

static int expect(const char *name, int ok) {
    printf("%s  %s\n", ok ? "ok  " : "FAIL", name);
    return !ok;
}
static int is(int slot, const char *t) {
    if (strcmp(shown[slot], t) == 0) return 1;
    printf("      slot %d shows \"%s\" instead of \"%s\"\n", slot, shown[slot], t);
    return 0;
}

static void put_file(const char *path, const char *content, int packed) {
    char folder[PATH_MAX];
    copy(folder, sizeof folder, path, strlen(path));
    for (char *p = strchr(folder, '/'); p; p = strchr(p + 1, '/')) { *p = 0; mkdir(folder, 0700); *p = '/'; }
    void *f = gz_open(path, packed ? "wb" : "wbT");
    gz_write(f, content, (unsigned)strlen(content));
    gz_close(f);
}
static void instrument(const char *folder, const char *file, const char *plugin) {
    char path[PATH_MAX], text[2000];
    snprintf(path, sizeof path, "root/usr/share/Akai/Content/Synths/%s/Presets/%s.xpl", folder, file);
    snprintf(text, sizeof text, "<pluginstate>\n  <PLUGIN %s uid=\"41\" manufacturer=\"AIR\"/>\n  <state>1.A</state>\n</pluginstate>\n", plugin);
    put_file(path, text, 0);
}
#define XML(type, samples) "<?xml version=\"1.0\"?>\n\n<MPCVObject>\n  <Program type=\"" type "\">\n    <ProgramName>x</ProgramName>\n" samples "  </Program>\n</MPCVObject>\n"
#define SAMPLE(name) "<SampleName>" name "</SampleName><SampleFile></SampleFile>\n"
#define JSON(type, samples) "ACVS\n3.11.0.12\nSerialisableProgramData\njson\nLinux\n{\n  \"data\": {\n    \"version\": 6,\n    \"name\": \"x\",\n    \"type\": " type ",\n    \"drum\": {" samples "}\n  }\n}\n"
#define PACK "root/storage/Expansions/"

static int send(char letter, int value) {
    int answer = instruments_command(letter, value);
    instruments_show();
    return answer;
}
static void finish(void) { while (instruments_work()) {} }
static int told_number;
static const char *told(void) {
    static char path[PATH_MAX];
    char *hex = read_file(PATH_FILE);
    size_t n = 0;
    for (unsigned c; hex && sscanf(hex + 8 + 4 * n, "\\%3u", &c) == 1;) path[n++] = (char)c;
    path[n] = 0;
    const char *after = hex ? strrchr(hex, ',') : NULL;
    told_number = after ? atoi(after + 1) : -1;
    free(hex);
    unlink(PATH_FILE);
    return path;
}
static int tells(const char *path) {
    const char *t = told();
    if (strcmp(t, path) == 0) return 1;
    printf("      told \"%s\" instead of \"%s\"\n", t, path);
    return 0;
}

// projects.lua with its numbers as letters again.
static char *projects_text(void) {
    char *text = read_file(PROJECTS_FILE), *to = text;
    if (!text) return strdup("");
    unlink(PROJECTS_FILE);
    for (const char *p = text; *p;) {
        unsigned c;
        if (*p == '\\' && sscanf(p + 1, "%3u", &c) == 1) { *to++ = (char)c; p += 4; }
        else *to++ = *p++;
    }
    *to = 0;
    return text;
}

int main(void) {
    char folder[] = "/tmp/s61instrumentsXXXXXX";
    int bad = 0;
    if (!mkdtemp(folder) || chdir(folder) != 0 || !load_zlib()) return 1;
    mkdir(EFFECTS_FOLDER, 0700);
    instrument("AIR - MPC - TubeSynth", "000-Init", "name=\"TubeSynth\" format=\"MPC\" file=\"MPC:TubeSynth\" isInstrument=\"1\"");
    instrument("AIR - MPC - Bassline", "000-Acid", "name=\"Bassline\" format=\"MPC\" file=\"MPC:Bassline\" isInstrument=\"1\"");
    instrument("AIR - MPC - Bassline", "001-Deep & Low", "name=\"Bassline\" format=\"MPC\" file=\"MPC:Bassline\" isInstrument=\"1\"");
    instrument("AIR - MPC - DrumSynth Kick", "000-Init", "name=\"DrumSynth Kick\" format=\"MPC\" file=\"MPC:DrumSynth Kick\" isInstrument=\"1\"");
    instrument("AIR - MPC - AIR Reverb", "000-Init", "name=\"AIR Reverb\" format=\"MPC\" file=\"MPC:AIR Reverb\" isInstrument=\"0\"");
    instrument("AIR - MPC - AIR Compressor", "000-Init", "name=\"AIR Compressor\" format=\"MPC\" file=\"MPC:AIR Compressor\" isInstrument=\"1\"");
    put_file("root/media/My Card/VST2 Plugins/me - VST - Keys/plugin.json", "{\"name\": \"Keys \\\"A\\\" & B\", \"manufacturer\": \"me <x>\", \"kind\": \"instrument\", \"uid\": \"AcKy\"}", 0);
    put_file("root/media/My Card/VST2 Plugins/me - VST - Wob/plugin.json", "{\"name\": \"Wob\", \"manufacturer\": \"me\", \"kind\": \"effect\", \"uid\": \"AcWb\"}", 0);

    // The notes and automation of a clip. The file is as the MPC 3.11 writes it, without what is not read.
#define NOTE(time, n, v, more) "{\"version\": 2, \"time\": " time ", \"type\": 3, \"muted\": false, \"invented\": false, \"note\": {\"note\": " n ", \"velocity\": " v ", \"length\": 240, \"probability\": 90, \"ratchet\": 2, \"modifierValue0\": 0.5, \"modifierActiveState0\": " more "}}"
#define CLIP(key, events) "{\"key\": " key ", \"value\": {\"startPulses\": 0, \"endPulses\": 7680, \"loopStartPulses\": 0, \"loopEndPulses\": 3840, \"eventList\": {\"events\": [" events "]}, " \
    "\"timeSignatureList\": {\"timeSignatures\": [{\"beatsPerBar\": 3, \"beatLength\": 960, \"barStart\": 0}]}}}"
#define AUTOMATION(time, value, invented) "{\"time\": " time ", \"type\": 2, \"invented\": " invented ", \"automation\": {\"note\": 257, \"value\": " value ", \"parameter\": 7}}"
    static const char track[] = "ACVS\n3.11.0.12\nSerialisableTrackData\njson\nLinux\n{\"data\": {\"name\": \"x\", \"program\": {\"type\": 0, \"customisable\": {\"mapping\": "
        "[{\"parameterIndex\": \"0 0 0\", \"automationIndex\": 3, \"value\": 0.0, \"name\": \"A \\\"1\\\"\"}]}, \"padNoteMap\": {\"noteForPad\": {\"value0\": 36, \"value1\": 38}}}, "
        "\"arrangementClipMap\": [" CLIP("0", "") ", " CLIP("1", "") ", " CLIP("2", NOTE("0", "60", "0.5", "false")) "], "
        "\"sharedClipMap\": [" CLIP("70", NOTE("960", "61", "0.30000001192092896", "true") ", " AUTOMATION("0", "0.75", "true") ", {\"time\": 5, \"type\": 9}") "]}}";
    notes_start();
    bad += expect("no track file", notes_command(0) == NOTES_FAILED && access(NOTES_FILE, F_OK) != 0);
    put_file(TRACK_FILE, track, 1);
    char *lua = notes_command(70) == NOTES_READ ? read_file(NOTES_FILE) : NULL;
    bad += expect("a clip's notes", lua && strstr(lua, "{type=0,pads={36,38,-1,") && strstr(lua, "names={3,\"\\065\\032\\034\\049\\034\",}") &&
        strstr(lua, "clips={{key=70,from=0,to=7680,loopFrom=0,loopTo=3840,beats=3,beat=960,\nnotes={960,61,0.30000001192092896,240,90,2,\"0=0.5;\",\n}") &&
        strstr(lua, "automation={0,2,257,7,0.75,1,\n},others=1}") && access(TRACK_FILE, F_OK) != 0);
    free(lua);
    put_file(TRACK_FILE, track, 1);
    lua = notes_command(0) == NOTES_READ ? read_file(NOTES_FILE) : NULL;
    bad += expect("the arrangement's sequences", lua && strstr(lua, "{key=0,") && !strstr(lua, "{key=1,") && strstr(lua, "{key=2,") && strstr(lua, "0,60,0.5,240,90,2,0,\n"));
    free(lua);
    // Modifiers: two at once, pan without level, one without a name, a muted note.
    static const struct { const char *event, *want; } kinds[] = {
        {"\"muted\": false, \"note\": {\"note\": 60, \"velocity\": 1, \"length\": 9, \"modifierValue2\": 0.25, \"modifierActiveState2\": true, \"modifierValue14\": 1e-05, \"modifierActiveState14\": true, \"EnumCerealisationWrapper(selectedModifierType)\": \"Cutoff\"}", "0,60,1,9,100,1,\"14=1e-05;2=0.25;\",\n"},
        {"\"muted\": false, \"note\": {\"note\": 60, \"velocity\": 1, \"length\": 9, \"modifierValue2\": 0.25, \"modifierActiveState2\": true, \"EnumCerealisationWrapper(selectedModifierType)\": \"Tuning (coarse)\"}", "0,60,1,9,100,1,2,\n"},
        {"\"muted\": false, \"note\": {\"note\": 60, \"velocity\": 1, \"length\": 9, \"modifierValue15\": 0.5, \"modifierActiveState15\": true}", "0,60,1,9,100,1,2,\n"},
        {"\"muted\": false, \"note\": {\"note\": 60, \"velocity\": 1, \"length\": 9, \"modifierValue5\": 0.5, \"modifierActiveState5\": true}", "0,60,1,9,100,1,2,\n"},
        {"\"muted\": false, \"note\": {\"note\": 60, \"velocity\": 1, \"length\": 9, \"modifierValue5\": 0.5, \"modifierActiveState5\": true, \"modifierValue6\": 1.0, \"modifierActiveState6\": true, \"EnumCerealisationWrapper(selectedModifierType)\": \"Level\"}", "0,60,1,9,100,1,\"5=0.5;6=1.0;\",\n"},
        {"\"muted\": false, \"note\": {\"note\": 60, \"velocity\": 1, \"length\": 9, \"modifierValue11\": 0.5, \"modifierActiveState11\": true}", "0,60,1,9,100,1,2,\n"},
        {"\"muted\": true, \"note\": {\"note\": 60, \"velocity\": 1, \"length\": 9, \"modifierValue2\": 0.5, \"modifierActiveState2\": true}", "0,60,1,9,100,1,1,\n"},
    };
    for (size_t i = 0; i < sizeof kinds / sizeof *kinds; i++) {
        char one[2000];
        snprintf(one, sizeof one, "ACVS\n{\"data\": {\"program\": {\"type\": 3}, \"arrangementClipMap\": [], \"sharedClipMap\": [{\"key\": 70, \"value\": {\"startPulses\": 0, \"endPulses\": 7680, "
            "\"eventList\": {\"events\": [{\"time\": 0, \"type\": 3, %s}]}}}]}}", kinds[i].event);
        put_file(TRACK_FILE, one, 1);
        lua = notes_command(70) == NOTES_READ ? read_file(NOTES_FILE) : NULL;
        bad += expect("a note's modifiers", lua && strstr(lua, kinds[i].want));
        free(lua);
    }
    put_file(TRACK_FILE, track, 1);
    bad += expect("no such clip", notes_command(3) == NOTES_FAILED && access(NOTES_FILE, F_OK) != 0);
    char *half = strdup(track);
    half[sizeof track - 40] = 0;
    put_file(TRACK_FILE, half, 1);
    bad += expect("half a file", notes_command(70) == NOTES_FAILED);
    free(half);

    // Instruments.
    bad += expect("the instruments open", send('I', 0) == INSTRUMENTS_TAB + SYNTH && instruments_open());
    bad += expect("sorted, without effects", is(S_FX_LIST, "Bassline") & is(S_FX_LIST + 1, "TubeSynth") & is(S_FX_LIST + 2, "") & is(S_FX_ROW, "0") & is(S_FX_LIST_SLOT, "Plugin track"));
    bad += expect("with their presets", is(S_FX_KIND, "presets") & is(S_FX_TITLE, "Bassline") & is(S_FX_NOTE, "2 PRESETS") & is(S_FX_ITEM, "Acid") & is(S_FX_ITEM + 1, "Deep & Low"));
    bad += expect("the first preset is loaded", send('P', 0) == INSTRUMENTS_LOAD && tells("root/usr/share/Akai/Content/Synths/AIR - MPC - Bassline/Presets/000-Acid.xpl"));
    bad += expect("with the number of the push", send('P', 7) == INSTRUMENTS_LOAD && told()[0] && told_number == 7);
    send('R', 0);
    send('T', 5);
    bad += expect("or the one picked", is(S_FX_SIDE, "1") & is(S_FX_PICK, "1") && send('P', 0) == INSTRUMENTS_LOAD && tells("root/usr/share/Akai/Content/Synths/AIR - MPC - Bassline/Presets/001-Deep & Low.xpl"));
    bad += expect("back out, then closed", send('L', 0) == 0 && is(S_FX_SIDE, "0") && send('L', 0) == INSTRUMENTS_CLOSED);
    bad += expect("drum synths have a tab", send('F', 1) == INSTRUMENTS_TAB + DRUMSYNTH && is(S_FX_LIST, "DrumSynth Kick") & is(S_FX_LIST + 1, ""));
    send('F', 2);
    bad += expect("the user's own have one too", is(S_FX_LIST, "Keys \"A\" & B") & is(S_FX_KIND, "plain") & is(S_FX_NOTE, "me <x>") & is(S_FX_PICK, "-1"));
    send('R', 0);
    bad += expect("without presets there is nothing to go into", is(S_FX_SIDE, "0"));
    bad += expect("a preset file is written for it", send('P', 0) == INSTRUMENTS_LOAD && tells(PRESET_FILE));
    char *xml = read_file(PRESET_FILE);
    bad += expect("with its name and id", xml && strstr(xml, "name=\"Keys &#34;A&#34; &#38; B\"") && strstr(xml, "file=\"VST:Keys &#34;") && strstr(xml, "manufacturer=\"me &#60;x&#62;\"") && strstr(xml, "uid=\"41634b79\"") && strstr(xml, "<state64>AAAAAA=="));
    free(xml);
    send('C', 0);
    bad += expect("closed", !instruments_open());
    send('I', 0);
    bad += expect("opens where it was", is(S_FX_GROUP, "2") & is(S_FX_ROW, "0"));
    send('C', 0);

    // Keygroups.
    put_file(PACK "com.x.strings/Expansion.xml", "<expansion><local/><title>Strings &amp; Co</title></expansion>", 0);
    put_file(PACK "com.x.strings/Cello.xpm", XML("Keygroup", SAMPLE("C 1") SAMPLE("C &amp; 2") SAMPLE("C 1") SAMPLE("")), 0);
    put_file(PACK "com.x.strings/C 1.wav", "1234567890", 0);
    put_file(PACK "com.x.strings/C & 2.WAV", "12345", 0);
    put_file(PACK "com.x.strings/More/alto.xpm", JSON("1", "\"sampleFile\": \"a.wav\", \"x\": 1, \"sampleFile\": \"\", \"sampleFile\": \"b.wav\""), 1);
    put_file(PACK "com.x.strings/More/alto_[ProgramData]/a.wav", "123", 0);
    put_file(PACK "com.x.strings/Kit.xpm", XML("Drum", ""), 0);
    put_file(PACK "com.x.drums/Kit.xpm", JSON("0", ""), 1);
    put_file(PACK "Bells/Bell.XPM", XML("keygroup", ""), 0);
    put_file("root/storage/MPC Documents/Mine/Lead.xty", "ACVS\n", 1);
    put_file("root/storage/MPC Documents/Top.xpm", JSON("1", ""), 1);
    put_file("root/storage/MPC Documents/Song_[ProjectData]/Inside.xpm", XML("Keygroup", ""), 0);
    put_file("root/media/My Card/Packs/Old/Organ.xpm", XML("Keygroup", ""), 0);
    put_file("root/media/My Card/Packs/Old/Kit.xpm", XML("Drum", ""), 0);
    mkdir("root/media/acvs-synths", 0700);
    mkdir("root/sdcard", 0700);
    int types_good = send('Y', 5) == INSTRUMENTS_WRITTEN && send('Y', 0) == INSTRUMENTS_WRITTEN;
    char *type_file = read_file(EFFECTS_FOLDER "/Audio.xpm");
    bad += expect("an empty track of a type", types_good && type_file && strstr(type_file, "<Program type=\"Audio\">") && access(EFFECTS_FOLDER "/Drum.xpm", R_OK) == 0);
    free(type_file);
    bad += expect("no type that there is not", send('Y', 6) == INSTRUMENTS_FAILED && send('Y', -1) == INSTRUMENTS_FAILED);
    bad += expect("the keygroups open", send('I', 1) == INSTRUMENTS_TAB + EXPANSIONS && is(S_FX_KIND, "wait") & is(S_FX_ROW, "-1"));
    finish();
    bad += expect("only expansions with keygroups", is(S_FX_LIST, "/Bells") & is(S_FX_LIST + 1, "/Strings & Co") & is(S_FX_LIST + 2, "") & is(S_FX_KIND, "folder") & is(S_FX_NOTE, "1 KEYGROUP") & is(S_FX_ITEM, "Bell"));
    send('T', 1);
    bad += expect("the marked one shows what it has", is(S_FX_NOTE, "2 KEYGROUPS") & is(S_FX_ITEM, "alto") & is(S_FX_ITEM + 1, "Cello") & is(S_FX_ITEM + 2, ""));
    bad += expect("a push opens it", send('P', 0) == INSTRUMENTS_OPENED && is(S_FX_LIST_SLOT, "Strings & Co") & is(S_FX_LIST, "alto") & is(S_FX_LIST + 1, "Cello") & is(S_FX_SIDE, "1") & is(S_FX_ROW, "0"));
    finish();
    bad += expect("samples beside a new keygroup", is(S_FX_KIND, "keygroup") & is(S_FX_ITEM, "2, 1 missing") & is(S_FX_ITEM + 1, "0.1 MB") && facts.bytes == 3);
    send('T', 9);
    finish();
    bad += expect("samples of an older one, each once", is(S_FX_TITLE, "Cello") & is(S_FX_ITEM, "2") && facts.bytes == 15);
    bad += expect("a push loads it", send('P', 0) == INSTRUMENTS_LOAD && tells("root/storage/Expansions/com.x.strings/Cello.xpm"));
    send('C', 0);
    put_file(PACK "Alpha/One.xpm", XML("Keygroup", ""), 0);
    put_file(PACK "com.x.strings/Bass.xpm", XML("Keygroup", ""), 0);
    send('I', 1);
    bad += expect("opens where it was, at once", is(S_FX_LIST_SLOT, "Strings & Co") & is(S_FX_ROW, "1") & is(S_FX_TITLE, "Cello"));
    finish();
    bad += expect("and stays there when more is found", is(S_FX_LIST + 1, "Bass") & is(S_FX_ROW, "2") & is(S_FX_TITLE, "Cello"));
    bad += expect("back to its folder", send('L', 0) == 0 && is(S_FX_LIST, "/Alpha") & is(S_FX_ROW, "2") && send('L', 0) == INSTRUMENTS_CLOSED);
    send('F', 1);
    bad += expect("folders of the user's own, without projects", is(S_FX_LIST, "/Mine") & is(S_FX_LIST + 1, "/MPC Documents") & is(S_FX_LIST + 2, ""));
    send('F', 2);
    bad += expect("the drives, without empty ones and the MPC's own", is(S_FX_LIST, "/Internal storage") & is(S_FX_LIST + 1, "/My Card") & is(S_FX_LIST + 2, "") & is(S_FX_KIND, "closed") & is(S_FX_NOTE, "DRIVE"));
    send('T', 1);
    send('R', 0);
    bad += expect("a drive opens", is(S_FX_LIST_SLOT, "My Card") & is(S_FX_LIST, "/Packs") & is(S_FX_LIST + 1, "/VST2 Plugins"));
    send('P', 0);
    send('P', 0);
    bad += expect("down to a keygroup", is(S_FX_LIST_SLOT, "Old") & is(S_FX_LIST, "Organ") & is(S_FX_LIST + 1, ""));
    bad += expect("which loads", send('P', 0) == INSTRUMENTS_LOAD && tells("root/media/My Card/Packs/Old/Organ.xpm"));
    send('C', 0);
    if (rename("root/media/My Card", "gone") != 0) return 1;
    send('I', 1);
    finish();
    bad += expect("a drive that is gone leaves the drives", is(S_FX_LIST_SLOT, "Keygroup track") & is(S_FX_LIST, "/Internal storage") & is(S_FX_LIST + 1, ""));
    send('F', 0);
    send('R', 0);
    send('C', 0);
    if (rename("root/storage/Expansions", "gone2") != 0) return 1;
    send('I', 1);
    finish();
    bad += expect("so does an expansion", is(S_FX_LIST, "") & is(S_FX_KIND, "none") & is(S_FX_LIST_SLOT, "Keygroup track") && send('P', 0) == INSTRUMENTS_OPENED);

    // Drum kits: the same lists, of the other files. What a file was is remembered from the look for keygroups.
    if (rename("gone2", "root/storage/Expansions") != 0) return 1;
    #define FACTORY_FOLDER "root/usr/share/Akai/SME0/Factory Tracks/"
    put_file(FACTORY_FOLDER "First-Kit.xtd", JSON("0", "\"sampleFile\": \"kick.wav\""), 1);
    put_file(FACTORY_FOLDER "First-Kit_[TrackData]/kick.wav", "1234567", 0);
    put_file(FACTORY_FOLDER "first-keys.xty", "ACVS\n", 1);
    put_file(PACK "com.x.drums/More/New.xpm", JSON("0", "\"sampleFile\": \"a.wav\", \"sampleFile\": \"a.wav\""), 1);
    put_file(PACK "com.x.drums/More/New_[ProgramData]/a.wav", "123", 0);
    put_file("root/storage/MPC Documents/Mine/Beat.xtd", "ACVS\n", 1);
    send('F', 0);
    send('C', 0);
    size_t known = seen_count;
    bad += expect("the kits open on tabs of their own", send('I', 2) == INSTRUMENTS_TAB + EXPANSIONS && is(S_FX_LIST_SLOT, "Drum track"));
    finish();
    bad += expect("only expansions with kits, and the MPC's own", is(S_FX_LIST, "/com.x.drums") & is(S_FX_LIST + 1, "/Factory Tracks") & is(S_FX_LIST + 2, "/Strings & Co") & is(S_FX_LIST + 3, "") & is(S_FX_NOTE, "2 KITS") & is(S_FX_ITEM, "Kit") & is(S_FX_ITEM + 1, "New"));
    bad += expect("files looked at before are not read again", seen_count == known + 1);
    send('P', 0);
    finish();
    bad += expect("an old kit", is(S_FX_LIST_SLOT, "com.x.drums") & is(S_FX_KIND, "kit") & is(S_FX_NOTE, "KIT") & is(S_FX_ITEM, "0") & is(S_FX_ITEM + 1, "-"));
    send('T', 1);
    finish();
    bad += expect("a new one with its samples, each once", is(S_FX_TITLE, "New") & is(S_FX_ITEM, "1") && facts.bytes == 3);
    bad += expect("which loads", send('P', 9) == INSTRUMENTS_LOAD && tells(PACK "com.x.drums/More/New.xpm") && told_number == 9);
    send('L', 0);
    send('T', 1);
    send('P', 0);
    finish();
    bad += expect("a track file is a kit too, with its samples", is(S_FX_LIST_SLOT, "Factory Tracks") & is(S_FX_LIST, "First-Kit") & is(S_FX_LIST + 1, "") & is(S_FX_ITEM, "1") && facts.bytes == 7);
    send('F', 1);
    bad += expect("the user's own", is(S_FX_LIST, "/Mine") & is(S_FX_LIST + 1, "") & is(S_FX_ITEM, "Beat"));
    send('F', 2);
    send('R', 0);
    send('R', 0);
    finish();
    int in_kits = is(S_FX_LIST_SLOT, "Expansions") & is(S_FX_NOTE, "FOLDER");
    send('T', 2);
    send('C', 0);
    send('I', 1);
    bad += expect("the keygroups keep their own place", in_kits && is(S_FX_GROUP, "0") & is(S_FX_LIST_SLOT, "Keygroup track"));
    send('F', 2);
    bad += expect("and start at the top of a folder", is(S_FX_LIST_SLOT, "Expansions") & is(S_FX_ROW, "0"));
    send('L', 0);
    send('L', 0);
    send('F', 0);
    send('C', 0);

    // A long kit is read in pieces: names on their edges count, and another line stops it.
    Text big = {0};
    put(&big, "ACVS\n{\"data\": {\"type\": 0,\n");
    for (int i = 0; i < 9000; i++) {
        char entry[200];
        snprintf(entry, sizeof entry, "\"sampleFile\":%*s\"Sample \\\"%d\\\" long name.wav\", \"x\": \"%0*d\",\n", i % 5, "", i % 700, i % 97 + 1, i);
        put(&big, entry);
    }
    put(&big, "}}\n");
    put_file(PACK "com.x.drums/Huge.xpm", big.data, 1);
    start_facts(PACK "com.x.drums/Huge.xpm");
    int pieces = 0;
    while (reading.path[0]) read_facts_on(), pieces++;
    bad += expect("a long kit is read in pieces", facts.samples == 700 && pieces == (int)(big.size / PIECE) + 2);
    free(big.data);
    start_facts(PACK "com.x.drums/Huge.xpm");
    read_facts_on();
    start_facts(PACK "com.x.drums/More/New.xpm");
    while (reading.path[0]) read_facts_on();
    bad += expect("another line stops that", facts.samples == 1 && strstr(facts.path, "New.xpm"));
    start_facts(PACK "com.x.drums/Huge.xpm");
    send('C', 0);
    bad += expect("so does closing the list", !reading.file && !reading.path[0]);
    if (rename("root/storage/Expansions", "gone2") != 0) return 1;

    // What is found while the user looks goes above the line marked. A push means the one on the screen.
    put_file(PACK "Mid/M.xpm", XML("Keygroup", ""), 0);
    put_file(PACK "Early/E.xpm", XML("Keygroup", ""), 0);
    put_file(PACK "Early/Folder.xty/Inside.xpm", XML("Keygroup", ""), 0);
    put_file(PACK "Early/Broken.xpm", "\x1f\x8b\x08nonsense", 0);
    for (int i = 0; i < 2 * KINDS; i++) clear_place(&places[i / 2][i % 2]);
    looked = 0;
    send('C', 0);
    send('I', 1);
    found_file(KEYGROUPS, PACK "Mid", EXPANSIONS, PACK "Mid/M.xpm");
    instruments_show();
    found_file(KEYGROUPS, PACK "Early", EXPANSIONS, PACK "Early/E.xpm");
    bad += expect("a push opens the folder on the screen", is(S_FX_TITLE, "Mid") && send('P', 0) == INSTRUMENTS_OPENED && is(S_FX_LIST_SLOT, "Mid"));
    look_on();
    send('C', 0);
    bad += expect("no folder stays open with the list closed", !look.dir && !look.count && !look.running && !shown_place(0)->count);
    size_t before = seen_count;
    send('I', 1);
    finish();
    bad += expect("a folder is no keygroup, whatever its name", is(S_FX_LIST, "/Early") & is(S_FX_NOTE, "2 KEYGROUPS") & is(S_FX_ITEM + 1, "Inside"));
    bad += expect("a file that cannot be read is tried again", seen_count == before + 3);
    send('F', 2);
    send('R', 0);
    send('R', 0);
    clear_list(&disks.rows);
    disks.dir = opendir(disks.path[disks.depth - 1]);               // as if it were a slow one
    instruments_show();
    bad += expect("a big folder shows that it is being read", is(S_FX_KIND, "wait") & is(S_FX_ROW, "-1") && send('P', 0) == INSTRUMENTS_OPENED);
    finish();
    bad += expect("and then what is in it", !disks.dir && is(S_FX_LIST_SLOT, "Expansions") & is(S_FX_LIST, "/Early") & is(S_FX_ROW, "0"));
    send('F', 0);
    if (rename("root/storage/Expansions", "gone3") != 0) return 1;

    // Before the MPC opened a project, its file tells of the time before.
    put_file("root/data/Settings/MPC/CurrentProject", "<VALUE name=\"lastProjectPath\" val=\"/sdcard/Songs/808.xpj\"/>", 0);
    projects_start();

    // Projects: the newest first, each with a free name for a new version.
    const char *const songs[] = {"root/sdcard/Songs/Alpha.xpj", "root/sdcard/Songs/Alpha 2.xpj", "root/storage/MPC Documents/Projects/Old & \"new\".xpj"};
    for (int i = 0; i < 3; i++) {
        put_file(songs[i], "x", 0);
        struct timespec at[2] = {{1700000000 + i * 60, 0}, {1700000000 + i * 60, 0}};
        if (utimensat(AT_FDCWD, songs[i], at, 0) != 0) return 1;
    }
    put_file("root/sdcard/Songs/Alpha 2_[ProjectData]/Kick.xpj", "x", 0);
    put_file("root/sdcard/Songs/Alpha 7_[ProjectData]/Kick.wav", "x", 0);
    put_file("root/sdcard/Songs/Alphabet 9.xpj", "x", 0);
    put_file("root/sdcard/Songs/808.xpj", "x", 0);
    int listed = send('J', 0) == PROJECTS_THERE;
    char *all = projects_text();
    const char *first = strstr(all, "\"Alphabet 9\""), *second = strstr(all, "\"Old & \"new\"\""), *third = strstr(all, "\"Alpha 2\""), *last = strstr(all, "\"Alpha\"");
    bad += expect("the newest projects come first", listed && first && second && third && last && first < second && second < third && third < last && !strstr(all, "Kick"));
    bad += expect("the next version is one that nothing has", third && strstr(third, "\"/sdcard/Songs/Alpha 8.xpj\"") < last && last && strstr(last, "\"/sdcard/Songs/Alpha 8.xpj\""));
    bad += expect("a number is only a version after a name", strstr(all, "\"/sdcard/Songs/808 2.xpj\"") && strstr(all, "\"/sdcard/Songs/Alphabet 10.xpj\"") && strstr(all, "new\" 2.xpj\""));
    bad += expect("an old note of the open project does not count", !strstr(all, "now =") && !strstr(all, "unsaved"));
    free(all);
    put_file("root/data/Settings/MPC/CurrentProject", "<VALUE name=\"lastProjectPath\" val=\"/storage/MPC Documents/Projects/Old &amp; &quot;new&quot;.xpj\"/>", 0);
    struct timespec later[2] = {{1900000000, 0}, {1900000000, 0}};
    if (utimensat(AT_FDCWD, "root/data/Settings/MPC/CurrentProject", later, 0) != 0) return 1;
    send('J', 0);
    all = projects_text();
    bad += expect("the open project is told", strstr(all, "now = { \"Old & \"new\"\"") && !strstr(all, "unsaved"));
    free(all);
    put_file("root/sdcard/Songs/Full 9998.xpj", "x", 0);
    put_file("root/sdcard/Songs/Full 9999.xpj", "x", 0);
    send('J', 0);
    all = projects_text();
    const char *full = strstr(all, "\"Full 9998\"");
    bad += expect("no version rather than one that is there", full && strstr(full, "\"\" },"));
    unlink("root/sdcard/Songs/Full 9998.xpj");
    unlink("root/sdcard/Songs/Full 9999.xpj");
    free(all);
    put_file("root/data/Settings/MPC/CurrentProject", "<VALUE name=\"lastProjectPath\" val=\"\"/>", 0);
    later[0].tv_sec = later[1].tv_sec = 1900000060;
    if (utimensat(AT_FDCWD, "root/data/Settings/MPC/CurrentProject", later, 0) != 0) return 1;
    send('J', 0);
    all = projects_text();
    bad += expect("and that it has no file yet", !strstr(all, "now =") && strstr(all, "unsaved = true"));
    free(all);

    // Many of them.
    for (int i = 0; i < 1500; i++) {
        char path[PATH_MAX];
        snprintf(path, sizeof path, "root/storage/Expansions/Pack %02d/Key %04d.xpm", i % 40, i);
        put_file(path, i % 3 ? XML("Drum", "") : XML("Keygroup", ""), 0);
    }
    send('C', 0);
    send('I', 1);
    finish();
    send('T', 63);
    int rows = line_count();
    bad += expect("a scroll bar for a long list", rows == 40 && is(S_FX_ROW, "6") & is(S_FX_LIST + 6, "/Pack 39") & is(S_FX_BAR, "160 33"));

    for (int i = 0; i < 2 * KINDS; i++) clear_place(&places[i / 2][i % 2]);
    clear_list(&disks.rows);
    char command[PATH_MAX + 20];
    snprintf(command, sizeof command, "rm -r '%s'", folder);
    if (chdir("/") != 0 || system(command) != 0) return 1;
    return bad ? 1 : 0;
}
