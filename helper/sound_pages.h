// The page sound: a pad of a drum track, with each graphic above the knobs that change it. Part of screens.c.
//
// From the top: F1-F8; the pad, what it plays and its layers on the left, the pages of the tab on the right; the graphic
// of knobs 1-4, or a list, on the left; the rest as fields for the encoder on the right; the knobs. A page without a
// graphic shows its other eight settings there. See S_SHAPE in screens.h for the slots.

#define GRAPH_X 8
#define GRAPH_W WAVE_COLUMNS
#define GRAPH_Y 88
#define GRAPH_H 104                          /* its middle is at 140 */
#define SOUND_Y 68                           /* under the title */
#define LIST_LINES 7
#define LIST_H 19

static void mark(int x, int y, int w, int h);
static struct wave sound_wave;
static int has_wave;
static int sound_has(const char *shape) { return strcmp(text_of(S_SHAPE), shape) == 0; }
static int sound_lists(void) { return sound_has("list") || sound_has("drive"); }

void screens_wave(const struct wave *wave) {
    has_wave = wave != NULL;
    if (wave) sound_wave = *wave;
    if (page_is("sound")) mark(sound_lists() ? SCREEN_W : 0, SOUND_Y, SCREEN_W, KNOB_Y - SOUND_Y);
}

// Part n of a slot that has several, with | between them.
static const char *part_of(int slot, int n) {
    static char parts[4][SLOT_SIZE];
    static int next;
    const char *t = text_of(slot);
    while (n-- > 0 && t) t = strchr(t, '|') ? strchr(t, '|') + 1 : NULL;
    char *out = parts[next = (next + 1) % 4];
    snprintf(out, SLOT_SIZE, "%s", t ? t : "");
    out[strcspn(out, "|")] = 0;
    return out;
}

static int layer_row(int right) {                          // the 8 layers, the one worked on in white
    const char *t = text_of(S_HINT + 1);
    if (strlen(t) < 8) return right;
    for (int i = 0; i < 8; i++) {
        int x = right - (8 - i) * 19, on_it = t[8] == '1' + i, used = t[i] != '-';
        char digit[2] = {(char)('1' + i), 0};
        tile(x, 43, 17, 18, on_it ? WHITE : used ? OUTLINE : HEADER);
        if (!used && !on_it) frame(x, 43, 17, 18, CELL_OFF);
        text(x + 8, 57, digit, F_LABEL, on_it ? BLACK : used ? WHITE : FOCUS, CENTER, 0);
    }
    text(right - 158, 57, "LAYERS", F_SMALL, LABEL, RIGHT, 0);
    return right - 205;
}

static void sound_header(void) {
    fill(0, BODY_Y, SCREEN_W, 32, HEADER);
    fill(SCREEN_W, BODY_Y, SCREEN_W, 32, HEADER);
    int x = 8, end = layer_row(474);
    const char *name = strstr(text_of(S_POPUP), "  ");     // "A01  Kick"
    if (name) {
        char pad[SLOT_SIZE];
        snprintf(pad, sizeof pad, "%.*s", (int)(name - text_of(S_POPUP)), text_of(S_POPUP));
        int w = width(F_VALUE_S, pad) + 12;
        tile(x, 41, w, 22, SELECT);
        text(x + w / 2, 58, pad, F_VALUE_S, ON_SELECT, CENTER, 0);
        x += w + 10;
        name += 2;
    }
    text(x, 58, name ? name : text_of(S_POPUP), F_VALUE_S, WHITE, LEFT, end - x);
    int free_to = 952;
    if (strncmp(text_of(S_STATUS), "----", 4) != 0) {       // recording and the like: that must not be missed
        const Status *at = status_place();
        free_to = at ? status_tags(at, is_set(S_MESSAGE)) : free_to;
    }
    if (knob_told() >= 0) {
        tell_knob(494, 57, free_to - 500);
        return;
    }
    if (is_set(S_MESSAGE)) {
        text(494, 57, text_of(S_MESSAGE), F_VALUE_S, WHITE, LEFT, free_to - 500);
        return;
    }
    if (sound_has("drive")) {
        text(494, 57, text_of(S_DRIVE + 9), F_VALUE_S, MID, LEFT, free_to - 500);
        return;
    }
    // The pages of this tab, each at its place: Page goes through them.
    x = 494;
    for (int i = 0; i < 6; i++) {
        const char *page = part_of(S_TITLE, i + 1);
        if (!page[0]) break;
        int now = number_of(S_TITLE) == i + 1, w = text(x, 57, page, F_KEY, now ? WHITE : DISABLED, LEFT, 0);
        if (now) fill(x, 64, w, 3, ACCENT);
        x += w + 22;
    }
    char track[2 * SLOT_SIZE + 2];
    snprintf(track, sizeof track, "%s %s", text_of(S_NUMBER), text_of(S_NAME));
    if (free_to - x > 60) text(free_to, 57, track, F_LABEL, LABEL, RIGHT, free_to - x);
}

