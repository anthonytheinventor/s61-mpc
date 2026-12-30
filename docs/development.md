# How it works, building, and troubleshooting

## How it works

The S61 talks over USB in several ways. Its MIDI port carries the keys, wheels, and pedals. Its HID interface carries the buttons, knobs, encoder, touch strip, and lights, and a bulk interface carries the screens. MPC controller scripts reach only the MIDI port, so a small helper program bridges that gap.

The S49 MK2 works the same way. `kompleteKontrolS61.ini` lists the port names of both keyboards, and the helper tells them apart by their USB product number: `0x1620` for the S61, `0x1610` for the S49. The table `models` in `helper/usb.c` holds the number of keys and the names.

| Part | Role |
| --- | --- |
| `kompleteKontrolS61.ini` / `.lua` | Controller script for the S61's MIDI port. Handles the knob pages and starts the helper on load. |
| `kompleteKontrolS61Controls.ini` / `.lua` | Controller script for the helper's port. Handles the buttons, lights, encoder, touch strip, and options, and tells the helper what the screens show. |
| `helper/s61helper.c` | Reads the S61's HID reports and sends them as MIDI on an ALSA port named **S61 Controls**. Sets the lights from the messages the scripts send back. |
| `helper/usb.c` | Opens the S61 through the USB device files in `/dev/bus/usb`, the same way on every MPC. |
| `helper/screens.c` | Draws the pages. `screens.h` lists every text they use. |
| `helper/display.c` | Sends the pages to the S61's screens, only the parts that changed. |
| `helper/meters.c`, `levels.c` | Read the levels from the meters the MPC draws on its own display. |
| `helper/wave.c` | Reads the waveform of a sample from the MPC's display. |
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

`helper/test.sh` tests the helper on the computer, with a simulated keyboard. It needs `gcc`, `python3`, and the ALSA headers. Run it as root on Linux to include the USB test, which plugs a simulated S61, and then an S49, into a virtual USB port.

`helper/make_fonts.py` writes `font_data.h` from the Titillium Web fonts.

`tools/make_release.py` packs a zip for each MPC generation from the last commit, in [Open MPC's format for controller scripts with a helper](https://github.com/open-mpc/mpc-vst-plugins/blob/main/docs/ADDINS.md). It needs a checkout of that project:

```sh
python tools/make_release.py dist --packager ../mpc-vst-plugins
```

## Troubleshooting

**Script errors.** Watch the MPC's log over SSH while you reload the scripts:

```sh
ssh root@<mpc-address> journalctl -f
```

**Helper problems.** The helper logs to `/tmp/s61helper.log` on the MPC. A healthy log shows the sequencer port opening, the version, the USB device the helper reads, **controls taken over**, and the time the first picture took. After a fault, a second process starts the helper again.

**The version.** `helper/version.h` and `setup.version` in `kompleteKontrolS61Controls.lua` hold the same number. `helper/test.sh` compares them, and the Setup page tells when a running helper has another version than the scripts.

**The scripts stop loading after an MPC crash.** The MPC turns enhancements off when it restarts from a crash. Turn on **Enable Enhancements** and **Unverified Controller Scripts** again.
