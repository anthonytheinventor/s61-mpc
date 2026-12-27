// Tests instruments.c on a PC with a folder that looks like an MPC's drives. Run helper/test.sh.
#include "library.c"
#include "instruments.c"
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
    bad += expect("samples beside a new keygroup", is(S_FX_KIND, "keygroup") & is(S_FX_ITEM, "2") & is(S_FX_ITEM + 1, "0.1 MB") && facts.bytes == 3);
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

    // What is found while the user looks goes above the line marked. A push means the one on the screen.
    put_file(PACK "Mid/M.xpm", XML("Keygroup", ""), 0);
    put_file(PACK "Early/E.xpm", XML("Keygroup", ""), 0);
    put_file(PACK "Early/Folder.xty/Inside.xpm", XML("Keygroup", ""), 0);
    put_file(PACK "Early/Broken.xpm", "\x1f\x8b\x08nonsense", 0);
    for (int i = 0; i < 2; i++) clear_place(&places[i]);
    looked = 0;
    send('C', 0);
    send('I', 1);
    found_keygroup(PACK "Mid", EXPANSIONS, PACK "Mid/M.xpm");
    instruments_show();
    found_keygroup(PACK "Early", EXPANSIONS, PACK "Early/E.xpm");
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

    for (int i = 0; i < 2; i++) clear_place(&places[i]);
    clear_list(&disks.rows);
    char command[PATH_MAX + 20];
    snprintf(command, sizeof command, "rm -r '%s'", folder);
    if (chdir("/") != 0 || system(command) != 0) return 1;
    return bad ? 1 : 0;
}