// A sound on GRAPH_W columns from x on, dark outside of the start and the end.
static void draw_wave(int x) {
    const struct wave *w = &sound_wave;
    int middle = GRAPH_Y + GRAPH_H / 2, half = GRAPH_H / 2 - 2;
    for (int i = 0; i < WAVE_COLUMNS; i++) {
        int in = (w->start < 0 || i >= w->start) && (w->end < 0 || i <= w->end);
        int top = middle - w->up[i] * half / 1000, bottom = middle + w->down[i] * half / 1000;
        if (w->up[i] || w->down[i]) fill(x + i, top, 1, bottom - top + 1, in ? MID : FOCUS);
    }
    int loop = w->loop, part;                              // the MPC shows it only while its loop is being set
    if (sscanf(text_of(S_WINDOW), "%*s %*d %*d %d", &part) != 1) loop = -1;
    else if (loop < 0 && w->start >= 0 && w->end >= 0) loop = w->start + (w->end - w->start) * clamp(part, 0, 1000) / 1000;
    if (loop >= 0) {                                       // from where it repeats
        int to = w->end < 0 ? WAVE_COLUMNS : w->end;
        fill(x + loop, GRAPH_Y, 2, GRAPH_H, STEP_ON);
        if (to > loop) fill(x + loop, GRAPH_Y + 16, to - loop, 2, STEP_ON);
        int wide = width(F_SMALL, "LOOP") + 8, flag = clamp(loop, 0, WAVE_COLUMNS - wide);
        fill(x + flag, GRAPH_Y + 18, wide, 14, STEP_ON);
        text(x + flag + 4, GRAPH_Y + 29, "LOOP", F_SMALL, BLACK, LEFT, 0);
    }
    for (int k = 0; k < 2; k++) {                          // the markers: a line with a flag on the side of the sound
        int at = k ? w->end : w->start;
        if (at < 0) continue;
        const char *name = k ? "END" : "START";
        int color = k ? ACCENT : PLAYHEAD, wide = width(F_SMALL, name) + 8;
        int flag = clamp(k ? at - wide + 1 : at, 0, WAVE_COLUMNS - wide);
        fill(x + at - (at > WAVE_COLUMNS - 2), GRAPH_Y, 2, GRAPH_H, color);
        fill(x + flag, k ? GRAPH_Y + GRAPH_H - 14 : GRAPH_Y, wide, 14, color);
        text(x + flag + wide / 2, k ? GRAPH_Y + GRAPH_H - 3 : GRAPH_Y + 11, name, F_SMALL, k ? WHITE : BLACK, CENTER, 0);
    }
}

// One curve: an oscillator's, as on the MPC.
static void draw_curve(int x) {
    int middle = GRAPH_Y + GRAPH_H / 2, half = GRAPH_H / 2 - 4;
    for (int i = 0; i < WAVE_COLUMNS; i++) {
        int top = middle - sound_wave.up[i] * half / 1000, bottom = middle + sound_wave.down[i] * half / 1000;
        int y = (top + bottom) / 2, from = y < middle ? y : middle, to = y < middle ? middle : y;
        fill(x + i, from, 1, to - from, FIELD);
        fill(x + i, top - 1, i < WAVE_COLUMNS - 1 ? 2 : 1, bottom - top + 3, ACCENT);
    }
}

// What the MPC's screen shows of the sound, or why there is nothing to see.
static void draw_graph(int side) {
    int x = side * SCREEN_W + GRAPH_X;
    const char *instead = is_set(S_OPTION + 2) ? text_of(S_OPTION + 2) : strcmp(text_of(S_COPY), "0") == 0 ? "The MPC does not show the waveform now" : NULL;
    if (instead) {
        text(x + GRAPH_W / 2, GRAPH_Y + GRAPH_H / 2 + 4, instead, F_VALUE_S, MID, CENTER, 450);
        return;
    }
    fill(x, GRAPH_Y, GRAPH_W, GRAPH_H, HEADER);
    hline(x, GRAPH_Y + GRAPH_H / 2, GRAPH_W, FOCUS);
    text(x, 82, text_of(S_OPTION), F_LABEL, LABEL, LEFT, 300);
    text(x + GRAPH_W, 82, text_of(S_OPTION + 1), F_LABEL, LABEL, RIGHT, 200);
    if (!has_wave) return;
    if (text_of(S_WINDOW)[0] == 'c') draw_curve(x);
    else draw_wave(x);
}

