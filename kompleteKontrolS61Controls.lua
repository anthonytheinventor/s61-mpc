-----------------------------------------------------------------------------------------------
-- kompleteKontrolS61Controls.lua
--
-- The Komplete Kontrol S61 MK2's buttons, lights, 4-D encoder, touch strip and screens. The keyboard sends these
-- over USB HID, which a script cannot read, so s61helper turns them into MIDI on a port called
-- "S61 Controls" (see helper/s61helper.c):
--   note N       control flag N went on (note on) or off (note off)
--   CC 100       the encoder turned: 1-63 = counts one way, 65-127 = counts the other way
--   CC 101-108   the same for knobs 1-8
--   CC 109       127 = the helper has the controls, 0 = it does not
--   CC 110       the note of a key that was just pressed (the MPC gets the key itself directly)
--   CC 111       a finger on the touch strip: 1 (left) to 127 (right), 0 = it let go
--   CC 112       an answer of the helper for the lists of effects, instruments and keygroups (see helper/effects.h)
--   CC 70-89     the options that the helper saved
-- and sets the lights from CCs sent back on the same port (CC = light 0-68). The screens are drawn
-- by the helper from short texts that this script sends as sysex (see helper/screens.h).
--
-- The encoder works either a page of the S61 or the MPC. On the S61 it moves the white frame, and the
-- lights around it are white, bright where tilting it does something. Without a frame they are red, and
-- turn and push act as the MPC's data wheel and a tilt moves the cursor. A finger resting on it shows
-- which and what it does. With Shift held it always works the MPC. Most buttons act as the matching MPC
-- button, so Shift combinations work as on the MPC. Scene, Pattern, Mixer, Instance and MIDI each open a screen; pressed again, they go back.
-- Fixed Velocity also presses the MPC's Full Level.
--
-- With Shift (hold just that for half a second and the screens list these):
--   Play                    plays from the start
--   Rec                     Overdub (an option swaps the two)
--   Metro                   count-in on or off
--   Page                    the 8 tracks before or after. After the last ones come the returns with the
--                           first outputs, and the submixes
--   Scene, Pattern, Mixer, Instance, MIDI   a second screen each
--   Arp                     the Arpeggiator window
--   Auto                    automation off (without Shift it swaps Read and Write)
--   M, S                    no track muted, no track soloed
--   Preset                  10 presets on or back
--   Key Mode                Add Track: F1-F6 pick what to add
-- The lights follow the MPC: Rec blinks while it overdubs, Tempo on the beat.
--
-- A line on each page of the screens tells what the last button did and what the MPC is doing: its
-- screen when that is not Main, REC or OVERDUB, WRITE while it writes automation, and TC OFF while
-- Timing Correct is off.
--
-- Bars and beats follow the sequence's time signature. Scripts can only work it out while the Q-Links
-- are in Project mode. In the others the last one stays, 4/4 at first.
--
-- Setup opens and closes a page with Monitor, Record arm and Automation of the current track and with
-- options: what buttons and the touch strip do, how fast the knobs are, what the lights show. There
-- the encoder picks and changes them and does not reach the MPC, and F1-F7 pick a tab. Shift + Setup
-- is the MPC's Menu. The helper keeps the options, because a script cannot write files.
--
-- F1-F8, under the screens' button row:
--   select a track; with Shift: record arm (an option); with M or S held: mute or solo that track.
--   Where there is no track yet: Add Track.
--   Clip Launch: launch the track's clip in the outlined row; with Shift: end the clip and play the
--   track's arrangement
--   Step Sequencer: switch steps 1-8 or 9-16 on and off
--   a popup: its buttons
--   a list of effects, instruments or keygroups: its tabs
-- In Clip Launch the encoder picks the row and its push launches it; up and down pick what the knobs
-- move: Volume, Pan, Monitor or Send 1-4, left and right the track; Shift + push stops all clips. On the
-- Mixer page, which comes up with the MPC's Track Mixer, it picks the track; up and down pick what the
-- knobs move, push goes back to Volume, left and right go to the 8 tracks before or after. While the MPC
-- shows its Main page or Track Mixer, it also works the Track page and the Effects page. On the Track
-- page left and right move between the fields: the track (push asks whether to remove it), its type
-- (turning opens the list of types) and its preset or keygroup (push opens the list); up and down go to
-- the 8 tracks before or after. On the Effects page it picks one of the track's four effects; push opens
-- the list of effects, and left and right go to another track. In the Step Sequencer it picks the pad,
-- and left and right the bar. In the MPC's Timing Correct window left and right move between the fields,
-- turning changes one, and push switches it or presses Do It.
--
-- The lights above the keys show what the MPC's pads show, on the keys that play the same notes: the
-- scale dim, with its root in red, and the notes that sound on the current track in green. That takes
-- the Chromatic layout in Pad Perform. On a drum track they show the pads' own colors. Key Mode
-- switches them on and off.
--
-- The touch strip (options too):
--   on a drum track   roll: Note Repeat while a finger is on it, from 1/8 on the left to 1/64 on the
--                     right (triplets if Timing Correct is set to a triplet)
--   on other tracks   a big fader for the knob touched last. It starts from the knob's value, so
--                     nothing jumps. Once that knob moves something else, touch a knob again.
--   with Shift        the position in the sequence, or in its loop while Loop is on
-- Its lights show what it does. With no finger on it they show the position while the sequence
-- plays, and while Shift is held.
-----------------------------------------------------------------------------------------------

----------------------------------------- CONSTANTS -------------------------------------------

local helperPortIndex = 0;                 -- Port ordering must match ordering in .ini file
local channel = 0;
local encoderCC = 100;
local firstKnobCC = 101;
local lastKnobCC = 108;
local takenOverCC = 109;
local keyCC = 110;
local stripCC = 111;
local effectsCC = 112;
local firstInstrumentsAnswer = 64;         -- the smaller ones are for the effects
local firstOptionCC = 70;
local lastOptionCC = 89;
local optionsSentCC = 90;                  -- after the options: how many there were
local helperId = "\x7DS61";                -- starts every sysex message for the helper

-- Flag numbers (what the keyboard sends) and light numbers (see helper/s61helper.c).
local shiftNote = 15;
local pushNote = 43;
local encoderTouchNote = 42;
local encoderLights = { [44] = 10, [45] = 11, [46] = 12, [47] = 13 };      -- around the encoder
local cursorLeftNote, cursorUpNote, cursorDownNote, cursorRightNote = 44, 45, 46, 47;
local cursorNotes = { [44] = "cursorLeft", [45] = "cursorUp", [46] = "cursorDown", [47] = "cursorRight" };

-- Buttons that act as an MPC button, held while the S61 button is held: { MPC button, light, the MPC's
-- screen or window that lights it }.
local mpcButtons = {
    [shiftNote] = { "shift", 14 },
    [11] = { "padPerform", 15, "Pad Perform" },    -- Scale
    [14] = { "undo", 18 },                 -- Undo (Shift + Undo = Redo, as on the MPC)
    [9]  = { "tc", 19 },                   -- Quantize: Timing Correct
    [18] = { "tapTempo", 26 },             -- Tempo
    [12] = { "play", 29 },
    [17] = { "record", 30 },
    [16] = { "stop", 31 },
    [34] = { "browser", 35, "Browser" },
    [33] = { "programEdit", 36, "Track Edit" },    -- Plug-in
    [28] = { "main", 23, "Main Mode" },    -- Track
    [29] = { "erase", 34 },                -- Clear
    [58] = { "fullLevel", 41 },            -- Fixed Velocity, which the keyboard does for its own keys
};
-- The ones that open a screen. Like modeButtons they close the Setup page.
local screenButtons = { [11] = true, [28] = true, [33] = true, [34] = true };
local fullLevelNote = 58;
local playNote = 12;
local recordNote = 17;
local undoNote, quantizeNote, tempoNote = 14, 9, 18;

-- Buttons that open a screen and go back when pressed again: { light, the option that names the screen, the
-- one for the screen with Shift }.
local modeButtons = {
    [26] = { 17, "scene", "shiftScene" }, [27] = { 21, "pattern", "shiftPattern" },
    [36] = { 38, "instance", "shiftInstance" }, [37] = { 39, "midi", "shiftMidi" },
    [32] = { 37 },                         -- Mixer: always the Track Mixer, with Shift the Pad Mixer
};

-- Buttons that switch something on and off, or step through something.
local loopNote, loopLight = 13, 24;
local metroNote, metroLight = 19, 25;
local arpNote, arpLight = 10, 16;
local autoNote, autoLight = 8, 20;
local muteNote, muteLight = 24, 0;
local soloNote, soloLight = 25, 1;
local presetNotes = { [20] = 1, [22] = -1 };           -- Preset up and down
local presetLights = { [20] = 22, [22] = 27 };
local presetJump = 10;                                 -- with Shift
local pageNotes = { [23] = -1, [21] = 1 };             -- Page left and right
local pageLeftLight, pageRightLight = 32, 33;

-- F1-F8, left to right, and the light of F1.
local trackNotes = { [4] = 0, [5] = 1, [6] = 2, [7] = 3, [0] = 4, [1] = 5, [2] = 6, [3] = 7 };
local firstTrackLight = 2;
local tracksPerGroup = 8;

-- A finger on a knob: 55 = knob 1, 48 = knob 8.
local lastTouchNote = 55;
local firstTouchNote = 48;

local keyModeNote, keyModeLight = 30, 28;

-- Every other flag does nothing: Octave - and + (56, 57) change the keyboard itself.
local firstNote = 0;
local lastNote = 63;

-- Light values. Most lights are one color. Mute, Solo, F1-F8 and
-- the ones around the encoder take a color * 4 + brightness.
local off = 0;
local dim = 4;
local bright = 7;
local white = 17;
local muteColor = 3 * 4 + 3;               -- orange
local soloColor = 11 * 4 + 3;              -- blue
local green = 7;
local blue = 11;
local yellow = 5;
local red = 1;

-- What colors 1-16 look like, as red, green, blue.
local buttonColors = {
    { 255, 0, 0 }, { 255, 60, 0 }, { 255, 120, 0 }, { 255, 180, 0 }, { 255, 255, 0 }, { 128, 255, 0 },
    { 0, 255, 0 }, { 0, 255, 128 }, { 0, 255, 255 }, { 0, 160, 255 }, { 0, 0, 255 }, { 96, 0, 255 },
    { 150, 0, 255 }, { 200, 0, 255 }, { 255, 0, 255 }, { 255, 0, 128 },
};

local timerMs = 50;                        -- how often the lights and screens follow the MPC
local blinkTicks = 10;                     -- on for half of them

-- The screens' slots: must match helper/screens.h. Where a slot stands for several, this is the first.
local slots = {
    page = 0, trackName = 1, trackColor = 9, trackFlags = 17, trackLevel = 25, trackVolume = 33,
    trackPan = 41, knobName = 49, knobValue = 57, knobBar = 65, focus = 73, otherName = 74,
    otherValue = 82, firstTrack = 90, number = 91, name = 92, color = 93, type = 94, preset = 95,
    position = 96, playing = 97, tempo = 98, division = 99, swing = 100, progress = 101, loop = 102,
    bars = 103, knobPage = 104, presetNumber = 105, presetList = 106, trackList = 111,
    trackListRow = 116, firstRow = 117, row = 118, button = 119, clip = 128, step = 176,
    stepNow = 192, stepPage = 193, pad = 194, parameter = 195, popup = 196, correct = 197,
    strength = 198, monitor = 199, tab = 207, title = 208, titleColor = 209, option = 210,
    optionValue = 215, optionRow = 220, choice = 221, choiceNow = 233, choicePick = 234, hint = 235,
    meters = 237, status = 238, message = 239, legend = 240, knobRow = 276, send = 277,
    effectOn = 342, effectSlot = 346, effectsOn = 347, encoder = 370, encoderTouch = 371, encoderJob = 372,
    field = 376,
};

local knobPages = { "qlinks", "qlinks", "track", "effects", "perform", "mixer" };
local messagesPerTick = 4;                 -- the MPC drops messages when a long burst comes at once

local playheadColor = "{00ff00}";          -- of the MPC's step buttons

local clipRows = 6;
local clipColumns = 8;
local pulsesPerQuarter = 960;

-- A window of our own, only on the S61. The MPC's Add Track window opens from its Main page alone.
local addTrackWindow = "S61 Add Track";

local keyOff = 1;                          -- a dark key: texts from scripts cannot hold a 0 byte

------------------------------------- SHARED VARIABLES ----------------------------------------

local pulsesPerBeat = pulsesPerQuarter;    -- these two follow the time signature, see followSignature
local pulsesPerBar = 4 * pulsesPerBeat;
local held = {};                           -- note -> true while that S61 button is down
local pressing = {};                       -- note -> the MPC button that it holds down
local addingTrack = false;                 -- the Add Track window is open
local addTrackWait = 0;                    -- ticks until its buttons work: a double press must not add a track
local pushHeld = false;
local fullLevel = {};                      -- full, half -> whether this button switched it on: two switches on
                                           -- the MPC. Scripts cannot read them, so its own button goes unseen.
local modeBefore = nil;                    -- the screen that a mode button goes back to
local modeOpened = nil;                    -- the screen that a mode button opened last
local sentLights = {};                     -- light -> the value it was last set to
local usedHeld = {};                       -- M's or S's note -> true once F1-F8 has used it while held

local texts = {};                          -- slot -> the text the screens should show
local sentTexts = {};                      -- slot -> the text last sent
local readPopup;                           -- function, see below
local slow = {};                           -- values that take a function call to read
local slowTurn = 0;
local blinkTick = 0;
local barKnobs = {};                       -- knob -> its Q-Link, while its position has to be read
local shownQLinks = {};                    -- knob -> what its bar was last read for
local presetNames = {};                    -- row 0-4 -> name, for the preset in presetsFor
local presetsFor = nil;
local lastTouch = 0;                       -- when a control last moved
local idle = false;
local touched = {};                        -- knob -> true while a finger is on it
local focus = nil;                         -- the knob that the screens mark
local lastKnob = nil;                      -- the knob touched last, also after the finger has gone
local lastTarget = nil;                    -- what it moved then
local message = { text = "", ticks = 0 };  -- what the screens tell for a moment
local legendWait = nil;                    -- ticks until Shift, held alone, shows what it does. 0 = it is shown
local asked = nil;                         -- the screen a button asked the MPC for, until it is there
local shownBar = nil;                      -- the bar that the Step Sequencer shows, once known
local stepChecked = nil;                   -- the step that findShownBar looked at last
local stepsMissed = 0;
local clipRow = 0;                         -- 0-5: the row that F1-F8 launch
local rowsBefore = 0;                      -- clip rows above the first one shown
local popupButtons = {};                   -- F1-F8 of the popup: caption
local popupPresses = {};                   -- and what to do
local popupFor = nil;
local lastMode = nil;

-- What the user has set, as the number of the choice, and the Setup page itself: see SETUP below.
local options = {};
local masterTypes = { Send = true, Submix = true, Output = true };                  -- "Send" is a return
local setup = {};
local encoder = {};                        -- what the encoder works, see ENCODER below
local effects = {};                        -- the Effects page and its list, see EFFECTS below
local instruments = {};                    -- the lists of instruments and keygroups, see INSTRUMENTS below

local strip = nil;                         -- what the finger on the touch strip does, see startStrip
local sentStrip = nil;                     -- the strip's lights last sent

----------------------------------------- FUNCTIONS -------------------------------------------

-- Tell something on the S61's screens, for two seconds.
local messageTicks = 40;
function kompleteKontrolS61Controls.ShowMessage(primary, secondary)
    message.text = (secondary == nil or string.find(primary, "^Page %d:")) and primary or primary .. ": " .. secondary;
    message.ticks = messageTicks;
end

local function show(primary, secondary)
    mpc.ui.ShowTUIFeedback(primary, secondary or "");
    kompleteKontrolS61Controls.ShowMessage(primary, secondary);
end

local function setLight(light, value)
    if sentLights[light] ~= value then
        sentLights[light] = value;
        kompleteKontrolS61Controls.midiOut.SendMIDICC(channel, light, value, helperPortIndex);
    end
end

local function lightFor(on)
    return on and bright or dim + options.buttonLevel - 1;
end

-- The window that is open on the MPC, or ours, or "No Popup".
local function currentPopup()
    local popup = effects.mpcPopup();
    return popup == "No Popup" and addingTrack and addTrackWindow or popup;
end

-- Some buttons do nothing on the MPC while its Shift is held, so let go of that first. The timer
-- presses it again, but not at once: two quick presses would lock it.
local shiftWaitTicks = 5;
local shiftWait = 0;
local shiftByTimer = false;                -- the timer pressed it last
local function withoutShift(job)
    if pressing[shiftNote] ~= nil then
        mpc.controlSurface.shift.Release();
        pressing[shiftNote] = nil;
    end
    job();
end

local function holdShiftAgain()
    shiftWait = math.max(0, shiftWait - 1);
    if held[shiftNote] and pressing[shiftNote] == nil and shiftWait == 0 then
        pressing[shiftNote] = "shift";
        mpc.controlSurface.shift.Hold();
        shiftWait = shiftWaitTicks;
        shiftByTimer = true;
    end
end

-- The current track as a normal track, its index, or nil when a master track is selected.
local function currentNormalTrack()
    local index = mpc.tracks.currentTrack.Index.value;
    if index >= 0 and index < mpc.tracks.normalTracks.Count.value then
        return mpc.tracks.normalTracks[index], index;
    end
    return nil;
end

local function colorDistance(color, r, g, b)
    return (color[1] - r) ^ 2 + (color[2] - g) ^ 2 + (color[3] - b) ^ 2;
end

-- The button color (1-17) closest to an MPC color, which can be darker than any button color.
local nearestColors = {};
local function buttonColor(argb)
    local rgb = argb & 0xFFFFFF;
    if nearestColors[rgb] == nil then
        local r, g, b = rgb >> 16, rgb >> 8 & 255, rgb & 255;
        local high, low = math.max(r, g, b), math.min(r, g, b);
        local best = white;
        if high - low > high / 4 then
            local function full(c) return (c - low) * 255 / (high - low); end
            for i, color in ipairs(buttonColors) do
                if best == white or colorDistance(color, full(r), full(g), full(b)) <
                        colorDistance(buttonColors[best], full(r), full(g), full(b)) then
                    best = i;
                end
            end
        end
        nearestColors[rgb] = best;
    end
    return nearestColors[rgb];
end

local function colorLight(color, on)
    return color * 4 + (on and 3 or options.buttonLevel - 1);
end

local function keyLight(color)
    return color * 4 + options.keyLevel - 1;
end

-- First normal track of the 8 shown.
local function firstTrack()
    return kompleteKontrolS61 ~= nil and kompleteKontrolS61.GetTrackGroup() or 0;
end

-- The lists that the encoder works: of effects, instruments, keygroups and track types, and the question
-- whether to remove a track.
local isList = { fxlist = true, plugins = true, keygroups = true, types = true, remove = true };

