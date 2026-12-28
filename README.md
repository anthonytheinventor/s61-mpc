# S61 MK2 for MPC

Use a Native Instruments Komplete Kontrol S61 MK2 as a full controller for a standalone Akai MPC, with both of its color screens.

![The S61's two screens on the clip page, on the Mixer, Track, and Effects pages, in the lists of effects, instruments, and keygroups, on the Perform page, and with the Shift legend](docs/s61-screens.png)

## What it does

The S61's keys, wheels, and pedals already play MPC tracks over USB. This project adds everything else:

- **The two screens** show your tracks, clips, steps, mixer, and knobs, and say what the MPC is doing.
- **Knobs** drive all 16 Q-Links, an eight-track mixer, a page with every mixer setting of the current track, a page for its four effects, and a page of track and sequencer controls. They turn endlessly.
- **Plugins, effects, drum pads, and keygroups** open on the S61 with their settings on the knobs, including envelopes, filters, LFOs, and the mod matrix. A second press of **Plug-in** copies a plugin's own screen.
- **Clips and the arrangement** each have a page. You launch, record, name, and place clips, and set the loop, punch points, and song length.
- **Sequences and the song** each have a page. You record new parts, queue the next sequence, and put sequences together into a song.
- **Notes and automation** open as a piano roll that you edit with the encoder and knobs.
- **F1–F8** select, arm, mute, and solo tracks, launch clips, and switch steps.
- **The 4-D encoder** picks tracks, clips, instruments, effects, and options on the S61, and works as the MPC's data wheel and cursor keys. A white frame on the screens and the lights around the encoder show which of the two it does.
- **The touch strip** rolls drums, acts as a fader, and moves through the sequence.
- **The key lights** show the scale and the notes that sound on the current track.
- **The button lights** follow the MPC.
- **Setup** opens a page of options on the S61.

## What you need

- An Akai MPC running MPC OS 3.11 or later in standalone mode.
- A Komplete Kontrol S61 MK2, connected to the MPC by USB.
- A USB drive, an SD card, or a computer on the same network, to copy a folder onto the MPC.

## Install

1. Create a folder named **Komplete Kontrol S61 MK2** and put these files in it, side by side:
   - `kompleteKontrolS61.ini` and `kompleteKontrolS61.lua`
   - `kompleteKontrolS61Controls.ini` and `kompleteKontrolS61Controls.lua`
   - the four files in `helper/out`
2. Copy the folder to `MPC Documents/Devices` on the MPC's internal storage. If `Devices` doesn't exist yet, create it.
3. On the MPC, open **Preferences > Enhancements**. Turn on **Enable Enhancements**, then **Unverified Controller Scripts**.
4. Connect the S61 by USB.

To update, replace the files, save your project, and restart the MPC app. Keep `options.txt`, which holds your Setup options.

To uninstall, delete the folder and restart the MPC app.

## Controls

### Knobs

Switch pages with the **Page** buttons.

| Page | Job | Knobs 1–4 | Knobs 5–8 |
| --- | --- | --- | --- |
| 1 | Q-Links | Bank 1, top to bottom | Bank 2, top to bottom |
| 2 | Q-Links | Bank 3, top to bottom | Bank 4, top to bottom |
| 3 | Track | Preset, Volume, Pan, Monitor | Send 1–4 |
| 4 | Effects | Effects 1 and 2: preset, on or off | Effects 3 and 4: preset, on or off |
| 5 | Perform | Track, Preset, Volume, Pan | Send 1, Send 2, Swing, Bar |

The Track page shows the current track, with a live meter while the MPC shows its Main page or its Track Mixer. The encoder changes its track, type, and sound: see [Track page](#track-page).

On an audio track, knob 1 of the Track page picks the input. While the MPC shows another screen, the S61 opens Main for the input and Monitor.

On the clip page the knobs work as on the Mixer page. In the Step Sequencer they set the velocities of eight steps. Hold **Shift** to move a value in small steps. While automation is on Write and the MPC plays, the knobs of the Track and Mixer pages write automation.

### Track page

Tilt the encoder left or right to move the white frame between the fields at the top:

| Field | Turn | Push |
| --- | --- | --- |
| Track | Select a track | Open the list of tracks |
| Type | Open the list of types and pick one | Open the list of types |
| Preset (plugin track) | Pick a preset of your own VST instrument | Open the list of instruments |
| Keygroup (keygroup track) | | Open the list of keygroups |
| Kit (drum track) | | Open the list of kits |

Tilt up or down to show the 8 tracks before or after.

#### Change the type

In the list of types, the right screen shows what stays and what goes. Push to change the track, or tilt left to cancel. Your notes and the track's name, color, mute, and solo stay. Volume, pan, sends, and effects stay between drum, keygroup, plugin, and audio tracks. An audio track can't hold notes, so changing to Audio removes them.

A track that becomes a plugin or keygroup track starts empty, and the frame moves on to the field where you pick its sound. Press **Undo** right after the change to bring everything back. If the track has clips, save your project before the change: the MPC can crash on that Undo, so the S61 warns you and waits for a second press.

#### Select, name, or remove a track

The list of tracks shows the type of each track, whether it is muted, soloed, or armed, and **CLIP** if it left the arrangement. The right screen tells more about the framed one: its sound, volume, pan, and what it plays. Push to select it.

**Name** opens a page of letters: turn to a letter and push to add it. Tilt left to delete one, right for a space, and up or down for capitals, small letters, and numbers. F8 is **DONE**. You name clips, sequences, and songs the same way.

**Remove** is the last line. It asks first and starts on **Keep it**: turn to **Remove** and push. **Undo** brings the track back. The last track stays, and so does a track with clips. Remove that one on the MPC.

### Instruments, keygroups, and kits

Press **Browser** on any page to open the list for the current track. On the Track page you can also move the frame to **Preset**, **Keygroup**, or **Kit** and push the encoder. Press **Browser** again for the MPC's own Browser.

| Control | Plugin track | Keygroup or drum track |
| --- | --- | --- |
| F1 | The MPC's synths | Expansions |
| F2 | DrumSynths | The files in `MPC Documents` |
| F3 | Your own VST instruments | All drives, folder by folder |
| Turn | Move through the list | Move through the list |
| Tilt up or down | Move faster | Move faster |
| Push | Load the marked instrument | Open the folder, or load the keygroup or kit |
| Tilt right | Pick a preset before you load | Open the folder |
| Tilt left | Go back, or close the list | Go back, or close the list |

Your notes, volume, pan, sends, and effects stay. A keygroup or kit gives the track its name, and a keygroup brings its own effects to a track that has none. Press **Undo** right after you load to bring the old sound back. If the track has clips, save your project first: the MPC can crash on that Undo, so the S61 warns you and waits for a second press.

One of your own VST instruments starts with its first preset, and knob 1 picks another. For the MPC's own synths, pick the preset from the list.

### Plugin and sound settings

![The S61's pages for a plugin, a pad's envelope, the mod matrix, the arrangement, notes, and clip tools](docs/s61-editing.png)

Press **Plug-in** to open the settings of the current track's instrument:

| Press | Plugin track | Drum or keygroup track |
| --- | --- | --- |
| 1 | The plugin's pages, with their settings on the knobs | The sound's pages, with their settings on the knobs |
| 2 | A copy of the plugin's own screen | Close |
| 3 | Close | |

F1–F8 pick a page, and **Page** goes to the next one. Turn the encoder to frame a setting. If it has words for values, such as a filter type, push for the next one.

**The copy** shows the whole plugin screen on the left and the control you work on enlarged on the right. The encoder is the MPC's here: tilt to a control, turn to change it, and push for its switch or list. F1–F6 open the plugin's tabs, F7 closes the copy, and F8 turns knobs 1 and 2 into a finger that reaches every control.

**Drum tracks** have pages for samples, envelopes, velocity, sends, Drum FX, LFOs, utilities, and the mod matrix, one set for each pad. On the Drum FX page, push on one of the eight effects to pick another from a list. Play a pad or tilt up or down to pick it. The title shows the pad, what it plays, and which of its eight layers are used.

**SAMPLES** shows the waveform of a layer above the knobs for its start, end, loop, and zoom. Knob 5 picks the layer, and **Page** brings the knob that scrolls. **ENVELOPES** shows the curve above the knobs that shape it. The boxes on the right are for the encoder: tilt to one, turn to change it, and push for its list or next value.

- **Pick a sample:** push on **SAMPLE**, or turn knob 6. Each turn puts another sample of the project on the pad. Push to keep it, or tilt left to get the old one back with its start, end, and loop. **Undo** right after does the same. If a loop could not come back exactly, the list shows names only, and the push puts the sample on the pad.
- **Take a sample off the pad:** use the last line of that list. It asks first.
- **Play an oscillator:** set **SOUND** to Oscillator, then pick its type from the list.
- **Loop a sample:** set **PAD LOOP**. It needs Slice on Pad and Sample Play on Note On, and the page tells you what is missing.

**Keygroup tracks** have pages of the same kinds, and tilt up or down picks the keygroup.

**The mod matrix** lists its points on the left. Turn to a point, or to **+ Add a point**, and push. Then tilt left or right through its fields, and push to open a list of sources, targets, or shapers. **Clear** empties the point. It is made of several steps for the MPC, so **Undo** takes one press for each field.

**Effects:** on the Effects page, frame a slot and press **Plug-in**. Tilt left goes back, and tilt right goes to the next effect.

### Effects

Page 4 shows the four effects of the current track. That can be a return, a submix, or an output, too. The first knob of each pair picks a preset, which loads when you stop turning. The second knob switches the effect on or off.

Turn the encoder to pick a slot, and push it to open the list of effects. Press **Plug-in** for the settings of the effect in the slot. In the list:

| Control | Action |
| --- | --- |
| F1–F6 | The MPC's types of effects, with the ones you added later |
| F7 | Your own VST effects, and MPC effects that fit no type |
| F8 | Racks: ready-made sets of four effects |
| Turn | Move through the list. Tilt up or down to move faster |
| Push | Load the marked effect or rack, or open a folder of racks |
| Tilt right | Pick a preset before you load the effect |
| Tilt left | Go back, or close the list |

**None**, at the top of each type, empties the slot. A rack replaces all four effects. Press **Undo** to bring the old ones back. If slot 1 was empty, the MPC's Undo loses or moves the others, so load them again from the list.

The MPC loads all four effects of the track again for each change, so make big changes while the track is quiet. It shows a Progress window for a moment when the page reads or loads effects.

### Mixer

Press **Mixer** to open the MPC's Track Mixer and the Mixer page together. Press it again to go back. A **Page** button leaves the Mixer page while the Track Mixer stays open.

The Mixer page shows the group of eight tracks that holds the current track. Tilt the encoder up or down to choose what the knobs move: Volume, Pan, Monitor, or Send 1–4. The Send rows show all four sends of each track. Monitor goes through Off, In, Auto, and Merge. For audio tracks, set it on the Track page.

After the last tracks come two more groups: Returns 1–4 with the first four outputs, and the submixes. **Shift** + **Mixer** jumps to Out 1/2, the main output, and back to your track. You can also go there with the encoder, or with **Shift** + **Page**. F1–F8 select them, and mute and record arm work as on tracks.

**Plug-in** opens the four effects of the selected track, return, submix, or output.

Tracks have live meters while the MPC shows the Volume tab of its Track Mixer.

### Clips

**Shift** + **Scene** opens the clip page. The MPC shows its Track Mixer meanwhile, which gives the page live meters. To see Clip Launch on the MPC instead, change **Screens > The MPC, for clips** in Setup.

F1–F8 launch the clips of the outlined row. Turn the encoder to pick a row, and push to launch all of it.

**Record a clip.** With the MPC's Clip Workflow on, a **+** marks the empty slots of the row. Press F1–F8 on one, then **Rec** and **Play**. If you press **Rec** first, the take starts at once. The line under the clips tells where Rec records, and so does a press of **Rec** on any page.

**Clip or arrangement.** Press F1–F8 in the **ARR** row to record that track into the arrangement again. For the current track you can also choose in Setup: **Track > Record to**. **Clip** takes the outlined row, or the first empty one.

**Clip tools.** Press **Shift** + **Clear** for the clip in the outlined row:

| Line | Action |
| --- | --- |
| Duplicate clip | Copy it to the next empty slot of the track |
| Name, Length of the loop, Clip settings | Change the clip |
| Delete clip, Delete row | Ask first, and start on **Keep it** |
| Duplicate row | Copy all clips of the row to the next empty row |
| New row from what plays | Put the clips that play into a new row. The line shows while the MPC plays |
| Row into the arrangement, Color of the row | Work on the whole row |

**Undo** takes back a copy, a new row, a delete, or a name.

### Arrange

**Scene** opens the arrangement with its loop, punch points, and playhead. In Setup you can swap Scene and Shift + Scene.

| Knob | Setting | Knob | Setting |
| --- | --- | --- | --- |
| 1 | Position | 5 | Punch in |
| 2 | Loop start | 6 | Punch out |
| 3 | Loop end | 7 | Song length |
| 4 | Move the loop | 8 | Tempo |

Turn the encoder or knob 1 to move the playhead through the song, and tilt up or down for steps of 1 beat, 1 bar, 4 bars, or 8 bars. Tilt left or right to jump to the ends of the song, the loop, and the punch points. Push where the loop starts, and push again where it ends. **Shift** + **Loop** does the same.

A track that still plays a clip says so under its name. Push the encoder to bring all tracks back to the arrangement, or press **Shift** + F1–F8 for one of them.

With **Loop** on, recording stays in the loop. With Loop off, the song grows as you record.

**Arrange tools.** Press **Shift** + **Clear** to insert or delete bars, double or halve the length, copy the arrangement to a new sequence, or clear it. The MPC shows its Next Sequence screen meanwhile and comes back at the end.

The knobs for the loop and the song length need the Q-Links in **Screen** or **Project** mode.

### Sequences

**Instance** opens your sequences together with the MPC's Next Sequence screen. Press it again to go back. Each card shows the number, name, bars, and tempo of a sequence, and **+** marks an empty one.

| Control | While the MPC is stopped | While it plays |
| --- | --- | --- |
| F1–F8 | Go to the sequence | Play it next. Press again to take it back |
| Turn | Go to the sequence before or after | Move the frame |
| Push | Open the tools of the sequence | Play the framed sequence next, or take it back |
| Tilt up or down, **Shift** + **Page** | The 8 sequences before or after | The same |
| Tilt right | Open the song | |

**Record a new part.** Press F1–F8 on a **+**, then **Rec** and **Play**. The new sequence takes the bars and tempo of the last one, and the take goes into its arrangement. While you record, F1–F8 go on in another sequence.

**Clips belong to all sequences.** If a clip is selected on the MPC, Rec records into that clip, and the line under the cards says so.

The knobs work on the current sequence:

| Knob | Setting | Knob | Setting |
| --- | --- | --- | --- |
| 1 | Bars | 5 | When the next one starts |
| 2 | Loop start | 6 | Metronome |
| 3 | Loop end | 7 | Timing Correct |
| 4 | Tempo | 8 | Swing |

Knob 5 picks **At the end** of the sequence, **Next bar**, or **Sudden**. Knobs 1–3 and 6 need the Q-Links in **Screen** mode.

**Sequence tools.** Push the encoder on the current sequence, or press **Shift** + **Clear**:

| Line | Action |
| --- | --- |
| Name | Pick a name from the list, or spell your own. A name that is taken gets a number |
| Copy to a new sequence | Copy it to the first empty one and go there |
| Add to the song | Put it at the end of the song |
| Double the length, Half the length | Play the notes twice, or drop the second half |
| Insert or delete bars | Insert empty bars before the playhead, or delete the bars of the loop. Delete asks first |
| Clear | Clear the notes, or everything. It asks first, and starts on **Keep it** |

**Undo** takes back each of them.

### Song

**Shift** + **Instance** opens the song together with the MPC's Song screen. Each step plays a sequence as often as its number says.

| Control | Action |
| --- | --- |
| F1–F8 | Add the sequence after the framed step |
| Turn, knob 1 | Go from step to step |
| Push, **Shift** + **Clear** | Open the tools of the step |
| Knob 2 | Pick another sequence for the step |
| Knob 3 | How often the step plays. **Hold**, below 1, repeats it until you go on |
| Knob 4 | Move the step |
| Knob 7, knob 8 | Tempo, and which of the 32 songs |
| Tilt up or down | 8 steps before or after |
| Tilt left | Back to the sequences |

**Play** starts at the framed step. **Rec** records into the arrangement of each sequence while it plays.

**Song tools** play from the step, copy it, or remove it. They also name, export, or clear the song, and turn it into one long sequence.

Another screen of the MPC would end the song. So while a song plays, a button that opens one asks first and starts on **Let the song play**. The Mixer page opens without a question.

If you open the song while a sequence plays, F1–F8 already add to its end. Push the encoder to stop and see the steps.

### Notes and automation

**Pattern** opens the notes of the selected clip, or of the arrangement, together with the MPC's Grid View. Press it again to close both.

| Control | Action |
| --- | --- |
| Turn | Go from note to note |
| Push, or F1–F4 | Pick what you change: a note, a chord, the bars shown, or all |
| Tilt left or right | Show the bars before or after |
| Tilt up or down | Change the step |
| Knobs 1–4 | Pitch, place, length, and velocity |
| Knob 5, knob 8 | Step, and how many bars the page shows |
| Knob 6 | Playhead of the arrangement, beat by beat. With **Shift**, step by step |
| F5 ADD | Put a note at the marked place when you play a key |
| F6 DELETE | Delete the note or chord. For bars or all, it asks first |
| F7 COPY BARS | Repeat the bars shown |
| F8 AUTOMATION | Show the points of one parameter. Knob 1 picks the parameter, and knob 4 sets the value |

**Undo** takes back a whole change. Notes keep their modifiers and ratchets when you move, change, or copy them. Edit muted notes and notes with a Sample Slice modifier on the MPC. The page changes nothing while you record.

### Projects

Press **Shift** + **Clear** outside the clip, arrange, sequence, and song pages, or pick **Project** in the clip or arrange tools:

- **Save new version** saves a copy with the next number and never replaces a file.
- **Open a project** lists the newest projects on all drives. The MPC asks first if your work isn't saved.
- **Export mix** opens the MPC's export window.
- **Notes and automation** opens the notes.

### Windows on the MPC

When the MPC opens a window, the S61 shows a copy of it under the window's buttons on F1–F8. The encoder works it as on the MPC. If a window is wide, the right screen shows the field with the cursor enlarged.

### Quantize window

Press **Quantize** to open the MPC's Timing Correct window. The encoder works it from the S61. Tilt left or right to move the frame:

| Field | Turn | Push |
| --- | --- | --- |
| Division | 4/4 to 1/64 | Do It |
| Triplet | On or off | On or off |
| On or off | Timing Correct on or off | Timing Correct on or off |
| Swing | 50 to 75% | Do It |
| Strength | 0 to 100 | Do It |

**Do It** quantizes the notes. **Undo** takes it back.

### F1–F8

| Where | F1–F8 | With Shift |
| --- | --- | --- |
| Most pages | Select a track. The white button after the last track adds one. After 8, 16, or 24 tracks, use **Shift** + **Key Mode** | Record arm |
| Clips | Launch the track's clip in the outlined row, or pick an empty slot to record into | End the clip and play the track's arrangement |
| Sequences | Go to a sequence, or play it next | Record arm |
| Song | Add a sequence | Record arm |
| Arrange | Select a track | Bring a track that plays a clip back to the arrangement. For the others, record arm |
| Step Sequencer | Switch steps 1–8 or 9–16 on and off | The same |
| A window on the MPC | Press the window's buttons | The same |

Hold **M** or **S** and press F1–F8 to mute or solo that track. In the Step Sequencer, the **Page** buttons show steps 1–8 or 9–16.

### Buttons

Hold only **Shift** for half a second, and the screens list what each button does with Shift.

| S61 button | MPC function | With Shift |
| --- | --- | --- |
| Scale | Pad Perform | Grid View |
| Arp | Arpeggiator on and off | Arpeggiator window |
| Undo | Undo. Hold it and turn the encoder to go back and forth in the Undo History | Redo |
| Quantize | Timing Correct window | Timing Correct on and off |
| Auto | Automation Read or Write | Automation off |
| Loop | Loop on and off | On the Arrange page: start or end the loop |
| Metro | Metronome on and off | Count-in on and off |
| Tempo | Tap tempo. Hold it and turn the encoder to set the tempo by 1, and push for steps of 0.1 | |
| Play | Play | Play from the start |
| Rec | Record | Overdub |
| Stop | Stop | Go to the start |
| M, S | Mute or solo the current track | Unmute or unsolo all tracks |
| Preset up / down | Next or previous plugin preset | Steps of 10 |
| Page left / right | Knob page | The 8 tracks before or after. On the Sequences and Song pages: 8 sequences |
| Scene | Arrange | Clips |
| Pattern | Notes, with Grid View | Step Sequencer |
| Track | Main. Hold it for the MPC's list of tracks, submixes, returns, and outputs | Track View |
| Key Mode | Key lights on and off | Add a track |
| Clear | Erase. While the MPC plays, hold it and hold pads or keys to erase their notes | Clip, arrange, sequence, or song tools, or project |
| Browser | The list for the current track. Press it again for the MPC's Browser | Save the project |
| Plug-in | See [Plugin and sound settings](#plugin-and-sound-settings) | Q-Links window |
| Mixer | Track Mixer | On the Mixer page: Out 1/2 and back. On others: Pad Mixer |
| Instance | Sequences | Song |
| MIDI | MIDI Learn | List Edit |
| Setup | Options on the S61 | MPC Menu |
| Fixed Vel | Full Level, and all keys play at 127 | Half Level, and all keys play at 64 |

Press Scene, Pattern, Mixer, Instance, or MIDI again to return to the previous screen. Setup has more screens for these buttons, such as Sounds and the Sampler for Instance.

### 4-D encoder

The encoder works either the S61's screens or the MPC:

- **White frame, white lights:** it moves the frame. A bright light marks a direction you can tilt, and a dim one does nothing.
- **No frame, red lights:** it is the MPC's data wheel, and a tilt moves the cursor.

Rest a finger on the encoder, and the right screen tells what turn, push, and tilt do. Hold **Shift** to work the MPC from any page.

| Where | Turn | Push | Tilt up / down | Tilt left / right |
| --- | --- | --- | --- | --- |
| Track page | Change the framed field | See [Track page](#track-page) | The 8 tracks before or after | Move between the fields |
| Effects page | Pick a slot | Open the list of effects | | Select a track |
| Mixer page | Select a track | Knobs back to Volume | Pick what the knobs move | The 8 tracks before or after |
| Clips | Pick a row | Launch the row | Pick what the knobs move | Select a track |
| Arrange | Move through the song | Start or end the loop, or bring all tracks back | Size of the steps | Next loop, punch, or song end |
| Sequences | Go to a sequence, or frame the next one | Tools, or play the framed one next | 8 sequences before or after | Song |
| Song | Go from step to step | Tools of the step | 8 steps before or after | Sequences |
| Notes | Go from note to note | Note, chord, bars, or all | Change the step | The bars before or after |
| Plugin and sound settings | Frame a setting | Next value | Pad or keygroup | Back, or the next effect |
| Samples and envelopes of a drum pad | Change the framed box | Its list or next value | Pad | Move between the boxes |
| Step Sequencer | Pick a pad | Data wheel push | Cursor keys | Pick the bar |
| Setup | Pick an option | Change it | Pick an option | Switch tabs |
| Quantize window | Change the framed field | See [Quantize window](#quantize-window) | | Move between the fields |
| Everywhere else | Data wheel | Data wheel push | Cursor keys | Cursor keys |

A page with a white frame keeps the encoder whatever the MPC shows. On the MPC's Browser and Sounds screens, and in a window or the copy of a plugin's screen, the encoder is the MPC's. On the clip page, **Shift** and a push stop all clips.

### Touch strip

- **On a drum track** it repeats the pads you hold, from 1/8 on the left to 1/64 on the right.
- **On other tracks** it is a fader for the knob you touched last. It starts from the knob's value, so nothing jumps. After you change the track or the page, touch a knob again.
- **With Shift** it moves the playhead through the sequence, or through the loop while Loop is on.

### Key lights

The keys show the scale from Pad Perform with its root in red, and the notes that sound in green. Set Pad Perform to the **Chromatic** layout. On a drum track they show the colors of the pads.

For a calmer look, press **Setup** and set **Lights > Keys show** to **Blue**: all keys are blue, and a key turns violet while you hold it. This works on every track and in every Pad Perform layout.

### Status line

Each page tells what your last button did for two seconds. It also shows the MPC's screen when that isn't Main, REC or OVERDUB, WRITE while you write automation, and TC OFF while Timing Correct is off.

Bars and beats follow the time signature while the Q-Links are in **Project** mode. In the other modes the last time signature stays, starting from 4/4.

## Options

Press **Setup**. F1–F7 pick a tab, and the encoder picks and changes an option.

| Tab | Options |
| --- | --- |
| Track | Monitor, Record arm, Automation, and Record to for the current track |
| Buttons | What Rec, Scene, Pattern, Instance, and MIDI do |
| Shift | What F1–F8, Scene, Pattern, Instance, and MIDI do with Shift |
| Knobs | Speed, and the page that comes up first |
| Strip | Roll, Fader, or Off, for drum tracks and for other tracks |
| Lights | What the keys show, and how bright the keys and buttons are |
| Screens | When the idle screen comes up, whether the Mixer page opens with the Track Mixer, and what the MPC shows during clips |

## How it works

The S61 talks over USB in several ways. Its MIDI port carries the keys, wheels, and pedals. Its HID interface carries the buttons, knobs, encoder, touch strip, and lights, and a bulk interface carries the screens. MPC controller scripts can reach only the MIDI port, so a small helper program bridges that gap.

| Part | Role |
| --- | --- |
| `kompleteKontrolS61.ini` / `.lua` | Controller script for the S61's MIDI port. Handles the knob pages and starts the helper on load. |
| `kompleteKontrolS61Controls.ini` / `.lua` | Controller script for the helper's port. Handles the buttons, lights, encoder, touch strip, and options, and tells the helper what the screens show. |
| `helper/s61helper.c` | Reads the S61's HID reports and sends them as MIDI on an ALSA port named **S61 Controls**. Sets the lights from the messages the scripts send back. |
| `helper/screens.c` | Draws the pages. `screens.h` lists every text they use. |
| `helper/display.c` | Sends the pages to the S61's screens, only the parts that changed. |
| `helper/meters.c`, `levels.c` | Read the levels from the meters the MPC draws on its own display. |
| `helper/sequences.c` | Reads the names, bars, and steps on the MPC's Next Sequence and Song screens. |
| `helper/notes.c` | Reads the notes and automation of a clip or the arrangement. |
| `helper/window.c` | Copies the MPC's windows and plugin screens to the S61. |
| `helper/effects.c` | Reads and changes the files that the MPC saves a track's effects to, and lists effects, presets, and racks. |
| `helper/instruments.c` | Lists instruments, their presets, and keygroups. |
| `helper/library.c` | Finds plugins and their presets on the MPC's drives. The two lists share it. |
| `helper/s61launch.c` | A tiny shared library that starts the helper as a separate process. |

The helper comes in two builds: `libs61launch.so` and `s61helper` for 32-bit MPCs, and `libs61launch64.so` and `s61helper64` for 64-bit MPCs. The MPC loads whichever matches it.

The helper takes over the controls in the keyboard's memory only, and gives them back when it stops. It never writes the keyboard's settings or firmware.

## Building the helper

Use Ubuntu or WSL with both ARM cross compilers and the ALSA headers:

```sh
sudo apt install gcc-arm-linux-gnueabihf gcc-aarch64-linux-gnu libasound2-dev file
```

Each build links against the MPC's own ALSA library. Copy it from a 32-bit MPC, a 64-bit MPC, or both, then pass the folders to the build script, 32-bit first. A `-` skips one:

```sh
mkdir ../gen1-lib
scp root@<mpc-address>:/usr/lib/libasound.so.2 ../gen1-lib/
helper/build.sh ../gen1-lib -
```

The script writes the files to `helper/out`.

`helper/test.sh` tests the helper on the computer, with a simulated keyboard. It needs `gcc` and the ALSA headers.

`helper/make_fonts.py` writes `font_data.h` from the Titillium Web fonts.

## Troubleshooting

**Script errors.** Watch the MPC's log over SSH while you reload the scripts:

```sh
ssh root@<mpc-address> journalctl -f
```

**Helper problems.** The helper logs to `/tmp/s61helper.log` on the MPC. A healthy log shows the sequencer port opening, the `hidraw` device the helper reads, **controls taken over**, and the time the first picture took.

**The scripts stop loading after an MPC crash.** MPC turns enhancements off when it restarts from a crash. Turn on **Enable Enhancements** and **Unverified Controller Scripts** again.

## License

MIT. See [LICENSE](LICENSE). The screens use Titillium Web under the [SIL Open Font License](helper/fonts/OFL-TitilliumWeb.txt).