// Lines of a list: "left|right". A leading = is a question above the answers, and on a drive a leading / a folder.
static void draw_lines(void) {
    int drive = sound_has("drive"), lines = drive ? S_DRIVE : S_CHOICE, pick = drive ? S_DRIVE + 7 : S_CHOICE_PICK, used = drive ? S_DRIVE + 10 : S_CHOICE_NOW;
    int marked = is_set(pick) ? number_of(pick) : -1, now = is_set(used) ? number_of(used) : -1, first, total;
    for (int i = 0; i < LIST_LINES; i++) {
        int y = 70 + i * LIST_H, at = i == marked;
        const char *left = part_of(lines + i, 0), *right = part_of(lines + i, 1);
        int folder = drive && left[0] == '/';
        if (!left[0]) continue;
        if (at) {
            box(6, y, 464, LIST_H - 1, FOCUS, NONE, 3, 0);
            encoder_frame(6, y - 1, 464, LIST_H + 1);
        }
        if (i == now) fill(16, y + 6, 6, 6, ACCENT);
        int question = left[0] == '=';
        if (folder) text(460, y + 14, ">", F_VALUE_S, at ? WHITE : DISABLED, RIGHT, 0);
        text(question ? 16 : 34, y + 14, left + (question || folder), F_VALUE_S, at || question ? WHITE : MID, LEFT, question ? 440 : right[0] ? 320 : 420);
        text(460, y + 13, right, F_LABEL, at ? MID : DISABLED, RIGHT, 0);
    }
    if (sscanf(text_of(drive ? S_DRIVE + 8 : S_OPTION + 3), "%d %d", &first, &total) == 2 && total > LIST_LINES) {
        int height = clamp(132 * LIST_LINES / total, 8, 132);
        fill(474, 70, 3, 132, CELL_OFF);
        fill(474, 70 + clamp((132 - height) * first / (total - LIST_LINES), 0, 132 - height), 3, height, LABEL);
    }
}

// The fields on the right, 3 in a row: "NAME|value". A leading - = does not apply now, = only tells something.
static void draw_facts(void) {
    for (int i = 0; i < 6; i++) {
        const char *name = part_of(S_CHOICE + i, 0), *value = part_of(S_CHOICE + i, 1);
        int off = name[0] == '-', plain = name[0] == '=', x = 488 + i % 3 * 156, y = 72 + i / 3 * 58;
        if (!name[0]) continue;
        if (off || plain) frame(x, y, 152, 54, off ? CELL_OFF : FOCUS);
        else tile(x, y, 152, 54, FIELD);
        text(x + 10, y + 20, name + (off || plain), F_LABEL, off ? FOCUS : LABEL, LEFT, 136);
        text(x + 10, y + 43, value, F_VALUE_S, off ? OUTLINE : plain ? MID : WHITE, LEFT, 136);
        if (is_set(S_CHOICE_PICK) && number_of(S_CHOICE_PICK) == i) encoder_frame(x, y, 152, 54);
    }
}

// The other eight settings of a page, for reading only.
static void draw_others(void) {
    int second = number_of(S_KNOB_PAGE) == 2, any = 0;
    for (int i = 0; i < COLUMNS; i++) {
        any |= is_set(S_OTHER_NAME + i);
        text(i * COLUMN + 60, 142, text_of(S_OTHER_NAME + i), F_LABEL, DISABLED, CENTER, 112);
        text(i * COLUMN + 60, 166, text_of(S_OTHER_VALUE + i), F_VALUE_S, LABEL, CENTER, 112);
    }
    if (!any) return;
    int n = text(10, 92, second ? "SETTINGS 1-8" : "SETTINGS 9-16", F_LABEL, DISABLED, LEFT, 0);
    icon(I_ARROW, 10 + n + 8, 83, DISABLED);
    for (int k = 0; k < 2; k++) {
        int x = 852 + k * 52;
        fill(x, 79, 46, 3, k == second ? ACCENT : FOCUS);
        text(x + 23, 97, k ? "9-16" : "1-8", F_SMALL, k == second ? WHITE : DISABLED, CENTER, 0);
    }
}

// The effects of a pad: each above the knob with its amount. "NAME|value".
static void draw_slots(void) {
    text(10, 88, text_of(S_HINT), F_SMALL, LABEL, LEFT, 0);
    for (int i = 0; i < COLUMNS; i++) {
        int x = i * COLUMN + 3, w = COLUMN - 6;
        const char *name = part_of(S_CHOICE + i, 0);
        if (!name[0]) continue;
        tile(x, 104, w, 66, FIELD);
        text(x + w / 2, 126, name, F_LABEL, LABEL, CENTER, w - 8);
        text(x + w / 2, 153, part_of(S_CHOICE + i, 1), F_VALUE_S, WHITE, CENTER, w - 6);
        if (is_set(S_CHOICE_PICK) && number_of(S_CHOICE_PICK) == i) encoder_frame(x, 104, w, 66);
    }
}