-- "clips", "steps", "popup", "setup", one of isList or nil: what F1-F8 do instead of selecting tracks.
local function buttonView()
    if currentPopup() ~= "No Popup" then
        return "popup";
    elseif setup.open then
        return "setup";
    elseif effects.open then
        return "fxlist";
    elseif instruments.open then
        return instruments.open;
    end
    local mode = mpc.engineMode.CurrentMode.value;
    return mode == "Clip Matrix" and "clips" or mode == "Step Sequencer" and "steps" or nil;
end

------------------------------------------ ENCODER --------------------------------------------

-- In a function of its own, because Lua allows 200 local names in each.
(function()

-- On the Track and Effects pages it stays with the MPC while that shows a screen that needs a data wheel.
encoder.modes = { ["Main Mode"] = true, ["Track Mixer"] = true };

-- What it does in each place, for the screens and lights: turned, pushed, tilted up or down, and tilted
-- left or right.
local jobs = {
    mpc = { "Data wheel", "Enter", "Cursor", "Cursor" },
    adding = { "", "Close", "Close", "Close" },
    setup = { "Option", "Change", "Option", "Tab" },
    fxlist = { "Line", "Load", "Lines", "Presets" },
    plugins = { "Line", "Load", "Lines", "Presets" },
    keygroups = { "Line", "Load", "Lines", "Folders" },
    types = { "Type", "Change", "Type", "Cancel" },
    remove = { "Pick", "Choose", "Pick", "Cancel" },
    clips = { "Row", "Launch row", "Knob row", "Track" },
    steps = { "Pad", "MPC enter", "MPC cursor", "Bar" },
    mixer = { "Track", "Volume row", "Knob row", "8 tracks" },
    effects = { "Slot", "Open list", "", "Track" },
    noEffects = { "", "", "", "Track" },
    clipsShift = { "Data wheel", "Stop clips", "Cursor", "Cursor" },
};
-- The same for each field of the Track page and of the Timing Correct window: how many fields a track has
-- depends on its type.
local fieldJobs = {
    track = {
        { "Track", "Remove", "8 tracks", "Field" }, { "Type", "", "8 tracks", "Field" },
        { "Preset", "Instruments", "8 tracks", "Field" },
        only = { "Track", "", "8 tracks", "" }, first = { "Track", "", "8 tracks", "Field" },
        plugins = { "", "Instruments", "8 tracks", "Field" }, keygroups = { "", "Keygroups", "8 tracks", "Field" },
    },
    correct = {
        { "Division", "Do it", "", "Field" }, { "Triplet", "Switch", "", "Field" }, { "On or off", "Switch", "", "Field" },
        { "Swing", "Do it", "", "Field" }, { "Strength", "Do it", "", "Field" },
    },
};
local field = { track = 1, correct = 1 };  -- the one that the frame is on
local restTicks = 5;                       -- a finger rests this long before the screens tell
local rested = 0;

-- The page of the S61 that it works while Shift is up, or nil for the MPC.
function encoder.home()
    local view = buttonView();
    if addingTrack then
        return "adding";
    elseif view ~= nil then
        if view == "popup" then
            return currentPopup() == "TC" and kompleteKontrolS61 ~= nil and mpc.tracks.normalTracks.Count.value > 0 and "correct" or nil;
        end
        return view;
    elseif kompleteKontrolS61 == nil or mpc.tracks.normalTracks.Count.value == 0 then
        return nil;
    end
    local page, mode = knobPages[(kompleteKontrolS61.GetPage())], mpc.engineMode.CurrentMode.value;
    if page == "mixer" then
        return mode == "Track Mixer" and page or nil;
    end
    return (page == "track" or page == "effects" and effects.connected) and encoder.modes[mode] and page or nil;
end

-- The same now.
function encoder.place()
    return not held[shiftNote] and encoder.home() or nil;
end

local function fieldCount(place)
    if place == "correct" then
        return #fieldJobs.correct;
    end
    return not instruments.canChange() and 1 or instruments.possible() ~= nil and 3 or 2;
end

-- The field of a page that the frame is on, from 1.
function encoder.field(place)
    return math.min(field[place], fieldCount(place));
end

function encoder.stepField(place, count)
    field[place] = math.max(1, math.min(encoder.field(place) + count, fieldCount(place)));
end

local function jobsNow(place)
    if place == "effects" and not effects.possible() then
        return jobs.noEffects;
    elseif place == "correct" then
        return fieldJobs.correct[encoder.field(place)];
    elseif place == "track" then
        local now, kind = encoder.field(place), instruments.possible();
        if now == 1 and not instruments.canRemove() then
            return fieldJobs.track[instruments.canChange() and "first" or "only"];
        elseif now == 3 and (kind == "keygroups" or not instruments.hasPresets()) then
            return fieldJobs.track[kind];
        end
        return fieldJobs.track[now];
    elseif place == nil and buttonView() == "clips" then
        return jobs.clipsShift;
    end
    return jobs[place or "mpc"];
end

function encoder.updateTexts()
    local place = encoder.place();
    rested = held[encoderTouchNote] and math.min(rested + 1, restTicks) or 0;
    texts[slots.encoder] = place ~= nil and "1" or "";
    local home = encoder.home();
    if home ~= "correct" then
        field.correct = 1;                                             -- the window opens on its first one
    end
    if kompleteKontrolS61 ~= nil and knobPages[(kompleteKontrolS61.GetPage())] ~= "track" then
        field.track = 1;
    end
    texts[slots.field] = tostring(encoder.field(currentPopup() == "TC" and "correct" or "track") - 1);
    local covered = focus ~= nil and focus >= 4;                       -- a knob whose value it would hide
    texts[slots.encoderTouch] = rested == restTicks and not covered and "1" or "";
    for i, job in ipairs(jobsNow(place)) do
        texts[slots.encoderJob + i - 1] = job;
    end
end

function encoder.updateLights()
    local place = encoder.place();
    local now = jobsNow(place);
    for note, light in pairs(encoderLights) do
        local works = now[(note == cursorUpNote or note == cursorDownNote) and 3 or 4] ~= "";
        if place == "track" or place == "correct" then
            local at = encoder.field(place);
            works = works and (note ~= cursorLeftNote or at > 1) and (note ~= cursorRightNote or at < fieldCount(place));
        elseif place == "types" or place == "remove" then
            works = note ~= cursorRightNote;
        end
        setLight(light, (place ~= nil and white or red) * 4 + (works and 3 or 0));
    end
end

-- Another track: places on, or groups of 8.
function encoder.stepTrack(places, groups)
    usedHeld[muteNote], usedHeld[soloNote] = true, true;               -- letting go must not mute the new track
    if groups then
        kompleteKontrolS61.StepTrackGroup(places);
    else
        kompleteKontrolS61.StepTrack(places);
    end
end

end)();

local function stepText(step)
    local qlink = mpc.controlSurface.qlinks[step];
    return qlink ~= nil and string.match(qlink.ValueString.value, "^(%d+)%%") or "";
end

local function clipAt(column, row)
    return kompleteKontrolS61Controls.clipMatrixAperture.clipProperties[column][row];
end

local function clipLight(column)
    local clip = clipAt(column, clipRow);
    local state = clip.State.value;
    if state < 2 then
        return off;
    elseif state == 3 or state == 6 or state == 9 then
        return colorLight(yellow, true);
    end
    return colorLight(buttonColor(clip.Colour.value), state > 2);
end

-- The Step Sequencer shows one bar. Scripts cannot read which one, but the MPC lights the playhead's
-- step in green while it is the bar that plays. The light can come a little later than the position.
local function findShownBar()
    if slow.step == nil or slow.step == stepChecked then
        return;
    end
    stepChecked = slow.step;
    if mpc.controlSurface.stepSequencer.LightRGBColour(slow.step + 1) == playheadColor then
        shownBar = slow.bar;
        stepsMissed = 0;
    elseif slow.bar == shownBar then
        stepsMissed = stepsMissed + 1;
        if stepsMissed == 3 then
            shownBar = nil;
        end
    end
end

-- The step (0-15) under the playhead, or nil if another bar is playing.
local function playheadStep()
    return slow.bar == shownBar and slow.step or nil;
end

-- Whether a press of this button adds a track: it stands for the first empty place.
local function addsTrack(position, currentView)
    return currentView ~= "clips" and not kompleteKontrolS61.MastersShown() and not held[shiftNote] and not held[muteNote] and
        not held[soloNote] and firstTrack() + position == mpc.tracks.normalTracks.Count.value;
end

local function buttonLight(position, currentView, currentIndex)
    if currentView == "popup" then
        return popupPresses[position + 1] ~= nil and colorLight(white, false) or off;
    elseif currentView == "setup" then
        return setup.tabs[position + 1] ~= nil and colorLight(white, position + 1 == setup.tab) or off;
    elseif currentView == "fxlist" then
        return colorLight(white, position == effects.group);
    elseif isList[currentView] then
        return position < (instruments.tabs[currentView] or 0) and colorLight(white, position == instruments.tab) or off;
    elseif currentView == "clips" then
        return clipLight(position);
    elseif currentView == "steps" then
        local step = kompleteKontrolS61.GetStepPage() * 8 + position;
        if step == playheadStep() then
            return colorLight(green, true);
        end
        return stepText(step) ~= "" and colorLight(blue, true) or colorLight(white, false);
    end
    local track, index = kompleteKontrolS61.GetStrip(position);
    if track == nil then
        return addsTrack(position, currentView) and colorLight(white, false) or off;
    end
    return colorLight(buttonColor(track.Colour.value), index == currentIndex);
end

local function updateTrackLights()
    local normal = currentNormalTrack();
    local current = kompleteKontrolS61 ~= nil and kompleteKontrolS61.CurrentTrack() or nil;
    setLight(muteLight, current == nil and off or current.Mute.value and muteColor or colorLight(white, false));
    setLight(soloLight, normal == nil and off or normal.Solo.value and soloColor or colorLight(white, false));

    if kompleteKontrolS61 ~= nil then
        local currentView, currentIndex = buttonView(), mpc.tracks.currentTrack.Index.value;
        for i = 0, tracksPerGroup - 1 do
            setLight(firstTrackLight + i, buttonLight(i, currentView, currentIndex));
        end
    end
end

--------------------------------------- KEY LIGHTS --------------------------------------------

-- In a function of its own, because Lua allows 200 local names in each.
local keyLights = {};
(function()

-- What the MPC colors its pads on a track that plays notes, in Pad Perform.
local padRoot, padScale, padSounding, padEcho = 0xFF0000, 0xFFFF00, 0x00FF00, 0x005522;
                                           -- echo: the note sounds in another octave
local padCount = 128;
local padsPerBank = 16;
local noteCount = 128;
local firstDrumNote = 36;                  -- pad A01
local firstPadNote = 24;                   -- pad A01 in the Chromatic layout, until a key tells
local keyWaitTicks = 4;                    -- a pressed key's pad lights within this time
local keyRefreshTicks = 20;                -- the key lights are sent again, so that a lost message heals
-- On these screens the pads show something else.
local padsBusy = {
    ["Step Sequencer"] = true, ["Track Mute"] = true, ["Pad Mute"] = true, ["Browser"] = true,
    ["MIDI Learn"] = true, ["Next Sequence"] = true,
};

local pads = {};                           -- pad 0-127 -> its color now
local layouts = {};                        -- track index -> how its pads map to notes, see findLayout
local drumLights = {};                     -- track index -> the color of each note, or false
local firstNotes = {};                     -- track index -> the note of pad A01, once a key told
local lastFirstNote = firstPadNote;        -- for tracks where no key has told yet
local pressedKey = nil;                    -- a key whose pad is to be found
local likelyFirstNote = nil;               -- what the last key told while the sequence played
local sentKeys = nil;                      -- the key lights last sent
local keysAge = 0;                         -- ticks since then

-- Semitones from pad A01 to a pad in the Chromatic layout. Pad banks either follow on from each other
-- or each start on the root, an octave above the bank before.
local function padSemitones(pad, byBank)
    return byBank and pad // padsPerBank * 12 + pad % padsPerBank or pad;
end

-- Read the pads. Returns the first and last pad that is lit, or nil if none is. The dark ones before
-- and after them have no note.
local function readPads()
    local virtual = mpc.controlSurface.pads.virtual;
    local first, last = nil, nil;
    for pad = 0, padCount - 1 do
        local color = virtual[pad].Colour.value & 0xFFFFFF;
        pads[pad] = color;
        if color ~= 0 then
            first = first or pad;
            last = pad;
        end
    end
    return first, last;
end

local function isSounding(color)
    return color == padSounding or color == padEcho;
end

-- Whether the pads fit a layout: { byBank, [0-11] = the color of that semitone above the root }.
local function fitsLayout(layout, first, last)
    for pad = first, last do
        if not isSounding(pads[pad]) and pads[pad] ~= layout[padSemitones(pad, layout.byBank) % 12] then
            return false;
        end
    end
    return true;
end

-- The Chromatic layout that the pads show, or nil if they show another one. A sounding note hides its
-- pads' colors in all octaves, so while one sounds there may be no answer yet.
local function findLayout(first, last)
    for _, byBank in ipairs({ true, false }) do
        local layout = { byBank = byBank };
        for pad = first, last do
            local semitone = padSemitones(pad, byBank) % 12;
            if not isSounding(pads[pad]) then
                layout[semitone] = layout[semitone] or pads[pad];
            end
        end
        local complete = layout[0] == padRoot;
        for semitone = 1, 11 do
            complete = complete and (layout[semitone] == padScale or layout[semitone] == 0);
        end
        if complete and fitsLayout(layout, first, last) then
            return layout;
        end
    end
    return nil;
end

-- The pads do not tell their octave or root note. A key played on the S61 does: its pad lights up.
-- While the sequence plays, that pad could be one of its notes, so then two keys have to agree.
local function followPressedKey(track, layout)
    if pressedKey == nil or pressedKey.track ~= track then
        pressedKey = nil;
        return;
    end
    local firstNote, found, several = firstNotes[track] or lastFirstNote, nil, false;
    for pad = 0, padCount - 1 do
        if pads[pad] == padSounding then
            local semitones = padSemitones(pad, layout.byBank);
            if firstNote + semitones == pressedKey.note then
                firstNotes[track], lastFirstNote = firstNote, firstNote;
                pressedKey, likelyFirstNote = nil, nil;
                return;
            end
            if not pressedKey.before[pad] then
                several = several or found ~= nil and found ~= semitones;
                found = semitones;
            end
        end
    end
    pressedKey.ticks = pressedKey.ticks + 1;
    if found ~= nil and not several then
        firstNote = pressedKey.note - found;
        if not mpc.sequencer.Playing.value or firstNote == likelyFirstNote then
            firstNotes[track], lastFirstNote = firstNote, firstNote;
        end
        likelyFirstNote = firstNote;
        pressedKey = nil;
    elseif pressedKey.ticks >= keyWaitTicks then
        pressedKey = nil;
    end
end

function keyLights.keyPressed(note)
    local before = {};
    for pad = 0, padCount - 1 do
        before[pad] = pads[pad] == padSounding;
    end
    pressedKey = { note = note, before = before, ticks = 0, track = mpc.tracks.currentTrack.Index.value };
end

local noKeys = string.rep(string.char(keyOff), noteCount);

local function drumColors()
    local colors = {};
    for note = 0, noteCount - 1 do
        local color = pads[note - firstDrumNote] or 0;
        colors[note + 1] = color ~= 0 and buttonColor(color);
    end
    return colors;
end

local function drumKeys(colors)
    local lights = {};
    for i, color in ipairs(colors) do
        lights[i] = color and keyLight(color) or keyOff;
    end
    return string.char(table.unpack(lights));
end

local function scaleKeys(track, layout, showSounding)
    local lights = {};
    local firstNote = firstNotes[track] or lastFirstNote;
    for note = 0, noteCount - 1 do
        local color = options.keys == setup.keysScale and layout[(note - firstNote) % 12] or nil;
        lights[note + 1] = color == padRoot and keyLight(red) or color == padScale and keyLight(yellow) or keyOff;
    end
    if showSounding then
        for pad = 0, padCount - 1 do
            local note = firstNote + padSemitones(pad, layout.byBank);
            if pads[pad] == padSounding and note >= 0 and note < noteCount then
                lights[note + 1] = colorLight(green, true);
            end
        end
    end
    return string.char(table.unpack(lights));
end

-- The key lights for the current track, one byte per note, or nil if its pads do not tell the notes.
local function currentKeys()
    local track = mpc.tracks.currentTrack.Index.value;
    local drum = mpc.tracks.currentTrack.Type.value == "Drum";
    local busy = padsBusy[mpc.engineMode.CurrentMode.value];
    if drum then
        -- In Track Edit the pads of some drum tracks only mark the one that is selected.
        if not busy and mpc.engineMode.CurrentMode.value ~= "Track Edit" then
            readPads();
            drumLights[track] = drumColors();
        end
        return drumLights[track] ~= nil and drumKeys(drumLights[track]) or nil;
    end
    if not busy then
        local first, last = readPads();
        if first == nil then
            layouts[track] = nil;
        elseif layouts[track] == nil or not fitsLayout(layouts[track], first, last) then
            layouts[track] = findLayout(first, last);
        end
        if layouts[track] ~= nil then
            followPressedKey(track, layouts[track]);
        end
    else
        pressedKey = nil;
    end
    return layouts[track] ~= nil and scaleKeys(track, layouts[track], not busy) or nil;
end

-- Send the key lights when they change, and now and then in between. Returns true if it did.
function keyLights.update()
    local keys = options.keys ~= setup.keysOff and currentKeys() or noKeys;
    keysAge = keysAge + 1;
    if keys == sentKeys and keysAge < keyRefreshTicks then
        return false;
    end
    sentKeys = keys;
    keysAge = 0;
    kompleteKontrolS61Controls.midiOut.SendMIDISysex(helperId .. "\4" .. keys, helperPortIndex);
    return true;
end

function keyLights.toggle()
    if options.keys ~= setup.keysOff then
        setup.set("keys", setup.keysOff);
    else
        setup.set("keys", options.keysBefore);
    end
    if options.keys == setup.keysOff then
        show("Key lights off");
    elseif currentKeys() == nil then
        show("Key lights on", "Pad Perform needs Chromatic");
    else
        show("Key lights on");
    end
end

function keyLights.sendAgain()
    sentKeys = nil;
end

-- For a new project: nothing is known about its tracks.
function keyLights.reset()
    layouts = {};
    firstNotes = {};
    lastFirstNote = firstPadNote;
    pressedKey = nil;
    likelyFirstNote = nil;
    drumLights = {};
    keyLights.sendAgain();
end

end)();

---------------------------------------- TOUCH STRIP -------------------------------------------

