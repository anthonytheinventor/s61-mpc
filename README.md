# S61 MK2 for MPC

Use a Native Instruments Komplete Kontrol S61 MK2 as a full controller for a standalone Akai MPC, with both of its color screens.

![The S61's two screens in Clip Launch, on the Mixer, Track, and Effects pages, in the lists of effects, instruments, and keygroups, on the Perform page, and with the Shift legend](docs/s61-screens.png)

## What it does

The S61's keys, wheels, and pedals already play MPC tracks over USB. This project adds everything else:

- **The two screens** show your tracks, clips, steps, mixer, and knobs, and say what the MPC is doing.
- **Knobs** drive all 16 Q-Links, an eight-track mixer, a page with every mixer setting of the current track, a page for its four effects, and a page of track and sequencer controls. They turn endlessly.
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

In Clip Launch the knobs work as on the Mixer page. In the Step Sequencer they set the velocities of eight steps. Hold **Shift** to move a value in small steps.

### Track page

Tilt the encoder left or right to move the white frame between the fields at the top:

| Field | Turn | Push |
| --- | --- | --- |
| Track | Select a track | Remove the track. The S61 asks first |
| Type | Open the list of types and pick one | |
| Preset (plugin track) | Pick a preset of your own VST instrument | Open the list of instruments |
| Keygroup (keygroup track) | | Open the list of keygroups |

Tilt up or down to show the 8 tracks before or after.

#### Change the type

In the list of types, the right screen shows what stays and what goes. Push to change the track, or tilt left to cancel. Your notes and the track's name, color, mute, and solo stay. Volume, pan, sends, and effects stay between drum, keygroup, plugin, and audio tracks. An audio track can't hold notes, so changing to Audio removes them.

A track that becomes a plugin or keygroup track starts empty, and the frame moves on to the field where you pick its sound. Press **Undo** right after the change to bring everything back.

#### Remove a track

The question starts on **Keep it**. Turn to **Remove** and push. **Undo** brings the whole track back. The last track stays.

### Instruments and keygroups

On the Track page, move the frame to **Preset** or **Keygroup** and push the encoder to open the list:

| Control | Plugin track | Keygroup track |
| --- | --- | --- |
| F1 | The MPC's synths | Expansions |
| F2 | DrumSynths | The files in `MPC Documents` |
| F3 | Your own VST instruments | All drives, folder by folder |
| Turn | Move through the list | Move through the list |
| Tilt up or down | Move faster | Move faster |
| Push | Load the marked instrument | Open the folder, or load the keygroup |
| Tilt right | Pick a preset before you load | Open the folder |
| Tilt left | Go back, or close the list | Go back, or close the list |

Your notes, volume, pan, sends, and effects stay. A keygroup gives the track its name, and it brings its own effects to a track that has none. Press **Undo** right after you load to bring the old sound back.

One of your own VST instruments starts with its first preset, and knob 1 picks another. For the MPC's own synths, pick the preset from the list.

### Effects

Page 4 shows the four effects of the current track. That can be a return, a submix, or an output, too. The first knob of each pair picks a preset, which loads when you stop turning. The second knob switches the effect on or off.

While the MPC shows its Main page or its Track Mixer, turn the encoder to pick a slot, and push it to open the list of effects:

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

The Mixer page shows the group of eight tracks that holds the current track. Tilt the encoder up or down to choose what the knobs move: Volume, Pan, Monitor, or Send 1–4. The Send rows show all four sends of each track. Monitor goes through Off, In, Auto, and Merge. Set it on the MPC for audio tracks, where scripts have no access to it.

After the last tracks come two more groups: Returns 1–4 with the first four outputs, and the submixes. Go there with the encoder, or with **Shift** + **Page**. F1–F8 select them, and mute and record arm work as on tracks.

Tracks have live meters while the MPC shows the Volume tab of its Track Mixer.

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
| Clip Launch | Launch the track's clip in the outlined row | End the clip and play the track's arrangement |
| Step Sequencer | Switch steps 1–8 or 9–16 on and off | The same |
| A window on the MPC | Press the window's buttons | The same |

Hold **M** or **S** and press F1–F8 to mute or solo that track. The **Page** buttons show the 8 tracks before or after in Clip Launch, and steps 1–8 or 9–16 in the Step Sequencer.

### Buttons

Hold only **Shift** for half a second, and the screens list what each button does with Shift.

| S61 button | MPC function | With Shift |
| --- | --- | --- |
| Scale | Pad Perform | Grid View |
| Arp | Arpeggiator on and off | Arpeggiator window |
| Undo | Undo | Redo |
| Quantize | Timing Correct window | Timing Correct on and off |
| Auto | Automation Read or Write | Automation off |
| Loop | Loop on and off | |
| Metro | Metronome on and off | Count-in on and off |
| Tempo | Tap tempo | |
| Play | Play | Play from the start |
| Rec | Record | Overdub |
| Stop | Stop | Go to the start |
| M, S | Mute or solo the current track | Unmute or unsolo all tracks |
| Preset up / down | Next or previous plugin preset | Steps of 10 |
| Page left / right | Knob page | The 8 tracks before or after |
| Scene | Clip Launch | Arrange |
| Pattern | Step Sequencer | Grid View |
| Track | Main | Track View |
| Key Mode | Key lights on and off | Add a track |
| Clear | Erase | |
| Browser | Browser | Save the project |
| Plug-in | Track Edit | Q-Links window |
| Mixer | Track Mixer | Pad Mixer |
| Instance | Sounds | Sampler |
| MIDI | MIDI Learn | List Edit |
| Setup | Options on the S61 | MPC Menu |
| Fixed Vel | Full Level | Half Level |

Press Scene, Pattern, Mixer, Instance, or MIDI again to return to the previous screen.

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
| Clip Launch | Pick a row | Launch the row | Pick what the knobs move | Select a track |
| Step Sequencer | Pick a pad | Data wheel push | Cursor keys | Pick the bar |
| Setup | Pick an option | Change it | Pick an option | Switch tabs |
| Quantize window | Change the framed field | See [Quantize window](#quantize-window) | | Move between the fields |
| Everywhere else | Data wheel | Data wheel push | Cursor keys | Cursor keys |

On the Track and Effects pages the encoder works the S61 while the MPC shows its Main page or its Track Mixer. When you open another screen there, such as the Browser, the encoder goes to the MPC. In Clip Launch, **Shift** and a push stop all clips.

### Touch strip

- **On a drum track** it repeats the pads you hold, from 1/8 on the left to 1/64 on the right.
- **On other tracks** it is a fader for the knob you touched last. It starts from the knob's value, so nothing jumps. After you change the track or the page, touch a knob again.
- **With Shift** it moves the playhead through the sequence, or through the loop while Loop is on.

### Key lights

The keys show the scale from Pad Perform with its root in red, and the notes that sound in green. Set Pad Perform to the **Chromatic** layout. On a drum track they show the colors of the pads.

### Status line

Each page tells what your last button did for two seconds. It also shows the MPC's screen when that isn't Main, REC or OVERDUB, WRITE while you write automation, and TC OFF while Timing Correct is off.

Bars and beats follow the time signature while the Q-Links are in **Project** mode. In the other modes the last time signature stays, starting from 4/4.

## Options

Press **Setup**. F1–F7 pick a tab, and the encoder picks and changes an option.

| Tab | Options |
| --- | --- |
| Track | Monitor, Record arm, and Automation of the current track |
| Buttons | What Rec, Scene, Pattern, Instance, and MIDI do |
| Shift | What F1–F8, Scene, Pattern, Instance, and MIDI do with Shift |
| Knobs | Speed, and the page that comes up first |
| Strip | Roll, Fader, or Off, for drum tracks and for other tracks |
| Lights | What the keys show, and how bright the keys and buttons are |
| Screens | When the idle screen comes up, and whether the Mixer page opens with the Track Mixer |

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