// The insert effects of a pad, as the Effects page has the track's.
static void effect_card(int i);
static void draw_inserts(void) {
    text(10, 91, text_of(S_HINT), F_SMALL, LABEL, LEFT, 460);
    if (strcmp(text_of(S_FX_ALL), "0") == 0) {
        box(888, 76, 62, 20, NONE, ACCENT, 3, 1);
        text(919, 91, "ALL OFF", F_LABEL, WHITE, CENTER, 0);
    }
    for (int i = 0; i < 4; i++) effect_card(i);
}

static void page_sound(void) {
    int list = sound_lists(), plain = !is_set(S_SHAPE), eight = sound_has("slots");
    page_tabs();
    sound_header();
    fill(0, SOUND_Y, CANVAS_W, KNOB_Y - SOUND_Y, PAGE);
    if (sound_has("inserts")) {
        draw_inserts();
        return;
    }
    if (plain) draw_others();
    else if (list) draw_lines();
    else if (eight) draw_slots();
    else if (sound_has("wave")) draw_graph(0);
    else envelope();
    if (list) draw_graph(1);
    else if (!plain && !eight) draw_facts();
    if (!plain && !eight && is_set(S_HINT)) {                        // whose settings knobs 5-8 are
        int n = text(SCREEN_W + 10, 203, text_of(S_HINT), F_SMALL, LABEL, LEFT, 0);
        hline(SCREEN_W + 18 + n, 199, SCREEN_W - 30 - n, FOCUS);
    }
    knobs();
    if (plain && is_set(S_PAD)) encoder_frame(number_of(S_PAD) * COLUMN + 1, KNOB_Y + 1, COLUMN - 1, SCREEN_H - KNOB_Y - 2);
}

static void mark_sound(int slot) {
    int middle = KNOB_Y - SOUND_Y;
    if (sound_has("inserts") && (slot == S_FOCUS || within(slot, S_FX_NAME, S_FX_ALL - S_FX_NAME + 1))) mark(0, SOUND_Y, CANVAS_W, SCREEN_H - SOUND_Y);
    else if (sound_has("inserts") && within(slot, S_KNOB_NAME, 3 * COLUMNS)) return;
    else if (within(slot, S_KNOB_NAME, 3 * COLUMNS)) mark((slot - S_KNOB_NAME) % COLUMNS * COLUMN, KNOB_Y, COLUMN, SCREEN_H - KNOB_Y);
    else if (slot == S_FOCUS || slot == S_PAD) mark(0, KNOB_Y, CANVAS_W, SCREEN_H - KNOB_Y);
    else if (within(slot, S_BUTTON, COLUMNS)) mark((slot - S_BUTTON) * COLUMN, 0, COLUMN, KEY_H);
    else if (slot == S_TAB) mark(0, 0, CANVAS_W, KEY_H);
    else if (slot == S_POPUP || slot == S_HINT + 1) mark(0, BODY_Y, SCREEN_W, 32);
    else if (slot == S_STATUS || slot == S_MESSAGE || slot == S_TITLE || slot == S_NUMBER || slot == S_NAME) mark(SCREEN_W, BODY_Y, SCREEN_W, 32);
    else if (slot == S_DRIVE + 9) mark(SCREEN_W, BODY_Y, SCREEN_W, 32);
    else if (within(slot, S_DRIVE, 11)) mark(0, SOUND_Y, SCREEN_W, middle);
    else if (slot == S_COPY || slot == S_WINDOW) mark(sound_lists() ? SCREEN_W : 0, SOUND_Y, SCREEN_W, middle);
    else if (within(slot, S_OTHER_VALUE, COLUMNS)) mark((slot - S_OTHER_VALUE) * COLUMN, 120, COLUMN, KNOB_Y - 120);
    else if (within(slot, S_OTHER_NAME, COLUMNS)) mark(0, SOUND_Y, CANVAS_W, middle);
    else if (slot == S_HINT || slot == S_KNOB_PAGE) mark(SCREEN_W * (slot == S_HINT && !sound_has("slots")), SOUND_Y, slot == S_HINT ? SCREEN_W : CANVAS_W, middle);
    else if (slot == S_SHAPE) mark(0, BODY_Y, CANVAS_W, SCREEN_H - BODY_Y);
    else if (within(slot, S_CHOICE, 14) || within(slot, S_OPTION, 4) || slot == S_ENCODER) mark(0, SOUND_Y, CANVAS_W, SCREEN_H - SOUND_Y);
    if (slot == S_ENCODER || slot == S_TOUCH || within(slot, S_JOB, 4)) mark(SCREEN_W, jobs_top(), SCREEN_W, SCREEN_H - KNOB_Y);
}