-- In a function of its own, because Lua allows 200 local names in each.
local touchStrip = {};
(function()

-- The touch strip sends 1-127 from left to right.
local stripSteps = 127;
local stripLightCount = 25;
local stripMs = 25;                        -- the shortest time between two moves of a value
local stripRefreshTicks = 20;              -- its lights are sent again, so that a lost message heals
local rollSpeeds = { "1/8", "1/16", "1/32", "1/64" };
local rollOverlap = 3;                     -- steps past the edge that change the speed
local noteRepeat = 1;                      -- the arpeggiator's action
-- Timing Correct settings that a script can read but not set, so a roll could not put them back.
local fixedDivisions = { ["4/4 T"] = true, ["1/2"] = true, ["1/2T"] = true };
local stripAge = 0;                        -- ticks since its lights were sent

-- Whether the arpeggiator is on, as the user left it: a roll borrows it.
function touchStrip.arpeggiatorOn()
    if strip ~= nil and strip.before ~= nil then
        return strip.before.enabled;
    end
    return mpc.sequencer.arpeggiator.GetEnabled();
end

function touchStrip.setArpeggiatorOn(on)
    if strip ~= nil and strip.before ~= nil then
        strip.before.enabled = on;
    else
        mpc.sequencer.arpeggiator.SetEnabled(on);
    end
end

local function rollZone(value)
    return math.max(0, math.min(stripSteps - 1, value - 1)) * #rollSpeeds // stripSteps + 1;
end

local function setRollSpeed()
    local zone = rollZone(strip.value);
    if strip.zone ~= nil and zone ~= strip.zone then
        -- Near an edge the speed stays, so that a finger there does not make it jump.
        zone = rollZone(strip.value + (zone > strip.zone and -rollOverlap or rollOverlap));
    end
    if zone ~= strip.zone then
        strip.zone = zone;
        strip.division = rollSpeeds[zone] .. (strip.triplet and "T" or "");
        mpc.sequencer.quantiser.SetTimeDivision(strip.division);
        slow.division = strip.division;
        show("Note Repeat", strip.division);
    end
end

-- Note Repeat runs at the speed of Timing Correct. Both go back to what they were in endRoll.
local function startRoll()
    local arpeggiator = mpc.sequencer.arpeggiator;
    local division = mpc.sequencer.quantiser.GetTimeDivision();
    if fixedDivisions[division] then
        show("Note Repeat", "set TC to 1/4 or less");
        return false;
    end
    strip.triplet = string.find(division, "T$") ~= nil;
    strip.before = {
        division = division, enabled = arpeggiator.GetEnabled(), action = arpeggiator.GetAction(),
        latch = arpeggiator.GetLatch(),
    };
    setRollSpeed();
    if strip.before.latch then
        arpeggiator.SetLatch(false);
    end
    if strip.before.action ~= noteRepeat then
        arpeggiator.SetAction(noteRepeat);
    end
    if not strip.before.enabled then
        arpeggiator.SetEnabled(true);
    end
    return true;
end

local function endRoll()
    local arpeggiator, quantiser, before = mpc.sequencer.arpeggiator, mpc.sequencer.quantiser, strip.before;
    if not before.enabled then
        arpeggiator.SetEnabled(false);
    end
    if before.action ~= noteRepeat then
        arpeggiator.SetAction(before.action);
    end
    if before.latch then
        arpeggiator.SetLatch(true);
    end
    if quantiser.GetTimeDivision() == strip.division then       -- else it was changed meanwhile
        quantiser.SetTimeDivision(before.division);
        slow.division = before.division;
    end
end

-- Jump to the beat under the finger, or to the bar in a sequence with more beats than steps.
local function movePosition()
    local grid = strip.length > stripSteps * pulsesPerBeat and pulsesPerBar or pulsesPerBeat;
    local pulse = strip.first + math.min((strip.value - 1) * strip.length // (stripSteps - 1), strip.length - 1) // grid * grid;
    if pulse == strip.pulse then
        return;
    end
    if mpc.sequencer.RecordState.value == 2 or mpc.sequencer.OverdubState.value == 2 then
        show("Playhead", "not while recording");
        return;
    end
    strip.pulse = pulse;
    mpc.sequencer.JumpToPulse(pulse);
    slowTurn = 3;                                        -- read the position in the next tick
    local bar, beat = "Bar " .. pulse // pulsesPerBar + 1, "Beat " .. pulse % pulsesPerBar // pulsesPerBeat + 1;
    mpc.ui.ShowTUIFeedback("Playhead", bar .. " " .. beat);
    kompleteKontrolS61Controls.ShowMessage(bar .. " " .. beat);
end

-- Whether the knob touched last still moves what it did then: another page or track can change that.
local function knobIsSame()
    return lastKnob ~= nil and kompleteKontrolS61.GetTarget(lastKnob) == lastTarget;
end

-- Bring what the strip moves to the finger. A finger moves faster than the MPC should be called, so
-- unless this is the end, wait a little between two moves: HandleTimer calls again.
function touchStrip.move(now)
    if strip.job == "fader" and not knobIsSame() then
        strip.job = nil;
    end
    local time = kompleteKontrolS61Controls.timer.Now();
    if strip.value == strip.done or not now and (time - strip.time) & 0xFFFFFFFF < stripMs then
        return;
    end
    strip.time = time;
    if strip.job == "fader" then
        -- The fader has one step more than the way from one end of the strip to the other.
        local extra = strip.value == 1 and -1 or strip.value == stripSteps and 1 or 0;
        kompleteKontrolS61.KnobTurned(lastKnob, strip.value - strip.done + extra, true);
    elseif strip.job == "roll" then
        setRollSpeed();
    elseif strip.job == "position" then
        movePosition();
    end
    strip.done = strip.value;
end

-- A finger came to the strip. What it does then stays until it lets go.
local function startStrip(value)
    if mpc.tracks.normalTracks.Count.value == 0 then
        return;
    end
    strip = { value = value, done = value, time = kompleteKontrolS61Controls.timer.Now() };
    local job = mpc.tracks.currentTrack.Type.value == "Drum" and options.drumStrip or options.otherStrip;
    if held[shiftNote] then
        strip.job = "position";
        strip.first, strip.length = 0, math.max(1, mpc.sequencer.GetEndOrLoop());
        local loopStart = mpc.sequencer.Loop.value and mpc.sequencer.GetLoopStart() or 0;
        if loopStart < strip.length then
            strip.first, strip.length = loopStart, strip.length - loopStart;
        end
        movePosition();
    elseif job == setup.stripRoll then
        strip.job = startRoll() and "roll" or nil;
    elseif job == setup.stripFader and knobIsSame() then
        strip.job = "fader";
    elseif job == setup.stripFader then
        show("Touch strip", "touch a knob first");
    end
end

function touchStrip.finish()
    if strip == nil then
        return;
    end
    touchStrip.move(true);
    if strip.before ~= nil then
        endRoll();
    end
    strip = nil;
end

function touchStrip.touched(value)
    if value == 0 then
        touchStrip.finish();
    elseif strip == nil then
        startStrip(value);
    else
        strip.value = value;
        touchStrip.move(false);
    end
end

-- The light (1-25) at a place from 0 to 1.
local function stripLightAt(place)
    return math.max(1, math.min(stripLightCount, math.floor(place * stripLightCount) + 1));
end

local function showFader(lights)
    -- The bar on the screen: 0-1000, after a "b" if it starts in the middle, or nothing.
    local center, value = string.match(tostring(texts[slots.knobBar + lastKnob] or ""), "^(b?)(%d+)$");
    if value == nil then
        lights[stripLightAt((strip.value - 1) / stripSteps)] = colorLight(white, true);
        return;
    end
    local color = colorLight(buttonColor(mpc.tracks.currentTrack.Colour.value), true);
    local first, last = 1, math.ceil(value * stripLightCount / 1000);
    if center == "b" then
        local middle, at = stripLightAt(0.5), stripLightAt(value / 1000);
        first, last = math.min(middle, at), math.max(middle, at);
    end
    for light = first, last do
        lights[light] = color;
    end
end

-- The strip's lights, one byte each.
local function stripLights()
    local lights = {};
    for light = 1, stripLightCount do
        lights[light] = keyOff;
    end
    local job = strip ~= nil and strip.job or nil;
    if job == "roll" then
        for light = 1, stripLightCount do
            local zone = rollZone((light - 1) * stripSteps // stripLightCount + 1);
            -- One dark light between two speeds.
            if light == 1 or zone == rollZone((light - 2) * stripSteps // stripLightCount + 1) then
                lights[light] = colorLight(yellow, zone == strip.zone);
            end
        end
    elseif job == "fader" then
        showFader(lights);
    elseif job == "position" or held[shiftNote] or mpc.sequencer.Playing.value then
        if job == "position" or held[shiftNote] then
            for light = 1, stripLightCount do
                lights[light] = colorLight(white, false);
            end
        end
        local place = strip ~= nil and strip.pulse ~= nil and (strip.pulse - strip.first) / strip.length or (slow.progress or 0) / 1000;
        lights[stripLightAt(place)] = colorLight(green, true);
    end
    return string.char(table.unpack(lights));
end

-- Send the strip's lights when they change, and now and then in between. Returns true if it did.
function touchStrip.updateLights()
    local lights = stripLights();
    stripAge = stripAge + 1;
    if lights == sentStrip and stripAge < stripRefreshTicks then
        return false;
    end
    sentStrip = lights;
    stripAge = 0;
    kompleteKontrolS61Controls.midiOut.SendMIDISysex(helperId .. "\5" .. lights, helperPortIndex);
    return true;
end

end)();

----------------------------------------- LIGHTS -----------------------------------------------

-- Rec and Overdub (0 = off, 1 = primed, 2 = on) and the Arpeggiator. Each takes a function call, so
-- read them in turn.
local function readRecording()
    blinkTick = (blinkTick + 1) % blinkTicks;
    if blinkTick % 5 == 3 then
        slow.arp = touchStrip.arpeggiatorOn();
    elseif blinkTick % 2 == 0 then
        slow.recording = mpc.sequencer.RecordState.value;
    else
        slow.overdubbing = mpc.sequencer.OverdubState.value;
    end
end

-- Set every light from the state of the MPC and the buttons held.
local function updateLights()
    local mode, popup = mpc.engineMode.CurrentMode.value, mpc.engineMode.CurrentPopup.value;
    local playing = mpc.sequencer.Playing.value;
    local lit = {
        [playNote] = playing,
        [fullLevelNote] = fullLevel.full or fullLevel.half,
        [recordNote] = (slow.recording or 0) > 0 or (slow.overdubbing or 0) > 0 and blinkTick < blinkTicks // 2,
        [undoNote] = mpc.commandManager.CanUndo(),
        [quantizeNote] = mpc.sequencer.quantiser.Enabled.value,
        [tempoNote] = playing and slow.onBeat,
    };
    for note, button in pairs(mpcButtons) do
        setLight(button[2], lightFor(held[note] or lit[note] or button[3] ~= nil and (button[3] == mode or button[3] == popup)));
    end
    for _, button in pairs(modeButtons) do
        setLight(button[1], lightFor(mode == setup.screenOf(button, false) or mode == setup.screenOf(button, true)));
    end
    encoder.updateLights();
    setLight(setup.light, lightFor(setup.open));

    setLight(loopLight, lightFor(mpc.sequencer.Loop.value));
    setLight(metroLight, lightFor(mpc.sequencer.MetronomeEnabled.value));
    setLight(arpLight, lightFor(slow.arp));
    setLight(keyModeLight, lightFor(options.keys ~= setup.keysOff));
    local presets = mpc.tracks.currentTrack.Type.value == "Plugin";
    for note, light in pairs(presetLights) do
        setLight(light, presets and lightFor(held[note]) or off);
    end

    local automation = mpc.project.GlobalAutomationFilterType.value;
    setLight(autoLight, automation == "Write" and bright or automation == "Read" and lightFor(false) or off);

    if kompleteKontrolS61 ~= nil then
        local page, pages = kompleteKontrolS61.GetPage();
        local currentView = buttonView();
        if currentView == "setup" then
            page, pages = setup.tab, #setup.tabs;
        elseif currentView == "clips" or held[shiftNote] then
            page, pages = kompleteKontrolS61.GetGroup();
        elseif currentView == "steps" then
            page, pages = kompleteKontrolS61.GetStepPage() + 1, 2;
        end
        setLight(pageLeftLight, page > 1 and lightFor(false) or off);
        setLight(pageRightLight, page ~= pages and lightFor(false) or off);   -- the Mixer page comes after them
    end

    updateTrackLights();
end

----------------------------------------- SCREENS ---------------------------------------------

local function setText(slot, text)
    texts[slot] = text;
end

local function hexColor(argb)
    return string.format("%06x", argb & 0xFFFFFF);
end

-- In a function of its own, because Lua allows 200 local names in each.
local display = {};
(function()

local lastSlot = 376;                      -- the helper fills in 309-341 and 348-369 itself
local longestText = 47;                    -- characters
local longestMessage = 240;                -- bytes
local refreshPerTick = 3;                  -- texts sent again, so that a lost message heals
local callsPerTick = 2;                    -- function calls into the MPC take about 3 ms each
local pulsesPerTick = 10;                  -- as the MPC shows it

-- The MPC's pages with level meters. The helper reads them off the MPC's screen.
local meterPages = { ["Track Mixer"] = "mixer", ["Main Mode"] = "main" };

-- Popups whose names on the MPC's screen differ from the names it gives scripts.
local popupTitles = {
    ["TC"] = "TIMING CORRECT", ["Click/Metro"] = "METRONOME", ["New Track"] = "ADD TRACK",
    ["S61 Add Track"] = "ADD TRACK", ["MPC Dialogue"] = "MESSAGE", ["MPC Question"] = "MESSAGE", ["MPC Selection Popup"] = "SELECT",
};
-- F1-F6 of popups that do not name their buttons to scripts. In all others F4 closes the popup.
local popupKeys = {
    ["TC"] = { nil, nil, "ALL TRACKS", "CLOSE", "DO IT" },
    ["Save"] = { "NEW FOLDER", nil, nil, nil, "CANCEL", "SAVE" },
    ["Progress"] = {},                     -- saving or loading: leave it alone
};
local closeKey = 4;

local trackTypes = { "Audio", "Drum", "Plugin", "Keygroup", "MIDI", "CV" };
local addTrackCloseKey = 8;

-- What the MPC's screens are called there, where that differs from the name scripts get.
local modeTitles = { ["Clip Matrix"] = "CLIP LAUNCH", ["Fx Mode"] = "XYFX" };

-- What Shift + F1-F8 do to a track, by the number of the option's choice.
local shiftCaptions = { "ARM", "MONITOR", "MUTE", "SOLO" };

local refreshSlot = 0;
local refreshKnob = 0;
local slowRead = 0;                        -- the one of slowReads that was read last

-- A text in the bytes the helper takes: letters of Latin-1 above 160 as byte 2 and the letter minus
-- 128, everything else that is not ASCII as a question mark. The MPC's texts are UTF-8.
local function encodeText(text)
    text = tostring(text);
    if #text <= longestText and not string.find(text, "[^ -~]") then
        return text;
    end
    local bytes = {};
    for letter in string.gmatch(text, "[%z\1-\127\194-\244][\128-\191]*") do
        local first, second = string.byte(letter, 1, 2);
        if #letter == 1 then
            letter = (first < 32 or first > 126) and " " or letter;
        elseif #letter == 2 and first >= 194 and first <= 195 and (first == 195 or second > 160) then
            letter = "\2" .. string.char(((first & 3) << 6 | second & 63) - 128);
        else
            letter = "?";
        end
        bytes[#bytes + 1] = letter;
        if #bytes == longestText then
            break;
        end
    end
    return table.concat(bytes);
end

-- Send the texts that changed, and a few others again.
function display.sendTexts(messagesLeft)
    local parts, length, messages = {}, 0, 0;
    local function flush()
        if #parts > 0 then
            kompleteKontrolS61Controls.midiOut.SendMIDISysex(helperId .. "\3" .. table.concat(parts), helperPortIndex);
            parts, length, messages = {}, 0, messages + 1;
        end
    end
    local function add(slot)
        local text = encodeText(texts[slot]);
        local part = string.char(32 + slot // 64, 32 + slot % 64, 32 + #text) .. text;
        if length + #part > longestMessage then
            flush();
        end
        parts[#parts + 1] = part;
        length = length + #part;
        sentTexts[slot] = texts[slot];
    end
    for slot = 0, lastSlot do
        if messages >= messagesLeft then
            flush();
            return;
        end
        if texts[slot] ~= nil and texts[slot] ~= sentTexts[slot] then
            add(slot);
        end
    end
    for _ = 1, refreshPerTick do
        refreshSlot = (refreshSlot + 1) % (lastSlot + 1);
        if texts[refreshSlot] ~= nil then
            add(refreshSlot);
        end
    end
    flush();
end

-- The text of a Q-Link, or nil when the Q-Links are in another mode.
local qlinkCount = 16;
local qlinkPlaces = {};                    -- name -> where it was last
local function qlinkText(name)
    for i = 0, qlinkCount - 1 do
        local place = ((qlinkPlaces[name] or 0) + i) % qlinkCount;
        local qlink = mpc.controlSurface.qlinks[place];
        if qlink ~= nil and qlink.TargetName.value == name then
            qlinkPlaces[name] = place;
            return qlink.ValueString.value;
        end
    end
    return nil;
end

-- The length of a bar, from two Q-Links of the Project mode: the end of the loop or sequence is known in
-- pulses, and they tell which bar that is. Found twice, a moment apart, because the text can be older than
-- the length.
local shortestBeat = 120;                                 -- the MPC has 4, 8, 16 and 32 under the line
local beatLengths = { pulsesPerQuarter, 480, 240, shortestBeat };
local likelyBar = nil;
local function followSignature(looping, length)
    local text = qlinkText(looping and "SEQUENCE LOOP END" or "SEQUENCE LENGTH");
    local bars = tonumber(string.match(text or "", "%d+")) or 0;
    local found = bars > 0 and length >= bars * shortestBeat and length % (bars * shortestBeat) == 0 and length // bars or nil;
    if found == nil or found == pulsesPerBar then
        likelyBar = nil;
        return;
    elseif found ~= likelyBar then
        likelyBar = found;
        slow.lengthAgain = true;
        return;
    end
    likelyBar = nil;
    pulsesPerBar = found;
    for _, beat in ipairs(beatLengths) do                 -- a first guess, see followBeat
        if pulsesPerBar % beat == 0 then
            pulsesPerBeat = beat;
            break;
        end
    end
    shownBar = nil;
end

-- The length of a beat: 3/4 and 6/8 have the same bar. The Playhead Q-Link counts the MPC's beats.
local beatSlack = 100;                     -- pulses, because the text comes a little later than the position.
                                           -- Less for the shortest beats, or their neighbors fit too
local likelyBeat = nil;                    -- found once. After a jump the text is old for a moment
local function followBeat(pulse)
    local bar, beat, tick = string.match(qlinkText("PLAYHEAD") or "", "(%d+) *: *(%d+) *: *(%d+)");
    if bar == nil or tonumber(beat) < 2 then
        return;
    end
    local function fits(length)
        local expected = (bar - 1) * pulsesPerBar + (beat - 1) * length + tick * pulsesPerTick;
        return pulsesPerBar % length == 0 and math.abs(expected - pulse) <= math.min(beatSlack, length * 2 // 5);
    end
    local found = fits(pulsesPerBeat) and pulsesPerBeat or nil;
    for _, length in ipairs(beatLengths) do
        found = found or fits(length) and length or nil;
    end
    if found ~= nil and found == likelyBeat then
        pulsesPerBeat = found;
    end
    likelyBeat = found;
end

-- Values that take a function call. While playing, the position is read every time and the others now
-- and then.
local function readPosition()
    local pulse = math.max(0, mpc.sequencer.PlayheadPosition());
    slow.bar = pulse // pulsesPerBar + 1;
    followBeat(pulse);
    slow.onBeat = pulse % pulsesPerQuarter < pulsesPerQuarter / 4 and pulse ~= slow.pulse;     -- it stands still in a count-in
    slow.pulse = pulse;
    slow.position = string.format("%d %d %02d", slow.bar, pulse % pulsesPerBar // pulsesPerBeat + 1,
        pulse % pulsesPerBeat // pulsesPerTick);
    if slow.stepLength ~= nil and slow.stepLength > 0 then
        slow.step = pulse % pulsesPerBar // slow.stepLength % 16;
    end
    if buttonView() == "steps" then
        findShownBar();
    end
    local first = slow.first or 0;
    slow.progress = slow.length ~= nil and slow.length > first and
        math.max(0, math.min(1000, (pulse - first) * 1000 // (slow.length - first))) or 0;
end
local function readLength()
    local looping = mpc.sequencer.Loop.value;
    slow.first = looping and mpc.sequencer.GetLoopStart() or 0;
    slow.length = mpc.sequencer.GetEndOrLoop();
    followSignature(looping, slow.length);
end
local slowReads = {
    function() slow.division = mpc.sequencer.quantiser.GetTimeDivision(); end,
    function() slow.swing = mpc.sequencer.quantiser.GetSwing(); end,
    readLength,
    function() setup.readMonitor(); end,
    readLength,
    function() slow.stepLength = mpc.sequencer.GetTCPeriod(); end,
    function() slow.strength = mpc.sequencer.quantiser.GetStrength(); end,
    function()                             -- one bar again, in case its value moved without its text
        refreshKnob = (refreshKnob + 1) % 8;
        shownQLinks[refreshKnob] = nil;
    end,
    function() readPopup(popupFor or "No Popup"); end,
    function() setup.readMonitor(); end,
};

-- The five preset names around the current one. Past the last preset the MPC repeats its name.
local function readPresetName()
    local row = #presetNames;
    if presetsFor == nil or row >= 5 then
        return false;
    end
    local index = mpc.tracks.currentTrack.PluginPresetIndex.value + row - 2;
    local name = index >= 0 and mpc.tracks.currentTrack.GetPluginPresetNamePreview(index) or "";
    if row > 2 and (name == presetNames[row] or presetNames[row] == "") then
        name = "";
    elseif row == 2 and name == "" then
        name = mpc.tracks.currentTrack.PluginPresetName.value;     -- it came from a file, not from the plugin's list
    end
    presetNames[row + 1] = name;
    return true;
end

local function readBar()
    local knob, qlink = next(barKnobs);
    if knob == nil then
        return false;
    end
    barKnobs[knob] = nil;
    setText(slots.knobBar + knob, tostring(math.floor(qlink.GetPosition() * 1000 / 127 + 0.5)));
    return true;
end

function display.readSlowValues()
    local playing = mpc.sequencer.Playing.value;
    local calls = 0;
    slowTurn = slowTurn + 1;
    if playing or slowTurn % 4 == 0 then
        readPosition();
        calls = 1;
    end
    if slowTurn % 4 == 2 and slow.lengthAgain then
        slow.lengthAgain = nil;
        readLength();
        calls = calls + 1;
    elseif slowTurn % 4 == 2 then          -- bars that move all the time must not hold these up
        slowRead = slowRead % #slowReads + 1;
        slowReads[slowRead]();
        calls = calls + 1;
    end
    while calls < callsPerTick and (readBar() or setup.readMonitor(true) or readPresetName()) do
        calls = calls + 1;
    end
    if calls == 0 then
        slowRead = slowRead % #slowReads + 1;
        slowReads[slowRead]();
    end
end

local function isIdle()
    -- The clock wraps at 32 bits. A difference in the upper half means the touch is newer.
    local ms = (kompleteKontrolS61Controls.timer.Now() - lastTouch) & 0xFFFFFFFF;
    local idleMs = setup.idleMs();
    if not idle and ms > idleMs and ms < 0x80000000 then
        idle = true;
        addingTrack = false;
    end
    return idle;
end

function display.wake()
    lastTouch = kompleteKontrolS61Controls.timer.Now();
    idle = false;
end

local function updateKnobs(currentPage)
    for knob = 0, 7 do
        local name, value, bar, from = kompleteKontrolS61.GetKnob(knob);
        if name == "SWING" and value == "" then
            value, bar = kompleteKontrolS61.SwingText(slow.swing or 0), slow.swing or 0;
        elseif name == "BAR" and value == "" then
            value = tostring(slow.bar or 1);
        end
        if string.find(name, "^STEP %d") then
            bar = (tonumber(string.match(value, "^(%d+)%%")) or 0) / 100;
        end
        setText(slots.knobName + knob, (string.match(name, "^[^\n]*")));
        setText(slots.knobValue + knob, value);
        if type(bar) == "number" then
            shownQLinks[knob] = nil;
            barKnobs[knob] = nil;
            setText(slots.knobBar + knob, (from == "center" and "b" or "") .. math.floor(bar * 1000 + 0.5));
        elseif bar == nil or name == "" then
            shownQLinks[knob] = nil;
            barKnobs[knob] = nil;
            setText(slots.knobBar + knob, "");
        elseif shownQLinks[knob] ~= name .. value then
            shownQLinks[knob] = name .. value;
            barKnobs[knob] = bar;
        end
        if currentPage == "qlinks" then
            name, value = kompleteKontrolS61.GetKnob(knob, true);
            setText(slots.otherName + knob, name);
            setText(slots.otherValue + knob, value);
        end
    end
    setText(slots.focus, strip ~= nil and strip.job == "fader" and lastKnob or focus or "");
    setText(slots.knobPage, kompleteKontrolS61.GetPage());
end

-- Returns the 8 tracks shown.
local function updateTracks()
    local strips = {};
    local tracks = mpc.tracks.normalTracks;
    local currentIndex = mpc.tracks.currentTrack.Index.value;
    local soloed = false;
    for index = 0, tracks.Count.value - 1 do
        soloed = soloed or tracks[index].Solo.value;
    end
    setText(slots.firstTrack, kompleteKontrolS61.MastersShown() and 0 or firstTrack() + 1);
    for i = 0, tracksPerGroup - 1 do
        local track, index, isMaster = kompleteKontrolS61.GetStrip(i);
        strips[i] = track;
        if track ~= nil then
            setText(slots.trackName + i, track.Name.value == "" and " " or track.Name.value);
            setText(slots.trackColor + i, hexColor(track.Colour.value));
            setText(slots.trackFlags + i, (index == currentIndex and "c" or "") .. (track.Mute.value and "m" or "") ..
                (isMaster and "" or track.Solo.value and "s" or soloed and "q" or "") .. (track.RecArm.value and "a" or ""));
            setText(slots.trackLevel + i, math.floor(track.Volume.value * 1000 + 0.5));
            setText(slots.trackVolume + i, kompleteKontrolS61.VolumeText(track));
            setText(slots.trackPan + i, kompleteKontrolS61.PanText(track));
            setText(slots.monitor + i, kompleteKontrolS61Controls.MonitorText(track));
        else
            setText(slots.trackName + i, "");
        end
    end
    return strips;
end

-- What only the Mixer page shows.
local function updateMixer(strips)
    setText(slots.knobRow, kompleteKontrolS61.GetRow());
    for i = 0, tracksPerGroup - 1 do
        local track = strips[i];
        for send = 0, 3 do
            setText(slots.send + send * tracksPerGroup + i, track ~= nil and kompleteKontrolS61.SendText(track, send) or "");
        end
    end
end

local function updateTrackList(currentIndex)
    local tracks = mpc.tracks.normalTracks;
    local count = tracks.Count.value;
    local first = math.max(0, math.min((currentIndex or 0) - 2, count - 5));
    for row = 0, 4 do
        local track = first + row < count and tracks[first + row] or nil;
        setText(slots.trackList + row, track ~= nil and
            string.format("%s %d %s", hexColor(track.Colour.value), first + row + 1, track.Name.value) or "");
    end
    setText(slots.trackListRow, currentIndex ~= nil and currentIndex - first or -1);
end

local function updatePresets()
    for row = 1, 5 do
        setText(slots.presetList + row - 1, presetNames[row] or "");
    end
end

local function updateClips()
    setText(slots.firstRow, rowsBefore);
    setText(slots.row, clipRow);
    for row = 0, clipRows - 1 do
        for column = 0, clipColumns - 1 do
            local clip = clipAt(column, row);
            local state = clip.State.value;
            local letter = state < 2 and "" or (state == 3 or state == 6 or state == 9) and "q" or
                (state == 7 or state == 8 or state == 10 or state == 11) and "o" or state > 3 and "p" or "r";
            setText(slots.clip + row * clipColumns + column, letter == "" and "" or
                letter .. hexColor(clip.Colour.value) .. clip.Name.value);
        end
    end
end

local function updateSteps()
    for step = 0, 15 do
        setText(slots.step + step, stepText(step));
    end
    setText(slots.stepNow, playheadStep() or "");
    setText(slots.stepPage, kompleteKontrolS61.GetStepPage() + 1);
    local current = mpc.tracks.currentTrack;
    local pad = current.Type.value == "Drum" and current.currentInstrument.Index.value or -1;
    setText(slots.pad, pad >= 0 and string.format("%s%02d", string.char(65 + pad // 16 % 8), pad % 16 + 1) or "");
    local parameter = string.match(mpc.controlSurface.qlinks[0].TargetName.value, "\n(.+)$") or "";
    setText(slots.parameter, string.sub(parameter, 1, 1) .. string.lower(string.sub(parameter, 2)));
end

-- What F1-F8 do in the popup that is open. Read when it opens, and now and then after that: the
-- next message can have the same name.
readPopup = function(popup)
    popupButtons, popupPresses = {}, {};
    if popup == "No Popup" then
        return;
    elseif popup == addTrackWindow then
        for i, trackType in ipairs(trackTypes) do
            popupButtons[i] = string.upper(trackType);
            popupPresses[i] = function()
                if addTrackWait > 0 or effects.loading then
                    return;
                end
                addingTrack = false;
                -- The MPC selects the new track. When there is no room it says so and raises an error.
                if pcall(mpc.tracks.CreateTrack, trackType) then
                    show(mpc.tracks.currentTrack.Name.value, "added");
                end
            end;
        end
        popupButtons[addTrackCloseKey] = "CLOSE";
        popupPresses[addTrackCloseKey] = function() addingTrack = false; end;
        return;
    end
    local buttons = mpc.ui.popups.GetButtons();
    if #buttons > 0 then
        for i = 1, math.min(8, #buttons) do
            local name = buttons[i];
            popupButtons[i] = string.upper(name);
            popupPresses[i] = function() mpc.ui.popups.PushButton(name); end;
        end
        return;
    end
    if popupKeys[popup] == nil then
        popupButtons[closeKey] = "CLOSE";
        popupPresses[closeKey] = function() mpc.ui.popups.CloseCurrentPopup(); end;
        return;
    end
    for i = 1, 6 do
        if popupKeys[popup][i] ~= nil then
            popupButtons[i] = popupKeys[popup][i];
            popupPresses[i] = function() mpc.controlSurface["fKey" .. i].Press(); end;
        end
    end
end;

local function updatePopup(popup)
    setText(slots.popup, popupTitles[popup] or string.upper(popup));
    for i = 1, 8 do
        setText(slots.button + i - 1, popupButtons[i] or "");
    end
    setText(slots.correct, popup == "TC" and (mpc.sequencer.quantiser.Enabled.value and "1" or "0") or "");
    setText(slots.strength, math.floor((slow.strength or 100) + 0.5));
end

-- Follow the MPC's screens: Clip Launch, the Step Sequencer and the Track Mixer change what the
-- knobs do.
function display.followMode()
    local mode = mpc.engineMode.CurrentMode.value;
    if mode ~= lastMode then
        kompleteKontrolS61.SetView(mode == "Clip Matrix" and "clips" or mode == "Step Sequencer" and "steps" or nil);
        kompleteKontrolS61.ShowMixer(mode == "Track Mixer" and options.mixerPage == setup.mixerFollows);
        local aperture = kompleteKontrolS61Controls.clipMatrixAperture;
        if mode == "Clip Matrix" then
            aperture.MoveTo(firstTrack(), rowsBefore);
            aperture.Show();
        elseif lastMode == "Clip Matrix" then
            aperture.Hide();
        end
        shownBar = nil;
        stepChecked = nil;
        lastMode = mode;
        addingTrack = false;
        modeOpened = mode == modeOpened and mode or nil;
    end
    if mode == "Clip Matrix" and kompleteKontrolS61Controls.clipMatrixAperture.OriginX.value ~= firstTrack() then
        kompleteKontrolS61Controls.clipMatrixAperture.MoveToColumn(firstTrack());
    end
    if effects.mpcPopup() ~= "No Popup" then
        addingTrack = false;
    end
    local popup = currentPopup();
    if popup ~= popupFor then
        popupFor = popup;
        readPopup(popup);
    end
end

-- What the MPC is doing. See S_STATUS in helper/screens.h.
local function statusText(currentPage)
    local recording, overdubbing = slow.recording or 0, slow.overdubbing or 0;
    local take = overdubbing == 2 and "O" or recording == 2 and "R" or overdubbing == 1 and "o" or recording == 1 and "r" or "-";
    local mode = mpc.engineMode.CurrentMode.value;
    local onPage = mode == "Main Mode" or currentPage == "clips" or currentPage == "steps";
    return take .. (mpc.project.GlobalAutomationFilterType.value == "Write" and "w" or "-") ..
        (mpc.sequencer.quantiser.Enabled.value and "-" or "t") .. (onPage and "" or modeTitles[mode] or string.upper(mode));
end

-- What Shift does, as far as we know: 4 columns of 9 for the screens, in the order of the panel.
local function updateLegend(view)
    for i = 0, 7 do
        local track, index, isMaster = kompleteKontrolS61.GetStrip(i);
        local job = view == "clips" and "ARRANGE" or shiftCaptions[options.shiftKeys];
        local caption = "";
        if view == "steps" then
            caption = "STEP " .. kompleteKontrolS61.GetStepPage() * 8 + i + 1;
        elseif isMaster then
            caption = setup.forMasters(options.shiftKeys) and job or "";
        elseif track ~= nil and (view == "clips" or options.shiftKeys ~= setup.shiftMonitor or setup.hasMonitor(track)) then
            caption = job .. " " .. index + 1;
        end
        setText(slots.button + i, caption);
    end
    local columns = {
        { "SCALE|Grid View", "ARP|Arpeggiator", "UNDO|Redo", "QUANTIZE|TC on or off", "AUTO|Automation off", "METRO|Count-in",
            "PLAY|From the start", "REC|" .. (options.rec == setup.recOverdubs and "Record" or "Overdub"), "STOP|Go to the start" },
        { "M|Unmute all tracks", "S|Unsolo all tracks", "PRESET|Steps of 10", "PAGE|Steps of 8 tracks",
            "SCENE|" .. setup.titleOf(modeButtons[26]), "PATTERN|" .. setup.titleOf(modeButtons[27]), "TRACK|Track View",
            "KEY MODE|Add a track" },
        { "BROWSER|Save the project", "PLUG-IN|Q-Links", "MIXER|" .. setup.titleOf(modeButtons[32]),
            "INSTANCE|" .. setup.titleOf(modeButtons[36]), "MIDI|" .. setup.titleOf(modeButtons[37]), "SETUP|MPC Menu" },
        { "KNOBS|Small steps", "STRIP|Song position", "FIXED VEL|Half Level",
            encoder.home() ~= nil and "ENCODER|MPC data wheel" or "", view == "clips" and "PUSH|Stop all clips" or nil },
    };
    for column = 1, 4 do
        for row = 1, 9 do
            setText(slots.legend + (column - 1) * 9 + row - 1, columns[column][row] or "");
        end
    end
end

function display.update()
    local current = mpc.tracks.currentTrack;
    local _, currentIndex = currentNormalTrack();
    local popup = currentPopup();
    local plugin = current.Type.value == "Plugin" and current.PluginPresetName.value ~= "";
    local presets = plugin and current.Index.value .. " " .. current.PluginPresetIndex.value .. current.PluginPresetName.value or nil;
    if presets ~= presetsFor then
        presetsFor = presets;
        presetNames = {};
    end

    local view = buttonView();
    local currentPage = isIdle() and "idle" or view or knobPages[(kompleteKontrolS61.GetPage())];
    if legendWait ~= nil and currentPage ~= "idle" and view ~= "popup" and view ~= "setup" and not isList[view] then
        updateLegend(view);                              -- before it is shown, so that it is there at once
        currentPage = legendWait == 0 and "legend" or currentPage;
    end
    setText(slots.page, currentPage);
    setText(slots.status, statusText(currentPage));
    setText(slots.message, message.ticks > 0 and message.text or "");
    encoder.updateTexts();
    setText(slots.meters, meterPages[mpc.engineMode.CurrentMode.value] or "");
    setText(slots.number, currentIndex ~= nil and currentIndex + 1 or "");
    setText(slots.name, current.Name.value);
    setText(slots.color, hexColor(current.Colour.value));
    setText(slots.type, current.Type.value == "Send" and "Return" or current.Type.value);
    setText(slots.preset, plugin and current.PluginPresetName.value or "");
    setText(slots.presetNumber, plugin and current.PluginPresetIndex.value + 1 or "");
    setText(slots.position, slow.position or "1 1 00");
    setText(slots.playing, mpc.sequencer.Playing.value and "1" or "0");
    setText(slots.tempo, string.format("%.2f", mpc.project.BPM.value));
    setText(slots.division, slow.division or "");
    setText(slots.swing, kompleteKontrolS61.SwingText(slow.swing or 0));
    setText(slots.progress, slow.progress or 0);
    setText(slots.loop, mpc.sequencer.Loop.value and "1" or "0");
    setText(slots.bars, slow.length ~= nil and math.ceil((slow.length - (slow.first or 0)) / pulsesPerBar) or "");
    local strips = updateTracks();
    if currentPage ~= "idle" then
        updateKnobs(currentPage);
    end
    if currentPage == "mixer" then
        updateMixer(strips);
    elseif currentPage == "perform" then
        updateTrackList(currentIndex);
        updatePresets();
    elseif currentPage == "track" then
        updatePresets();
    elseif currentPage == "effects" or currentPage == "fxlist" then
        effects.update();
    elseif currentPage == "clips" then
        updateClips();
    elseif currentPage == "steps" then
        updateSteps();
    elseif currentPage == "popup" then
        updatePopup(popup);
    elseif currentPage == "types" or currentPage == "remove" then
        instruments.update();
    elseif currentPage == "setup" then
        setup.update();
    end
end

end)();

------------------------------------------ SETUP ----------------------------------------------

-- The Setup page: a tab holds up to 5 options, an option up to 12 choices. In a function of its
-- own, because Lua allows 200 local names in each.
(function()

setup.note, setup.light = 35, 40;

-- Numbers of choices that the rest of the script asks for.
setup.shiftMonitor = 2;
setup.stripRoll, setup.stripFader = 1, 2;
setup.keysScale, setup.keysOff = 1, 3;
setup.mixerFollows = 1;
setup.recOverdubs = 2;

setup.shiftJobs = { { "RecArm", "Record arm" }, { "Monitor" }, { "Mute" }, { "Solo" } };
-- Whether returns, outputs and submixes have it, too.
function setup.forMasters(job)
    return setup.shiftJobs[job][1] == "RecArm" or setup.shiftJobs[job][1] == "Mute";
end
local speeds = { 0.5, 1, 2 };
local idleMinutes = { 1, 3, 10, math.huge };

-- The screens for Scene, Pattern, Instance and MIDI: { the MPC's name for scripts, its name on screen }.
local screens = {
    { "Clip Matrix", "Clip Launch" }, { "Step Sequencer" }, { "Sounds" }, { "MIDI Learn" }, { "Arrange" },
    { "Grid View" }, { "List Edit" }, { "Track View" }, { "Track Mute" }, { "Pad Mixer" }, { "Sample Edit" },
    { "Next Sequence" },
};
-- The ones for the same buttons with Shift.
local moreScreens = {
    { "Arrange" }, { "Grid View" }, { "Sampler" }, { "List Edit" }, { "Song" }, { "Looper" }, { "Track View" },
    { "Track Mute" }, { "Pad Mute" }, { "Sample Edit" }, { "Next Sequence" }, { "XYFX" },
};
local function namesOf(list)
    local names = {};
    for i, screen in ipairs(list) do
        names[i] = screen[2] or screen[1];
    end
    return names;
end
local screenNames, moreScreenNames = namesOf(screens), namesOf(moreScreens);

local levels = { "Low", "Medium", "High" };
local stripJobs = { "Roll", "Fader", "Off" };
local stripHints = { "Roll: Note Repeat, from 1/8 to 1/64.", "Fader: moves the knob touched last." };
local monitorStates = { "Off", "In", "Auto", "Merge" };          -- the MPC numbers them from 0
local automationTypes = { "Read", "Write", "Off" };

local function indexOf(list, value)
    for i, entry in ipairs(list) do
        if entry == value then
            return i;
        end
    end
    return nil;
end

-- An audio track monitors its audio input, but scripts reach only the MIDI monitor, which does nothing
-- there (3.11).
function setup.hasMonitor(track)
    return track.Type.value ~= "Audio" and not masterTypes[track.Type.value];
end

local function setMonitor(name, state)
    mpc.tracks.SetTrackMonitorState(name, state - 1);
    setup.monitors[name] = state;
end

-- An option with a key is one of `options`. The others belong to the current track: get returns the
-- number of the choice and set takes one.
setup.tabs = {
    { title = "Track",
        { name = "Monitor", choices = monitorStates,
            hints = { "In: only what you play. Merge: the track, too.", "Auto: what you play while the track is armed." },
            missing = function(track) return not setup.hasMonitor(track); end,
            get = function(track)
                return setup.hasMonitor(track) and mpc.tracks.GetTrackMonitorState(track.Name.value) + 1 or nil;
            end,
            set = function(track, choice) setMonitor(track.Name.value, choice); end },
        { name = "Record arm", choices = { "Off", "On" },
            hints = { "Armed tracks record when the MPC does." },
            get = function(track) return track.RecArm.value and 2 or 1; end,
            set = function(track, choice) track.RecArm.value = choice == 2; end },
        { name = "Automation", choices = automationTypes,
            hints = { "Read plays the track's automation back.", "Write records it." },
            get = function(track)
                return indexOf(automationTypes, mpc.tracks.GetAutomationFilterType(track.Name.value));
            end,
            set = function(track, choice)
                mpc.tracks.SetAutomationFilterType(track.Name.value, automationTypes[choice]);
            end },
    },
    { title = "Buttons",
        { name = "Rec", key = "rec", choices = { "Record", "Overdub" },
            hints = { "Record replaces what is there, Overdub", "adds to it. Shift + Rec is the other one." } },
        { name = "Scene", key = "scene", choices = screenNames },
        { name = "Pattern", key = "pattern", choices = screenNames, start = 2 },
        { name = "Instance", key = "instance", choices = screenNames, start = 3 },
        { name = "MIDI", key = "midi", choices = screenNames, start = 4 },
    },
    { title = "Buttons with Shift",
        { name = "Shift + F1-F8", key = "shiftKeys", choices = { "Record arm", "Monitor", "Mute", "Solo" },
            hints = { "What Shift + F1-F8 does to a track.", "Monitor: Off, In, Auto, Merge." } },
        { name = "Shift + Scene", key = "shiftScene", choices = moreScreenNames, screens = moreScreens },
        { name = "Shift + Pattern", key = "shiftPattern", choices = moreScreenNames, screens = moreScreens, start = 2 },
        { name = "Shift + Instance", key = "shiftInstance", choices = moreScreenNames, screens = moreScreens, start = 3 },
        { name = "Shift + MIDI", key = "shiftMidi", choices = moreScreenNames, screens = moreScreens, start = 4 },
    },
    { title = "Knobs",
        { name = "Speed", key = "speed", choices = { "Slow", "Normal", "Fast" }, start = 2,
            hints = { "How far a turn moves a value.", "Shift + turn still makes small steps." } },
        { name = "First page", key = "firstPage", choices = { "Q-Links 1", "Q-Links 2", "Track", "Perform", "Effects" },
            hints = { "The page that is there after a restart." } },
    },
    { title = "Touch strip",
        { name = "Drum tracks", key = "drumStrip", choices = stripJobs, hints = stripHints },
        { name = "Other tracks", key = "otherStrip", choices = stripJobs, hints = stripHints, start = 2 },
    },
    { title = "Lights",
        { name = "Keys show", key = "keys", choices = { "Scale + notes", "Notes only", "Off" },
            hints = { "The scale, and in green the notes that sound.", "Drum tracks show the colors of their pads." } },
        { name = "Key brightness", key = "keyLevel", choices = levels,
            hints = { "For the scale and the colors of pads." } },
        { name = "Button brightness", key = "buttonLevel", choices = { "Low", "Medium" },
            hints = { "For buttons that are not switched on." } },
    },
    { title = "Screens",
        { name = "Idle screen after", key = "idle", choices = { "1 min", "3 min", "10 min", "Never" }, start = 2,
            hints = { "Shows a large tempo and position when", "nobody has touched the S61 for this long." } },
        { name = "In the Track Mixer", key = "mixerPage", choices = { "Mixer page", "Knob page" },
            hints = { "What the screens and knobs show while the", "MPC shows its Track Mixer." } },
    },
};

-- The order in which the helper keeps them. New ones go at the end.
local saved = {
    "shiftKeys", "scene", "pattern", "instance", "midi", "speed", "firstPage", "drumStrip", "otherStrip", "keys",
    "keyLevel", "buttonLevel", "idle", "mixerPage", "keysBefore", "rec", "shiftScene", "shiftPattern", "shiftInstance",
    "shiftMidi",
};
local byKey = {};
for _, tab in ipairs(setup.tabs) do
    for _, option in ipairs(tab) do
        if option.key ~= nil then
            byKey[option.key] = option;
        end
    end
end

byKey.keysBefore = { choices = { "Scale + notes", "Notes only" } };    -- what the keys showed before Off

local saveTicks = 20;                                    -- the options are sent again, in case one message is lost
local savesLeft, ticksToSave = 0, 0;
local changed = {};                                      -- options changed here that are not saved yet
local loaded = false;                                    -- before that, saving would replace them with defaults
local received, requests = 0, 0;
local monitorTurn = 0;
local monitorsFrom = nil;                                -- the first track of those that setup.monitors has
local shown, shownFor, showTurn = {}, nil, 0;            -- option of the current track -> its choice

function setup.reset()
    setup.open = false;
    setup.tab = 1;
    setup.rows = {};                                     -- tab -> the option marked
    setup.pick = nil;                                    -- the choice marked while choosing
    setup.pickFor = nil;                                 -- the current track then
    setup.monitors = {};                                 -- track name -> number of its Monitor state
    savesLeft = 0;
    changed = {};
    loaded = false;
    received, requests = 0, 0;
    shown, shownFor = {}, nil;
    for key, option in pairs(byKey) do
        options[key] = option.start or 1;
    end
end
setup.reset();

-- The screen that a mode button opens, with or without Shift.
function setup.screenOf(button, shift)
    local key = button[shift and 3 or 2];
    if key == nil then
        return shift and "Pad Mixer" or "Track Mixer";
    end
    return (byKey[key].screens or screens)[options[key]][1];
end

-- What a screen is called on the MPC, and the one that a mode button opens with Shift.
function setup.nameOf(mode)
    return mode == "Clip Matrix" and "Clip Launch" or mode;
end
function setup.titleOf(button)
    return setup.nameOf(setup.screenOf(button, true));
end

function setup.speed()
    return speeds[options.speed];
end

function setup.idleMs()
    return idleMinutes[options.idle] * 60000;
end

-- Make a new value of an option count at once. Most are read whenever they are needed.
local function apply(key)
    if key == "speed" and kompleteKontrolS61 ~= nil then
        kompleteKontrolS61.SetSpeed(setup.speed());
    elseif key == "keys" or key == "keyLevel" then
        keyLights.sendAgain();
    elseif key == "mixerPage" then
        lastMode = nil;
    end
end

local function save()
    local bytes = {};
    for i, key in ipairs(saved) do
        bytes[i] = 32 + options[key] - 1;
    end
    kompleteKontrolS61Controls.midiOut.SendMIDISysex(helperId .. "\6" .. string.char(table.unpack(bytes)), helperPortIndex);
end

function setup.saveAgain()
    if savesLeft > 0 and loaded then
        ticksToSave = ticksToSave - 1;
        if ticksToSave <= 0 then
            savesLeft = savesLeft - 1;
            ticksToSave = saveTicks;
            save();
            if savesLeft == 0 then
                changed = {};
            end
        end
    end
end

function setup.set(key, choice)
    if key == "keys" and options.keys ~= setup.keysOff then
        options.keysBefore = options.keys;
        changed.keysBefore = true;
    end
    options[key] = choice;
    changed[key] = true;
    apply(key);
    savesLeft, ticksToSave = 3, 0;
end

-- An option from the helper, sent when this script asks for the controls. number: its place in `saved`.
function setup.load(number, value)
    local key = saved[number];
    received = received + 1;
    if key == nil then
        return;
    end
    if key == "buttonLevel" then
        value = math.min(value, #byKey[key].choices - 1);        -- there was a third level once
    end
    if byKey[key].choices[value + 1] ~= nil and not changed[key] then
        options[key] = value + 1;
        apply(key);
    end
    if key == "firstPage" and kompleteKontrolS61 ~= nil then
        kompleteKontrolS61.SetFirstPage(({ 1, 2, 3, 5, 4 })[options.firstPage]);     -- Effects is the newest choice
    end
end

-- The helper has sent all options. If one was lost, ask again.
function setup.allSent(count)
    if received == count then
        loaded = true;
        requests = 0;
    elseif requests < 3 then
        requests = requests + 1;
        kompleteKontrolS61Controls.TakeControls(true);
    end
    received = 0;
end

-- Read Monitor of one track shown on the Mixer or Track page or moved in Clip Launch, a different one
-- each time.
-- onlyNew: of one that was not read yet; returns false if there is none.
function setup.readMonitor(onlyNew)
    local page = buttonView() == nil and knobPages[(kompleteKontrolS61.GetPage())] or "";
    local shown = page == "mixer" or page == "track" or kompleteKontrolS61.MovesMonitorOfClips();
    if not shown or kompleteKontrolS61.MastersShown() then
        setup.monitors = {};                             -- the MPC can change them until they are shown again
        return false;
    end
    local first = firstTrack();
    if first ~= monitorsFrom then
        setup.monitors, monitorsFrom = {}, first;
    end
    local count = math.min(tracksPerGroup, mpc.tracks.normalTracks.Count.value - first);
    for _ = 1, count do
        monitorTurn = (monitorTurn + 1) % count;
        local track = mpc.tracks.normalTracks[first + monitorTurn];
        local name = track.Name.value;
        if (page ~= "track" or first + monitorTurn == mpc.tracks.currentTrack.Index.value) and
            setup.hasMonitor(track) and (not onlyNew or setup.monitors[name] == nil) then
            setup.monitors[name] = mpc.tracks.GetTrackMonitorState(name) + 1;
            return true;
        end
    end
    return false;
end

-- Off, In, Auto, Merge, Off...
function setup.stepMonitor(track)
    if not setup.hasMonitor(track) then
        kompleteKontrolS61Controls.StepMonitor(track, 0);
        return;
    end
    local name = track.Name.value;
    local state = (mpc.tracks.GetTrackMonitorState(name) + 1) % #monitorStates + 1;
    setMonitor(name, state);
    show(name, "Monitor " .. monitorStates[state]);
end

-- Monitor of a track for the screens, or "" if it is not known or cannot be set from here.
function kompleteKontrolS61Controls.MonitorText(track)
    return setup.hasMonitor(track) and string.upper(monitorStates[setup.monitors[track.Name.value]] or "") or "";
end

function kompleteKontrolS61Controls.HasMonitor(track)
    return setup.hasMonitor(track);
end

-- A knob turned: a number of states on, no further than the first or last one.
function kompleteKontrolS61Controls.StepMonitor(track, places)
    local name = track.Name.value;
    if masterTypes[track.Type.value] then
        show(name, "no monitor");
    elseif not setup.hasMonitor(track) then
        show(name, "set it on the MPC");
    else
        local now = mpc.tracks.GetTrackMonitorState(name) + 1;
        local state = math.max(1, math.min(#monitorStates, now + places));
        if state ~= now then
            setMonitor(name, state);
        end
        setup.monitors[name] = state;                    -- the MPC may have changed it since
        show(name, "Monitor " .. monitorStates[state]);
    end
end

local function markedOption()
    return setup.tabs[setup.tab][setup.rows[setup.tab] or 1];
end

-- The number of an option's choice now, or nil if it needs a normal track and none is selected.
local function choiceOf(option)
    if option.key ~= nil then
        return options[option.key];
    end
    local track = currentNormalTrack();
    return track ~= nil and option.get(track) or nil;
end

-- Tells the current track from another one that takes its place in the list.
local function trackId(track, index)
    return track ~= nil and index .. " " .. track.Name.value or nil;
end

local function limit(value, last)
    return math.max(1, math.min(last, value));
end

function setup.showTab(tab)
    if setup.tabs[tab] ~= nil then
        setup.tab = tab;
        setup.pick = nil;
    end
end

-- The encoder turned.
function setup.turn(count)
    if setup.pick ~= nil then
        setup.pick = limit(setup.pick + count, #markedOption().choices);
    else
        setup.rows[setup.tab] = limit((setup.rows[setup.tab] or 1) + count, #setup.tabs[setup.tab]);
    end
end

-- The encoder pushed: start choosing, or keep the choice that is marked.
function setup.push()
    local option = markedOption();
    local track, index = currentNormalTrack();
    if option.key == nil and track == nil then
        show(option.name, "select a normal track");
    elseif option.missing ~= nil and option.missing(track) then
        show(option.name, "only on the MPC");
    elseif setup.pick == nil then
        setup.pick = limit(choiceOf(option) or 1, #option.choices);
        setup.pickFor = trackId(track, index);
    elseif option.key ~= nil then
        setup.set(option.key, setup.pick);
        setup.pick = nil;
    else
        if trackId(track, index) == setup.pickFor then
            option.set(track, setup.pick);
            shown = {};
        end
        setup.pick = nil;
    end
end

-- The encoder pushed to a side: left cancels a choice.
function setup.step(note)
    if note == cursorUpNote or note == cursorDownNote then
        local step = setup.pick ~= nil and #markedOption().choices > 4 and 3 or 1;     -- choices in rows of 3
        setup.turn(note == cursorUpNote and -step or step);
    elseif setup.pick == nil then
        setup.showTab(setup.tab + (note == cursorLeftNote and -1 or 1));
    elseif note == cursorLeftNote then
        setup.pick = nil;
    end
end

-- The Setup button. With Shift it is the MPC's Menu, for which the MPC must not see Shift: together
-- they open the Browser.
function setup.pressed()
    if held[shiftNote] then
        setup.open = false;
        withoutShift(mpc.controlSurface.menu.Press);
    elseif kompleteKontrolS61 == nil or mpc.tracks.normalTracks.Count.value == 0 then
        show("Setup", "add a track first");              -- the screens stand still
    elseif effects.mpcPopup() ~= "No Popup" then
        show("Setup", "close the MPC's window first");
    else
        setup.open = not setup.open;
        setup.pick = nil;
    end
end

-- choiceOf for the screen, without asking the MPC again each time.
local function shownChoice(option)
    if shown[option] == nil then
        shown[option] = choiceOf(option);
    end
    return shown[option];
end

function setup.update()
    local tab, option = setup.tabs[setup.tab], markedOption();
    local track, index = currentNormalTrack();
    local id = trackId(track, index);
    if option.key == nil and setup.pick ~= nil and id ~= setup.pickFor then
        setup.pick = nil;                                -- another track was selected meanwhile
    end
    if id ~= shownFor then
        shown, shownFor = {}, id;
    end
    showTurn = (showTurn + 1) % 10;
    shown[tab[showTurn + 1] or 0] = nil;                 -- read one again: the MPC may have changed it
    setText(slots.tab, setup.tab - 1);
    if setup.tab == 1 and track ~= nil then
        setText(slots.title, (index + 1) .. "  " .. track.Name.value);
        setText(slots.titleColor, hexColor(track.Colour.value));
    else
        setText(slots.title, setup.tab == 1 and "Select a normal track" or tab.title);
        setText(slots.titleColor, "");
    end
    for i = 1, 5 do
        setText(slots.option + i - 1, tab[i] ~= nil and tab[i].name or "");
        local missing = tab[i] ~= nil and tab[i].missing ~= nil and track ~= nil and tab[i].missing(track);
        setText(slots.optionValue + i - 1, missing and "On the MPC" or
            tab[i] ~= nil and tab[i].choices[shownChoice(tab[i])] or "");
    end
    setText(slots.optionRow, (setup.rows[setup.tab] or 1) - 1);
    for i = 1, 12 do
        setText(slots.choice + i - 1, string.upper(option.choices[i] or ""));
    end
    local now = shownChoice(option);
    setText(slots.choiceNow, now ~= nil and now - 1 or "");
    setText(slots.choicePick, setup.pick ~= nil and setup.pick - 1 or "");
    for i = 1, 2 do
        setText(slots.hint + i - 1, option.hints ~= nil and option.hints[i] or "");
    end
end

end)();

------------------------------------------ EFFECTS --------------------------------------------

-- Page 4 of the knobs. A script cannot see which effects a track has. It can save them to a file, though,
-- and load them from one. The helper reads that file, knows every effect, preset and rack, and writes the
-- file with a change (see helper/effects.h). In a function of its own, because Lua allows 200 local
-- names in each.
(function()

local savedFile, changedFile = "/tmp/s61fx/now.xfx", "/tmp/s61fx/next.xfx";
local effectSlots = 4;
local rowsPerPush = 6;                                   -- the encoder pushed up or down in the list
local withoutEffects = { MIDI = true, CV = true };       -- track types
local noSlot = 9;                                        -- none is marked
local trackTicks = 6;                                    -- a new track's effects are read after this rest
local knobTicks = 8;                                     -- a preset is loaded once its knob has rested this long
local answerTicks = 60;                                  -- a step that takes longer has failed
local maxMisses = 2;                                     -- then wait for a touch: each read shows a window on the MPC
local quietTicks = 10;
local stateTicks = 4;                                    -- how often one of the on and off states is read
local recentMs = 1000;
-- Answers of the helper.
local load, save, closed, changed, failed, opened, unread, shown, group = 1, 2, 3, 4, 5, 6, 7, 16, 32;

local busy, quiet;                                       -- the MPC saves or loads for us, or just did
local track;                                             -- whose effects the page shows
-- What is being done, one at a time, or nil. kind: "read", "knobs" (load the presets that the knobs were
-- turned to) or "choice" (load what was chosen in the list). step: "file" (let the MPC save the effects),
-- "saved", "asked" (the helper is at work), "answered", "load", "loaded". Another track, a window of the MPC or no
-- answer drops all of it.
local job;
local owed;                                              -- ticks to wait for the answer to a job that was dropped, or
                                                         -- nil. Nothing starts before: it would pass for its own
local readIn, knobIn;                                    -- ticks until a read, or until a knob has rested, or nil
local misses;                                            -- reads in a row that failed
local slot;                                              -- 0-3: the one marked
local used;                                              -- 1, 2, 4 and 8 for the slots with an effect, or nil
local on, allOn, stateTurn;                              -- on[0-3]
local placeBefore;                                       -- the MPC's screen and window at the last tick

function effects.reset()
    effects.open = false;                                -- the list is there
    effects.group = nil;                                 -- the type of effects it shows, 0-7
    effects.connected = false;                           -- the helper has the S61's controls
    effects.stale = false;                               -- something may have changed them: read them again
    effects.loading = false;                             -- the MPC loads effects into the current track
    busy, quiet = false, 0;
    owed = job ~= nil and job.step == "asked" and answerTicks or nil;
    track, job, readIn, knobIn, misses = nil, nil, nil, nil, 0;
    slot, used = 0, nil;
    on, allOn, stateTurn = {}, true, 0;
    placeBefore = nil;
end

-- The MPC's window, without the one that it shows for a moment while it saves or loads for us.
function effects.mpcPopup()
    local popup = mpc.engineMode.CurrentPopup.value;
    return popup == "Progress" and quiet > 0 and "No Popup" or popup;
end

local function tell(command, a, b)
    a, b = math.max(-32, math.min(63, a or 0)), math.max(-32, math.min(63, b or 0));
    kompleteKontrolS61Controls.midiOut.SendMIDISysex(helperId .. "\7" .. command .. string.char(64 + a, 64 + b),
        helperPortIndex);
end

local function hasEffects()
    return not withoutEffects[mpc.tracks.currentTrack.Type.value];
end
effects.possible = hasEffects;

local function isPage()
    local mode = mpc.engineMode.CurrentMode.value;
    return effects.connected and kompleteKontrolS61 ~= nil and knobPages[(kompleteKontrolS61.GetPage())] == "effects" and
        mode ~= "Clip Matrix" and mode ~= "Step Sequencer" and mpc.tracks.normalTracks.Count.value > 0;
end

local function isChoosing()
    return job ~= nil and job.kind == "choice";
end

-- The effects that were switched on or off while the MPC loaded: it loads them as they were before.
local function switchAgain()
    for which, state in pairs(job.switches) do
        mpc.tracks.SetInsertEnabled(track, which, state);
    end
end

local function drop()
    if job ~= nil and job.step == "asked" then
        owed = answerTicks;
    elseif job ~= nil and job.step == "loaded" then
        switchAgain();
    end
    job = nil;
end

-- Close the list. The helper takes the choice from it, so that ends too, unless its file is there already.
local function close()
    if isChoosing() and job.step ~= "load" and job.step ~= "loaded" then
        drop();
    end
    if effects.open then
        effects.open = false;
        tell("C");
    end
end

local function goTo(step)
    job.step, job.ticks = step, answerTicks;
end

local function start(kind, step)
    job = { kind = kind, switches = {} };
    goTo(step);
end

-- Show nothing until the effects have been read again.
local function forget()
    drop();
    knobIn, used = nil, nil;
    on, allOn, effects.stale = {}, true, false;
    tell("X");
    readIn = trackTicks;
end

-- The MPC did not save, a message was lost, or the helper has gone.
local function fail()
    local kind = job.kind;
    misses = misses + 1;
    close();
    forget();
    if kind ~= "read" then
        show("Effects", "cannot be changed");
    elseif misses == maxMisses then
        show("Effects", "cannot be read");
    end
end

-- The MPC runs our timer while it saves or loads, and nothing else may start then.
local function run(call, ...)
    busy, quiet = true, quietTicks;
    local ok, result = pcall(call, ...);
    busy = false;
    return ok and result ~= false;
end
effects.run = run;

local function readState(which)
    if which == effectSlots then
        allOn = mpc.tracks.GetGlobalInsertEnabled(track);
    else
        on[which] = mpc.tracks.GetInsertEnabled(track, which);
    end
end

-- The next step of the job. The current track is the job's, and no window is up.
local function advance()
    local this = job;
    if job.step == "file" then
        local saved = run(mpc.project.SaveTrackFXRack, track, savedFile);
        if job ~= this then
            return;
        elseif saved then
            goTo("saved");
        else
            fail();
        end
    elseif job.step == "saved" and job.kind == "read" and knobIn ~= nil then
        job, readIn = nil, 1;                            -- a knob was turned meanwhile: its change first
    elseif job.step == "saved" then
        goTo("asked");
        tell(job.kind == "read" and "N" or "G", job.kind == "choice" and 1 or 0);
    elseif job.step == "load" then
        effects.loading = true;
        run(mpc.project.Load, changedFile);              -- it always returns true, so read them again
        effects.loading = false;
        if job == this then
            goTo("loaded");
        end
    elseif job.step == "loaded" then
        switchAgain();
        if isChoosing() then
            close();
        end
        job, readIn = nil, 1;
    end
end

local function countDown(ticks)
    return ticks ~= nil and math.max(0, ticks - 1) or nil;
end

-- Whose effects the page shows, and whether to read them again.
local function follow(name)
    local mode, window = mpc.engineMode.CurrentMode.value, effects.mpcPopup();
    local place = mode .. "/" .. window;
    if placeBefore ~= nil and place ~= placeBefore then
        -- After the MPC's own pages of effects at once, else with the next touch: the MPC shows a window for
        -- a moment each time.
        effects.stale = true;
        if string.find(placeBefore, "[Ff][Xx]") or string.find(placeBefore, "Effect") then
            readIn = readIn or trackTicks;
        end
    end
    placeBefore = place;
    if track ~= nil and track ~= name or (job ~= nil or knobIn ~= nil) and window ~= "No Popup" then
        close();                                         -- the MPC loads into the current track only, and in a
        drop();                                          -- window the effects can become other ones
        track, knobIn = nil, nil;
    end
    if not isPage() or idle then
        close();
        if job == nil and knobIn == nil then             -- a change is still finished
            track, readIn = nil, nil;
        end
    elseif track == nil then
        track, misses = name, 0;
        forget();
    elseif effects.stale and readIn == nil and (kompleteKontrolS61Controls.timer.Now() - lastTouch) & 0xFFFFFFFF < recentMs then
        readIn = trackTicks;
    end
    if not hasEffects() then
        readIn = nil;
    end
    if effects.open and (buttonView() ~= "fxlist" or not encoder.modes[mode]) then
        close();                                         -- a window, the Setup page or another screen came up
    end
end

function effects.tick()
    if busy or instruments.loading() or kompleteKontrolS61 == nil or mpc.tracks.normalTracks.Count.value == 0 then
        return;
    end
    local popup = mpc.engineMode.CurrentPopup.value;
    quiet = popup == "Progress" and quiet or math.max(0, quiet - 1);
    follow(mpc.tracks.currentTrack.Name.value);
    readIn, knobIn, owed = countDown(readIn), countDown(knobIn), countDown(owed);
    if owed == 0 then
        owed = nil;
    end
    if job ~= nil then
        job.ticks = job.ticks - 1;
        if job.ticks <= 0 then
            fail();
        end
    end
    if popup ~= "No Popup" or owed ~= nil then
        return;
    elseif job ~= nil then
        advance();
    elseif knobIn == 0 then
        knobIn = nil;
        start("knobs", "file");
    elseif readIn == 0 and knobIn == nil and misses < maxMisses then
        start("read", "file");
        job.outdated = effects.stale;
        readIn, effects.stale = nil, false;
    elseif track ~= nil and hasEffects() then
        stateTurn = (stateTurn + 1) % ((effectSlots + 1) * stateTicks);
        if stateTurn % stateTicks == 0 then
            readState(stateTurn // stateTicks);
        end
    end
end

-- An answer of the helper.
function effects.answered(answer)
    if answer >= group then
        effects.group = answer - group;
    elseif answer == closed then
        close();
    elseif owed ~= nil then
        owed = nil;                                      -- its job was dropped meanwhile
    elseif job == nil or job.step ~= "asked" then
        return;
    elseif job.kind == "read" then
        if answer >= shown then
            job, used, misses = nil, answer - shown, 0;
            for which = 0, effectSlots do
                readState(which);
            end
        else
            goTo("answered");
            fail();
        end
    elseif answer == opened then
        job = nil;
    elseif answer == load then
        kompleteKontrolS61Controls.ShowMessage("Effects", "loading");
        goTo("load");
    elseif answer == save then
        goTo("file");
    elseif answer == changed or answer == failed then
        goTo("answered");
        close();
        job, readIn = nil, 1;
        if answer == failed then
            show("Effects", "cannot be changed");
        end
    end
end

-- The encoder turned: another slot, or another line of the list.
function effects.turn(count)
    if not effects.open then
        slot = math.max(0, math.min(effectSlots - 1, slot + count));
    elseif not isChoosing() then
        tell("T", count);
    end
end

-- The encoder pushed: open the list, or take the line marked in it.
function effects.push()
    misses = 0;                                          -- if they could not be read, try again
    if not effects.open then
        if used ~= nil then
            effects.open = true;
            tell("O", slot);
        end
    elseif knobIn == nil and owed == nil and (job == nil or job.kind == "read" and job.step ~= "asked") then
        start("choice", "asked");
        tell("P");
    end
end

-- The encoder pushed to a side in the list.
function effects.step(note)
    if isChoosing() then
        return;
    elseif note == cursorUpNote or note == cursorDownNote then
        tell("T", note == cursorUpNote and -rowsPerPush or rowsPerPush);
    else
        tell(note == cursorLeftNote and "L" or "R");
    end
end

-- F1-F8 in the list.
function effects.showGroup(number)
    if not isChoosing() then
        tell("F", number);
    end
end

-- A knob turned: another preset, or on and off.
function kompleteKontrolS61Controls.TurnEffect(which, isPreset, places)
    misses = 0;
    if effects.open or not hasEffects() or used == nil or track ~= mpc.tracks.currentTrack.Name.value then
        return;
    end
    slot = which;
    if used >> which & 1 == 0 then
        show("Effect " .. which + 1, "none yet");
    elseif not isPreset then
        on[which] = places > 0;
        if job ~= nil and job.kind ~= "read" then
            job.switches[which] = on[which];             -- the MPC loads what it saved before: once more after it
        end
        if not effects.loading then
            mpc.tracks.SetInsertEnabled(track, which, on[which]);
        end
        show("Effect " .. which + 1, on[which] and "on" or "off");
    elseif knobIn == nil and (job == nil and effects.stale or job ~= nil and job.outdated) then
        readIn = job == nil and 1 or readIn;             -- the preset may be another one by now: read it first
    else
        tell("K", which, places);
        knobIn = knobTicks;
    end
end

-- Another track must not be selected then: the MPC loads into the current one.
function kompleteKontrolS61Controls.IsLoadingEffects()
    return effects.loading;
end

function effects.update()
    for which = 0, effectSlots - 1 do
        setText(slots.effectOn + which, on[which] == false and "0" or "1");
    end
    setText(slots.effectSlot, hasEffects() and (encoder.modes[mpc.engineMode.CurrentMode.value] and slot or noSlot) or "");
    setText(slots.effectsOn, allOn and "1" or "0");
end

end)();

---------------------------------------- INSTRUMENTS ------------------------------------------

-- What the encoder opens from the fields of the Track page: the instruments for a plugin track, the keygroups
-- for a keygroup track, the types that any track can change to, and the question whether to remove it.
-- The helper finds the instruments and keygroups and tells the path of the one chosen (see helper/instruments.h).
-- Loading a preset file changes nothing but the instrument. A keygroup file is a whole track, so what the
-- track had goes back after it: its volume, pan, sends, mute, solo, monitor, color and effects, and whether
-- those are on. The type changes the same way, with the file of an empty track. The MPC keeps the notes, but
-- an audio track cannot hold any.
-- In a function of its own, because Lua allows 200 local names in each.
(function()

local folder = "/tmp/s61fx/";
local pathFile, keptFile = folder .. "path.lua", folder .. "keep.xfx";
local kinds = { Plugin = "plugins", Keygroup = "keygroups" };                              -- track type -> list
local rowsPerPush = 6;                                   -- the encoder pushed up or down
local answerTicks = 60;                                  -- an answer that takes longer is not coming
local openTicks = 200;                                   -- the helper reads all plugins first
local kept = { "Volume", "Pan", "Send1", "Send2", "Send3", "Send4" };
local switches = { "Mute", "Solo" };
-- Types of tracks, as the helper numbers them from 0. sound: it has a volume, sends and effects of its own.
local types = {
    { name = "Drum", sound = true, own = "The drum kit" }, { name = "Keygroup", sound = true, own = "The keygroup" },
    { name = "Plugin", sound = true, own = "The instrument" }, { name = "MIDI", own = "The MIDI settings" },
    { name = "CV", own = "The CV settings" }, { name = "Audio", sound = true, own = "The recordings" },
};
-- Answers of the helper.
local load, closed, opened, failed, hasEffects, noEffects, written, tab = 64, 65, 66, 67, 68, 69, 70, 72;

instruments.tabs = { plugins = 3, keygroups = 3 };

local index, name;                                       -- of the track that the list is for
local from, pick;                                        -- its type as a number of `types`, and the line marked
-- What is being done, or nil. step: "open" (the helper gets the list ready), "chosen" (it is asked for the
-- path), "write" (it writes the empty track), "save" (let the MPC save the effects), "effects" (the helper is
-- asked whether there are any), "load".
local job;
local working;                                           -- the MPC runs our timer while it saves or loads
local undone;                                            -- what the last keygroup put on the MPC's Undo list, or nil
local pushes = 0;                                        -- numbers the questions for a path

function instruments.reset()
    instruments.open = nil;                              -- the list that is there: one of `kinds`, "types" or
                                                         -- "remove"
    instruments.tab = nil;
    index, name, job, undone = nil, nil, nil, nil;       -- the MPC may still be loading: `working` stays
end

-- The list that a push opens, or nil.
function instruments.possible()
    return effects.connected and kinds[mpc.tracks.currentTrack.Type.value] or nil;
end

-- Whether the track is one whose type can change: not a return, an output or a submix.
function instruments.canChange()
    return effects.connected and currentNormalTrack() ~= nil;
end

-- The screens stand still while there is no track at all, so the last one stays.
function instruments.canRemove()
    return instruments.canChange() and mpc.tracks.normalTracks.Count.value > 1;
end

-- Scripts can go through the presets of plugins that bring their own list, but not of the MPC's own ones.
function instruments.hasPresets()
    local track = mpc.tracks.currentTrack;
    if track.PluginPresetIndex.value > 0 or (presetNames[4] or "") ~= "" then
        instruments.listed = track.Name.value;           -- the names are gone for a moment after each step
    end
    return instruments.listed == track.Name.value;
end

function instruments.loading()
    return job ~= nil and job.step ~= "open" and job.step ~= "chosen" or working;
end

local function tell(command, a)
    kompleteKontrolS61Controls.midiOut.SendMIDISysex(helperId .. "\7" .. command ..
        string.char(64 + math.max(-32, math.min(63, a or 0))), helperPortIndex);
end

local function close()
    if instruments.tabs[instruments.open] ~= nil then
        tell("C");
    end
    instruments.open = nil;
end

local function goTo(step, ticks)
    job.step, job.ticks = step, ticks or answerTicks;
end

local function fail()
    local what = instruments.open == "types" and "cannot be changed" or "cannot be loaded";
    job = nil;
    close();
    show(mpc.tracks.currentTrack.Name.value, what);
end

local function isThere()
    local current = mpc.tracks.currentTrack;
    return current.Index.value == index and current.Name.value == name and
        (instruments.tabs[instruments.open] == nil or kinds[current.Type.value] == instruments.open) and
        (instruments.open ~= "types" or types[from].name == current.Type.value);
end

-- The first thing that differs from what the track had, or nil.
local function changed(track, before)
    for _, what in ipairs(kept) do
        if before[what] ~= nil and math.abs(track[what].value - before[what]) > 0.0001 then
            return what;
        end
    end
    for _, what in ipairs(switches) do
        if track[what].value ~= before[what] then
            return what;
        end
    end
    return before.name ~= nil and track.Name.value ~= before.name and "Name" or nil;
end

-- Give the track back what the file changed. Only that: each is a step of the MPC's Undo.
local function restore(track, before)
    if before.name ~= nil and track.Name.value ~= before.name then
        track.Name.value = before.name;                  -- first: the rest goes by the name
    end
    for _, what in ipairs(kept) do
        if before[what] ~= nil and math.abs(track[what].value - before[what]) > 0.0001 then
            track[what].value = before[what];
        end
    end
    for _, what in ipairs(switches) do
        if track[what].value ~= before[what] then
            track[what].value = before[what];
        end
    end
    local name = before.name or track.Name.value;
    if mpc.tracks.GetTrackMonitorState(name) ~= before.monitor then
        mpc.tracks.SetTrackMonitorState(name, before.monitor);
    end
    if track.Colour.value ~= before.color then
        mpc.tracks.SetTrackColour(name, before.color);
    end
    if before.both and mpc.tracks.GetGlobalInsertEnabled(name) ~= before.effectsOn then
        mpc.tracks.SetGlobalInsertEnabled(name, before.effectsOn);
    end
end

-- Undo takes back one step at a time. Nobody wants to undo each of ours: take back all of them at once.
-- Not after anything else was done or undone, here or on the MPC: the timer looks for that.
local function checkUndo()
    if undone ~= nil and (mpc.commandManager.NumCommands() ~= undone.last or mpc.commandManager.CanRedo()) then
        undone = nil;
    end
end

-- Returns whether it did.
function instruments.undo()
    if working then
        return false;
    end
    checkUndo();
    local history, all = mpc.commandManager, undone;
    undone = nil;
    local track = all ~= nil and mpc.tracks.normalTracks[all.at] or nil;
    if track == nil then
        return false;
    end
    -- The MPC adds a change to its last step if that was one of the same value.
    if changed(track, all.before) ~= nil then
        return false;
    end
    working = true;
    for _ = all.first + 1, all.last do
        effects.run(history.Undo);
    end
    track = mpc.tracks.normalTracks[all.at];
    if all.before.effectsOn == false and track ~= nil then
        -- The MPC brings effects back switched off one by one if they were switched off as a whole.
        for which, on in pairs(all.before.on) do
            if mpc.tracks.GetInsertEnabled(track.Name.value, which) ~= on then
                mpc.tracks.SetInsertEnabled(track.Name.value, which, on);
            end
        end
    end
    working = false;
    show(mpc.tracks.currentTrack.Name.value, "is back");
    return true;
end

-- Load a file that is a whole track. to: the type that it makes the track, when it is an empty one: then the
-- name stays, and the volume and effects if both types have them.
local function loadTrack(path, hasOwn, to)
    local at, before = index, {};                        -- index is gone if the keyboard is unplugged meanwhile
    local track = mpc.tracks.normalTracks[at];
    local both = to == nil or to.sound and types[from].sound;
    if both then
        for _, what in ipairs(kept) do
            before[what] = track[what] ~= nil and track[what].value or nil;
        end
    end
    if to == nil or types[from].sound then
        before.both = both;
        before.effectsOn, before.on = mpc.tracks.GetGlobalInsertEnabled(track.Name.value), {};
        for which = 0, 3 do
            before.on[which] = mpc.tracks.GetInsertEnabled(track.Name.value, which);
        end
    end
    for _, what in ipairs(switches) do
        before[what] = track[what].value;
    end
    before.name = to ~= nil and track.Name.value or nil;
    before.monitor = mpc.tracks.GetTrackMonitorState(track.Name.value);
    before.color = track.Colour.value;
    if not effects.run(mpc.project.Load, path) then
        return false;
    end
    local first = mpc.commandManager.NumCommands() - 1;  -- counted here: what could be redone before is gone now
    track = mpc.tracks.normalTracks[at];
    if track == nil or track.Type.value ~= (to ~= nil and to.name or "Keygroup") then
        return false;
    end
    pcall(restore, track, before);                       -- whatever happens, Undo has to know of the change
    local good = not hasOwn or mpc.tracks.currentTrack.Index.value == at and effects.run(mpc.project.Load, keptFile);
    local last = mpc.commandManager.NumCommands();
    undone = last > first and { first = first, last = last, at = at, before = before } or nil;
    return good;
end

local function loadIt()
    local path, hasOwn, to, good = job.path, job.effects, job.to, nil;
    working, effects.loading = true, true;
    if instruments.open == "plugins" then
        good = effects.run(mpc.project.Load, path);
    else
        local ran, result = pcall(loadTrack, path, hasOwn, to);
        good = ran and result;
    end
    working, effects.loading = false, false;
    effects.stale = true;
    presetsFor, instruments.listed = nil, nil;           -- two instruments can have a preset of the same name
    if not good then
        fail();
        return;
    end
    job = nil;
    close();
    if to ~= nil then
        encoder.stepField("track", 1);                   -- on to its instrument or keygroup
        show(mpc.tracks.currentTrack.Name.value, "now " .. to.name);
        return;
    end
    local current = mpc.tracks.currentTrack;
    show(current.Name.value, current.Type.value == "Plugin" and current.PluginPresetName.value ~= "" and
        current.PluginPresetName.value or "loaded");
end

function instruments.tick()
    if working then
        return;
    end
    checkUndo();
    if not instruments.open then
        return;
    end
    local mode, window = mpc.engineMode.CurrentMode.value, effects.mpcPopup();
    if job ~= nil and mpc.engineMode.CurrentPopup.value == "Progress" then
        return;                                          -- the MPC is still saving
    elseif buttonView() ~= instruments.open or not encoder.modes[mode] or not isThere() or idle or
        kompleteKontrolS61 == nil or knobPages[(kompleteKontrolS61.GetPage())] ~= "track" then
        job = nil;
        close();
    elseif job == nil then
        return;
    elseif job.step == "save" then
        working = true;
        local saved = effects.run(mpc.project.SaveTrackFXRack, mpc.tracks.currentTrack.Name.value, keptFile);
        working = false;
        if job == nil then
            return;                                      -- the keyboard was unplugged meanwhile
        elseif saved then
            goTo("effects");
            tell("E");
        else
            fail();
        end
    elseif job.step == "load" then
        loadIt();
    else
        job.ticks = job.ticks - 1;
        if job.ticks <= 0 then
            fail();
        end
    end
end

-- An answer of the helper.
function instruments.answered(answer)
    if answer >= tab then
        instruments.tab = answer - tab;
        if job ~= nil and job.step == "open" then
            job = nil;
        end
    elseif working then
        return;                                          -- too late for it
    elseif answer == closed then
        job = nil;
        close();
    elseif job == nil then
        return;                                          -- the list was closed meanwhile
    elseif answer == opened then
        job = nil;
    elseif answer == written and job.step == "write" then
        goTo(types[from].sound and job.to.sound and "save" or "load");
    elseif answer == load and job.step == "chosen" then
        local ok, path, number = pcall(dofile, pathFile);
        if ok and number ~= pushes then
            return;                                      -- a late answer to a push before this one
        elseif not ok or type(path) ~= "string" then
            fail();
            return;
        end
        job.path = path;
        kompleteKontrolS61Controls.ShowMessage(mpc.tracks.currentTrack.Name.value, "loading");
        goTo(instruments.open == "keygroups" and "save" or "load");
    elseif (answer == hasEffects or answer == noEffects) and job.step == "effects" then
        job.effects = answer == hasEffects;
        goTo("load");
    elseif answer == failed then
        fail();
    end
end

-- Open one of the lists for the current track.
local function open(kind)
    if effects.loading or working then
        return false;
    end
    instruments.open, instruments.tab = kind, nil;
    index, name = mpc.tracks.currentTrack.Index.value, mpc.tracks.currentTrack.Name.value;
    from, pick = nil, 1;
    for i, entry in ipairs(types) do
        if entry.name == mpc.tracks.currentTrack.Type.value then
            from = i;
        end
    end
    return true;
end

local function removeIt()
    local track = mpc.tracks.normalTracks[index];
    if not isThere() or not instruments.canRemove() or track == nil or track.Name.value ~= name then
        close();
        return;
    end
    local was, count = name, mpc.tracks.normalTracks.Count;
    local all = count.value;
    close();
    pcall(mpc.clipMatrix.DeleteTrack, mpc.tracks.currentTrack.Index.value);
    effects.stale = true;
    show(was, count.value < all and "removed" or "cannot be removed");
end

-- The encoder turned on the Track page's TYPE: the list opens on the next one.
function instruments.openTypes(count)
    if instruments.canChange() and open("types") then
        if from == nil then
            close();                                     -- a type that is not in the list
            return;
        end
        pick = from;
        instruments.turn(count);
    end
end

function instruments.openRemove()
    if instruments.canRemove() then
        open("remove");
    end
end

-- The encoder pushed: open the list, or take the line marked in it.
function instruments.push()
    if not instruments.open then
        local kind = instruments.possible();
        if kind ~= nil and open(kind) then
            job = {};
            goTo("open", openTicks);
            tell("I", kind == "keygroups" and 1 or 0);
        end
    elseif job ~= nil then
        return;
    elseif instruments.open == "remove" then
        if pick == 2 then
            removeIt();
        else
            close();
        end
    elseif instruments.open == "types" then
        if pick == from then
            close();
            return;
        elseif not isThere() then
            close();
            return;
        end
        job = { to = types[pick], path = folder .. types[pick].name .. ".xpm" };
        goTo("write");
        tell("Y", pick - 1);
        kompleteKontrolS61Controls.ShowMessage(name, "changing");
    else
        job = {};
        goTo("chosen");
        pushes = pushes % 32 + 1;
        tell("P", pushes);
    end
end

function instruments.turn(count)
    if job ~= nil then
        return;
    elseif instruments.tabs[instruments.open] ~= nil then
        tell("T", count);
    else
        pick = math.max(1, math.min(pick + count, instruments.open == "types" and #types or 2));
    end
end

function instruments.step(note)
    if job ~= nil and job.step == "open" and note == cursorLeftNote then
        job = nil;
        close();
    elseif job ~= nil then
        return;
    elseif instruments.tabs[instruments.open] == nil then
        if note == cursorLeftNote then
            close();
        elseif note ~= cursorRightNote then
            instruments.turn(note == cursorUpNote and -1 or 1);
        end
    elseif note == cursorUpNote or note == cursorDownNote then
        tell("T", note == cursorUpNote and -rowsPerPush or rowsPerPush);
    else
        tell(note == cursorLeftNote and "L" or "R");
    end
end

-- F1-F3 in the list.
function instruments.showTab(number)
    if job == nil and number < (instruments.tabs[instruments.open] or 0) then
        tell("F", number);
    end
end

-- The texts of the list of types, or of the question.
function instruments.update()
    local lines, push, title, stays, goes, first, second = {}, "CLOSE", "", "", "", "", "";
    if instruments.open == "remove" then
        lines = { "Keep it", "Remove " .. name };
        title = "Track " .. index + 1 .. ", " .. name;
        if pick == 2 then
            push, first, second = "REMOVE", "Its notes, clips and sound go with it.", "Undo brings the whole track back.";
        else
            first = "Nothing changes.";
        end
    else
        local old, new = types[from], types[pick];
        for i, entry in ipairs(types) do
            lines[i] = entry.name;
        end
        title = old == new and new.name or old.name .. " to " .. new.name;
        if job ~= nil then
            push, first = "", "Changing...";
        elseif old == new then
            first = "Nothing changes.";
        else
            push = "CHANGE";
            local both, notes = old.sound and new.sound, old.name ~= "Audio" and new.name ~= "Audio";
            stays = (notes and "Notes, name" or "Name") .. (both and ", volume, pan, sends, effects" or ", color, mute");
            goes = old.own;
            if new.name == "Audio" then
                goes = "The notes and " .. string.lower(string.sub(goes, 1, 1)) .. string.sub(goes, 2);
                first, second = "Audio tracks can't hold notes.", "Undo brings everything back.";
            else
                first = "Undo brings everything back.";
            end
            if old.sound and not new.sound then
                goes = goes .. ", volume, pan, sends, effects";
            end
        end
    end
    for i = 1, 12 do
        setText(slots.choice + i - 1, lines[i] or "");
    end
    setText(slots.title, instruments.open == "remove" and "Remove track" or "Track type");
    setText(slots.choiceNow, instruments.open == "types" and from ~= nil and from - 1 or "");
    setText(slots.choicePick, pick - 1);
    setText(slots.popup, title);
    setText(slots.option, stays ~= "" and "STAYS" or "");
    setText(slots.optionValue, stays);
    setText(slots.option + 1, goes ~= "" and "GOES" or "");
    setText(slots.optionValue + 1, goes);
    setText(slots.hint, first);
    setText(slots.hint + 1, second);
    setText(slots.button, push);
end

end)();

----------------------------------------- BUTTONS ---------------------------------------------

-- Ask the MPC for a screen or window. It can refuse without a word: checkAsked tells.
local askedTicks = 10;
local function askFor(mode)
    asked = { mode = mode, popup = effects.mpcPopup(), ticks = askedTicks };
    mpc.engineMode.RequestModeChange(mode);
end

local function checkAsked()
    if asked == nil then
        return;
    end
    local popup = effects.mpcPopup();
    if mpc.engineMode.CurrentMode.value == asked.mode or popup == asked.mode or popup ~= asked.popup then
        asked = nil;                                     -- it is there, or the MPC tells something itself
        return;
    end
    asked.ticks = asked.ticks - 1;
    if asked.ticks <= 0 then
        show(setup.nameOf(asked.mode), "not available");
        modeOpened = nil;
        asked = nil;
    end
end

local function toggleMode(mode)
    local current = mpc.engineMode.CurrentMode.value;
    if current == mode then
        askFor(modeBefore or "Main Mode");
        return;
    end
    -- From one screen of a mode button to another, still go back to the screen before both.
    if current ~= modeOpened then
        modeBefore = current;
    end
    modeOpened = mode;
    askFor(mode);
end

-- Switch Mute or Solo of a track on or off.
local function toggleTrack(track, what, label)
    if track == nil then
        show(label or what, "select a track");
        return;
    elseif what == "Solo" and masterTypes[track.Type.value] then
        show(track.Name.value, "no solo");               -- as on the MPC
        return;
    end
    local on = not track[what].value;
    track[what].value = on;
    show(track.Name.value, (label or what) .. (on and " on" or " off"));
end

-- F1-F8, position 0-7.
local function pressTrack(position)
    if kompleteKontrolS61 == nil then
        return;
    end
    local currentView = buttonView();
    local muteOrSolo = held[muteNote] and "Mute" or held[soloNote] and "Solo" or nil;
    if muteOrSolo ~= nil then
        usedHeld[held[muteNote] and muteNote or soloNote] = true;
    end
    if currentView == "popup" then
        if popupPresses[position + 1] ~= nil then
            popupPresses[position + 1]();
        end
        return;
    elseif currentView == "setup" then
        setup.showTab(position + 1);
        return;
    elseif currentView == "fxlist" then
        effects.showGroup(position);
        return;
    elseif isList[currentView] then
        instruments.showTab(position);
        return;
    elseif currentView == "steps" and muteOrSolo == nil then
        mpc.controlSurface.stepSequencer.Tap(kompleteKontrolS61.GetStepPage() * 8 + position + 1);
        return;
    end

    local track, index, isMaster = kompleteKontrolS61.GetStrip(position);
    if track == nil then
        index = firstTrack() + position;
        if kompleteKontrolS61.MastersShown() then
            show("Mixer", "nothing here");
        elseif addsTrack(position, currentView) then
            addingTrack = true;
            addTrackWait = 6;
        else
            show("Track " .. (index + 1), "no track");
        end
        return;
    end
    if muteOrSolo ~= nil then
        toggleTrack(track, muteOrSolo);
    elseif currentView == "clips" then
        if held[shiftNote] then
            -- The MPC's functions that stop a track do nothing while a clip plays.
            mpc.clipMatrix.TriggerArrangeTrack(index);
        else
            kompleteKontrolS61Controls.clipMatrixAperture.TriggerClip(position, clipRow);
        end
    elseif held[shiftNote] then
        if options.shiftKeys == setup.shiftMonitor then
            setup.stepMonitor(track);
        else
            toggleTrack(track, table.unpack(setup.shiftJobs[options.shiftKeys]));
        end
    else
        kompleteKontrolS61.SelectTrack(index);
        show(isMaster and "Mixer" or "Track " .. (index + 1), track.Name.value);
    end
end

-- Move the outlined clip row. The window moves with it at its edges.
local function stepClipRow(count)
    local aperture = kompleteKontrolS61Controls.clipMatrixAperture;
    local row = math.max(0, math.min(rowsBefore + clipRow + count, aperture.GetGlobalRows() - 1));
    local first = math.max(row - clipRows + 1, math.min(rowsBefore, row));
    if first ~= rowsBefore then
        rowsBefore = first;
        aperture.MoveToRow(first);
    end
    clipRow = row - rowsBefore;
end

-- The Timing Correct window: what the encoder does in each of its fields.
local divisions = { "4/4", "1/4", "1/8", "1/16", "1/32", "1/64" };                          -- the ones scripts can set
local correct = {};
correct.division = function(count)
    local quantiser = mpc.sequencer.quantiser;
    local now, triplet = string.match(quantiser.GetTimeDivision(), "^(%d+/%d+) ?(T?)$");
    local at = now == "1/2" and (count > 0 and 1 or 2) or 1;
    for i, division in ipairs(divisions) do
        at = division == now and i or at;
    end
    at = math.max(1, math.min(at + count, #divisions));
    quantiser.SetTimeDivision(divisions[at] .. (at > 1 and triplet or ""));
    slow.division = quantiser.GetTimeDivision();
end;
correct.triplet = function(count)
    local quantiser = mpc.sequencer.quantiser;
    local now, triplet = string.match(quantiser.GetTimeDivision(), "^(%d+/%d+) ?(T?)$");
    local on = count == nil and triplet == "" or count ~= nil and count > 0;
    if now == "4/4" or now == "1/2" then
        show(now, "no triplets");
    elseif on ~= (triplet == "T") then
        quantiser.SetTimeDivision(now .. (on and "T" or ""));
        slow.division = quantiser.GetTimeDivision();
    end
end;
correct.enabled = function(count)
    local enabled = mpc.sequencer.quantiser.Enabled;
    local on = count == nil and not enabled.value or count ~= nil and count > 0;
    if on ~= enabled.value then
        enabled.value = on;
    end
end;
correct.swing = function(count)                          -- 0 to 1, which the MPC shows as 50 to 75
    local quantiser = mpc.sequencer.quantiser;
    quantiser.SetSwing(math.max(0, math.min(math.floor(quantiser.GetSwing() * 25 + 0.5) + count, 25)) / 25);
    slow.swing = quantiser.GetSwing();
end;
correct.strength = function(count)
    local quantiser = mpc.sequencer.quantiser;
    quantiser.SetStrength(math.max(0, math.min(math.floor(quantiser.GetStrength() + 0.5) + count, 100)));
    slow.strength = quantiser.GetStrength();
end;
local correctFields = { correct.division, correct.triplet, correct.enabled, correct.swing, correct.strength };

local function turnEncoder(count)
    local place = encoder.place();
    if place == "setup" then
        setup.turn(count);
    elseif place == "correct" then
        correctFields[encoder.field(place)](count);
    elseif place ~= nil and place == instruments.open then
        instruments.turn(count);
    elseif place == "fxlist" or place == "effects" and effects.possible() then
        effects.turn(count);
    elseif place == "clips" then
        stepClipRow(count);
    elseif place == "steps" then
        for _ = 1, math.min(math.abs(count), 4) do
            mpc.controlSurface[count > 0 and "fKey6" or "fKey5"].Press();
        end
    elseif place == "track" and encoder.field(place) == 2 then
        instruments.openTypes(count);
    elseif place == "track" and encoder.field(place) == 3 then
        if instruments.possible() == "plugins" and instruments.hasPresets() then
            for _ = 1, math.abs(count) do
                mpc.tracks.currentTrack[count > 0 and "NextPluginPreset" or "PrevPluginPreset"]();
            end
        end
    elseif place == "mixer" or place == "track" then
        encoder.stepTrack(count);
    elseif place == nil then
        mpc.controlSurface.dataDial.Twist(count);
    end
end

local function pushEncoder()
    local place = encoder.place();
    if place == "setup" then
        setup.push();
    elseif place == "correct" then
        local at = encoder.field(place);
        if at == 2 or at == 3 then
            correctFields[at]();
        elseif popupPresses[5] ~= nil then
            popupPresses[5]();                           -- Do It
        end
    elseif place == "track" and encoder.field(place) == 1 then
        instruments.openRemove();
    elseif place == "track" and encoder.field(place) == 3 or place ~= nil and place == instruments.open then
        instruments.push();
    elseif place == "fxlist" or place == "effects" and effects.possible() then
        effects.push();
    elseif place == "clips" then
        kompleteKontrolS61Controls.clipMatrixAperture.TriggerRow(clipRow);
    elseif place == "mixer" then
        kompleteKontrolS61.StepRow(nil);
    elseif place == nil and buttonView() == "clips" then
        -- StopAllClips() starts the third row if it has clips (3.11). An empty row stops every track.
        mpc.clipMatrix.TriggerRow(mpc.clipMatrix.GetRows());
        show("Clips", "all stopped");
    elseif place == nil or place == "steps" then
        pushHeld = true;
        mpc.controlSurface.dataDial.Hold();
    end
end

local function tiltEncoder(note)
    local place, step = encoder.place(), (note == cursorLeftNote or note == cursorUpNote) and -1 or 1;
    local upOrDown = note == cursorUpNote or note == cursorDownNote;
    if place == "setup" then
        setup.step(note);
    elseif place ~= nil and place == instruments.open then
        instruments.step(note);
    elseif place == "correct" then
        if not upOrDown then
            encoder.stepField(place, step);
        end
    elseif place == "fxlist" then
        effects.step(note);
    elseif place == nil or place == "steps" and upOrDown then
        mpc.controlSurface[cursorNotes[note]].Press();
    elseif place == "steps" then
        mpc.controlSurface[step < 0 and "fKey2" or "fKey3"].Press();
    elseif upOrDown then
        if place == "clips" or place == "mixer" then
            kompleteKontrolS61.StepRow(step);
        elseif place == "track" then
            encoder.stepTrack(step, true);
        end
    elseif place == "track" then
        encoder.stepField(place, step);
    elseif place == "mixer" then
        encoder.stepTrack(step, true);
    elseif place == "effects" then
        encoder.stepTrack(step);
    elseif effects.loading then
        return;                                          -- the MPC loads into the current track
    elseif step < 0 then
        mpc.tracks.currentTrack.Previous();
    else
        mpc.tracks.currentTrack.Next();
    end
end

-- The knob touched last, for the touch strip.
local function rememberKnob(knob)
    lastKnob = knob;
    lastTarget = kompleteKontrolS61 ~= nil and kompleteKontrolS61.GetTarget(knob) or nil;
end

-- A finger came to a knob or left it. The screens mark the one touched last.
local function touchKnob(knob, on)
    touched[knob] = on or nil;
    if on then
        focus = knob;
        rememberKnob(knob);
    elseif focus == knob then
        focus = next(touched);
    end
end

local function stepPreset(direction)
    local current = mpc.tracks.currentTrack;
    if current.Type.value ~= "Plugin" then
        show("Preset", "not a plugin track");
        return;
    end
    if held[shiftNote] then
        local now = current.PluginPresetIndex.value;
        local index = math.max(0, now + direction * presetJump);
        -- Scripts cannot ask how many there are, but past the end the MPC gives the last one's name.
        while index > now and current.GetPluginPresetNamePreview(index) == current.GetPluginPresetNamePreview(index - 1) do
            index = index - 1;
        end
        if index ~= now then
            current.PluginPresetIndex.value = index;
        end
    elseif direction > 0 then
        current.NextPluginPreset();
    else
        current.PrevPluginPreset();
    end
    show(current.Name.value, current.PluginPresetName.value);
end

local function setAutomation(automation)
    mpc.project.GlobalAutomationFilterType.value = automation;
    show("Automation", automation);
end

-- Switch Mute or Solo off on all tracks, submixes, returns and outputs.
local function clearAll(what)
    local cleared = 0;
    for _, tracks in ipairs({ mpc.tracks.normalTracks, mpc.tracks.masterTracks }) do
        for index = 0, tracks.Count.value - 1 do
            if tracks[index][what].value then
                tracks[index][what].value = false;
                cleared = cleared + 1;
            end
        end
    end
    show(what, cleared == 0 and "none was on" or cleared .. " switched off");
end

-- What buttons do while Shift is held, where that is not the MPC's own Shift combination.
local shiftPresses = {
    [playNote] = function() withoutShift(mpc.controlSurface.playStart.Press); end,
    [metroNote] = function()
        local on = not mpc.sequencer.GetCountInEnable();
        mpc.sequencer.SetCountInEnable(on);
        show("Count-in", on and "on" or "off");
    end,
    [arpNote] = function()
        if mpc.engineMode.CurrentPopup.value == "Arpeggiator" then
            mpc.ui.popups.CloseCurrentPopup();
        else
            askFor("Arpeggiator");
        end
    end,
    [autoNote] = function() setAutomation("Off"); end,
    [muteNote] = function()
        usedHeld[muteNote] = true;                       -- letting go must not mute the current track
        clearAll("Mute");
    end,
    [soloNote] = function()
        usedHeld[soloNote] = true;
        clearAll("Solo");
    end,
    [keyModeNote] = function()
        if mpc.tracks.normalTracks.Count.value == 0 then
            show("Add Track", "add the first one on the MPC");       -- the screens stand still
        elseif effects.mpcPopup() ~= "No Popup" then
            show("Add Track", "close the MPC's window first");
        else
            addingTrack = not addingTrack;
        end
    end,
};

-- Rec or Overdub: the option says which one is Rec alone.
local function pressRecord()
    if (options.rec == setup.recOverdubs) ~= (held[shiftNote] or false) then
        withoutShift(mpc.controlSurface.overdub.Press);
    elseif held[shiftNote] then
        withoutShift(mpc.controlSurface.record.Press);
    else
        pressing[recordNote] = "record";
        mpc.controlSurface.record.Hold();
    end
end

local function releaseAll()
    if pushHeld then
        pushHeld = false;
        mpc.controlSurface.dataDial.Release();
    end
    for _, button in pairs(pressing) do
        mpc.controlSurface[button].Release();
    end
    pressing = {};
    held = {};
    legendWait = nil;
    if kompleteKontrolS61 ~= nil then
        kompleteKontrolS61.SetFine(false);
    end
end

-- The helper sends turns as 1-63 for that many counts one way and 65-127 for the other way.
local function countsFrom(value)
    return value >= 64 and value - 128 or value;
end

local wakesFirst = { setup = true, fxlist = true, plugins = true, keygroups = true, types = true, remove = true, correct = true,
    track = true, effects = true };
local legendTicks = 10;                                  -- half a second

--------------------- Called from kompleteKontrolS61 -------------------

-- Ask the helper to take over the keyboard's controls, or to give them back.
function kompleteKontrolS61Controls.TakeControls(on)
    kompleteKontrolS61Controls.midiOut.SendMIDISysex(helperId .. (on and "\1" or "\2"), helperPortIndex);
end

--------------------------- REQUIRED FUNCTIONS -------------------------
---------------------------- Called from MPC ---------------------------

function kompleteKontrolS61Controls.HandleMIDINoteOn(channel, note, velocity)
    local place = encoder.place();
    local onlyWakes = idle and wakesFirst[place];        -- the encoder must not change what is not on screen
    display.wake();
    legendWait = note == shiftNote and next(held) == nil and next(touched) == nil and strip == nil and legendTicks or nil;
    if note >= firstTouchNote and note <= lastTouchNote then
        touchKnob(lastTouchNote - note, true);
        return;
    end
    held[note] = true;
    if note == shiftNote and kompleteKontrolS61 ~= nil then
        kompleteKontrolS61.SetFine(true);
    end
    if onlyWakes and (note == pushNote or cursorNotes[note] ~= nil) then
        updateLights();
        return;
    end
    if addingTrack and trackNotes[note] == nil and note ~= shiftNote and note ~= keyModeNote and note ~= encoderTouchNote then
        addingTrack = false;                             -- the encoder and the other buttons close it
        if place == "adding" and (note == pushNote or cursorNotes[note] ~= nil) then
            updateLights();
            return;
        end
    end
    if held[shiftNote] and shiftPresses[note] ~= nil then
        shiftPresses[note]();
    elseif note == undoNote and not held[shiftNote] and instruments.undo() then
        effects.stale = true;
    elseif note == recordNote then
        pressRecord();
    elseif note == pushNote then
        pushEncoder();
    elseif cursorNotes[note] ~= nil then
        tiltEncoder(note);
    elseif note == fullLevelNote then
        -- Not held: that would open the MPC's setting for a level of your own.
        local which = pressing[shiftNote] ~= nil and "half" or "full";
        fullLevel[which] = not fullLevel[which];
        mpc.controlSurface.fullLevel.Press();
    elseif mpcButtons[note] ~= nil then
        effects.stale = effects.stale or note == undoNote;
        setup.open = setup.open and not screenButtons[note];
        asked = not screenButtons[note] and asked or nil;
        if note ~= shiftNote or shiftWait == 0 or not shiftByTimer then
            pressing[note] = mpcButtons[note][1];
            mpc.controlSurface[pressing[note]].Hold();
            if note == shiftNote then
                shiftWait = shiftWaitTicks;
                shiftByTimer = false;
            end
        end                                              -- else the timer presses it soon
    elseif modeButtons[note] ~= nil then
        local screen = setup.screenOf(modeButtons[note], held[shiftNote]);
        local there = mpc.engineMode.CurrentMode.value == screen;
        if there and screen == "Track Mixer" and options.mixerPage == setup.mixerFollows and
            kompleteKontrolS61 ~= nil and knobPages[(kompleteKontrolS61.GetPage())] ~= "mixer" then
            kompleteKontrolS61.ShowMixer(true);          -- a page button had left it
        elseif not setup.open or not there then
            toggleMode(screen);
        end
        setup.open = false;
    elseif note == setup.note then
        setup.pressed();
    elseif trackNotes[note] ~= nil then
        pressTrack(trackNotes[note]);
    elseif presetNotes[note] ~= nil then
        stepPreset(presetNotes[note]);
    elseif pageNotes[note] ~= nil then
        if buttonView() == "setup" then
            setup.showTab(setup.tab + pageNotes[note]);
        elseif kompleteKontrolS61 ~= nil and held[shiftNote] then
            kompleteKontrolS61.StepTrackGroup(pageNotes[note]);
        elseif kompleteKontrolS61 ~= nil then
            kompleteKontrolS61.PageStepped(pageNotes[note]);
        end
    elseif note == muteNote or note == soloNote then
        usedHeld[note] = nil;                            -- see HandleMIDINoteOff
    elseif note == loopNote then
        mpc.sequencer.Loop.value = not mpc.sequencer.Loop.value;
    elseif note == metroNote then
        mpc.sequencer.MetronomeEnabled.value = not mpc.sequencer.MetronomeEnabled.value;
    elseif note == arpNote then
        slow.arp = not touchStrip.arpeggiatorOn();
        touchStrip.setArpeggiatorOn(slow.arp);
    elseif note == autoNote then
        setAutomation(mpc.project.GlobalAutomationFilterType.value == "Read" and "Write" or "Read");
    elseif note == keyModeNote then
        keyLights.toggle();
    end
    updateLights();
end

function kompleteKontrolS61Controls.HandleMIDINoteOff(channel, note, velocity)
    if note >= firstTouchNote and note <= lastTouchNote then
        touchKnob(lastTouchNote - note, false);
        return;
    end
    if note == shiftNote then
        legendWait = nil;
        if kompleteKontrolS61 ~= nil then
            kompleteKontrolS61.SetFine(false);
        end
    end
    if (note == muteNote or note == soloNote) and held[note] and not usedHeld[note] then
        -- M or S alone is for the current track. With F1-F8 it was for another one.
        toggleTrack(kompleteKontrolS61 ~= nil and kompleteKontrolS61.CurrentTrack() or nil, note == muteNote and "Mute" or "Solo");
    end
    if note == pushNote then
        if pushHeld then
            pushHeld = false;
            mpc.controlSurface.dataDial.Release();
        end
    elseif pressing[note] ~= nil then
        mpc.controlSurface[pressing[note]].Release();
        pressing[note] = nil;
    end
    held[note] = nil;
    updateLights();
end

function kompleteKontrolS61Controls.HandleMIDICC(channel, cc, value)
    if cc == keyCC then
        display.wake();
        keyLights.keyPressed(value);
        return;
    elseif cc >= firstOptionCC and cc <= lastOptionCC then
        setup.load(cc - firstOptionCC + 1, value);
        return;
    elseif cc == optionsSentCC then
        setup.allSent(value);
        return;
    elseif cc == effectsCC then
        if value >= firstInstrumentsAnswer then
            instruments.answered(value);
        else
            effects.answered(value);
        end
        return;
    end
    local onlyWakes = idle and wakesFirst[encoder.place()];
    display.wake();
    legendWait = nil;
    if cc == encoderCC and onlyWakes then
        return;
    elseif cc == encoderCC then
        turnEncoder(countsFrom(value));
    elseif kompleteKontrolS61 == nil then
        return;
    elseif cc == takenOverCC then
        kompleteKontrolS61.SetTakenOver(value > 0);
        effects.reset();
        instruments.reset();
        effects.connected = value > 0;
        kompleteKontrolS61.SetSpeed(setup.speed());
        addingTrack = false;
        sentTexts = {};                                  -- a helper that just started has none
        sentLights = {};
        keyLights.sendAgain();
        sentStrip = nil;
        touchStrip.finish();
        lastMode = nil;                                  -- a script that just started has no view
        if value == 0 then
            -- Unplugged: the releases that follow are not taps on M or S.
            usedHeld[muteNote], usedHeld[soloNote] = true, true;
        end
    elseif cc >= firstKnobCC and cc <= lastKnobCC and instruments.open then
        return;                                          -- the screens do not show what it would change
    elseif cc >= firstKnobCC and cc <= lastKnobCC then
        rememberKnob(cc - firstKnobCC);
        kompleteKontrolS61.KnobTurned(lastKnob, countsFrom(value));
    elseif cc == stripCC then
        touchStrip.touched(value);
    end
end

function kompleteKontrolS61Controls.HandleMIDISysex(sysexChars)
end

function kompleteKontrolS61Controls.HandleTimer()
    message.ticks = math.max(0, message.ticks - 1);
    if legendWait ~= nil then
        legendWait = math.max(0, legendWait - 1);
    end
    checkAsked();
    if kompleteKontrolS61 ~= nil and mpc.tracks.normalTracks.Count.value > 0 then
        display.followMode();
        if strip ~= nil then
            touchStrip.move(false);
        end
        display.readSlowValues();
        display.update();
        display.sendTexts(messagesPerTick - (keyLights.update() and 1 or 0) - (touchStrip.updateLights() and 1 or 0));
    else
        setup.open = false;
        addingTrack = false;
    end
    holdShiftAgain();
    effects.tick();
    instruments.tick();
    addTrackWait = math.max(0, addTrackWait - 1);
    readRecording();
    setup.saveAgain();
    updateLights();
end

function kompleteKontrolS61Controls.OnLoad()
    releaseAll();
    usedHeld = {};
    addingTrack = false;
    modeBefore = nil;
    modeOpened = nil;
    sentLights = {};
    texts = {};
    sentTexts = {};
    slow = {};
    barKnobs = {};
    shownQLinks = {};
    presetsFor = nil;
    popupFor = nil;
    lastMode = nil;
    touched = {};
    focus = nil;
    lastKnob = nil;
    message.ticks = 0;
    asked = nil;
    fullLevel = {};
    pulsesPerBeat = pulsesPerQuarter;
    pulsesPerBar = 4 * pulsesPerBeat;
    clipRow = 0;
    rowsBefore = 0;
    keyLights.reset();
    strip = nil;
    sentStrip = nil;
    setup.reset();
    effects.reset();
    instruments.reset();
    display.wake();

    local aperture = kompleteKontrolS61Controls.clipMatrixAperture;
    aperture.SetFollowsTUI(false);
    aperture.SetFollowsTUIActiveMatrix(false);
    aperture.SetColumns(clipColumns);
    aperture.SetRows(clipRows);
    aperture.SetLabel("S61");

    for cc = encoderCC, effectsCC do
        kompleteKontrolS61Controls.mappings.script.AddCCToScript(channel, cc);
    end
    for cc = firstOptionCC, optionsSentCC do
        kompleteKontrolS61Controls.mappings.script.AddCCToScript(channel, cc);
    end
    for note = firstNote, lastNote do
        kompleteKontrolS61Controls.mappings.script.AddNoteToScript(channel, note);
    end

    updateLights();
    kompleteKontrolS61Controls.timer.Start(timerMs);
    show("S61 buttons and encoder connected");

    if kompleteKontrolS61 ~= nil and kompleteKontrolS61.HelperConnected ~= nil then
        kompleteKontrolS61.HelperConnected();
    end
end

function kompleteKontrolS61Controls.OnUnload()
    kompleteKontrolS61Controls.timer.Stop();
    kompleteKontrolS61Controls.clipMatrixAperture.Hide();
    touchStrip.finish();
    releaseAll();
    kompleteKontrolS61Controls.TakeControls(false);      -- also turns the lights off

    for note = firstNote, lastNote do
        kompleteKontrolS61Controls.mappings.script.RemoveNoteToScript(channel, note);
    end
    for cc = encoderCC, effectsCC do
        kompleteKontrolS61Controls.mappings.script.RemoveCCToScript(channel, cc);
    end
    for cc = firstOptionCC, optionsSentCC do
        kompleteKontrolS61Controls.mappings.script.RemoveCCToScript(channel, cc);
    end
end
