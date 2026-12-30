#!/usr/bin/env python3
"""Pack the release zips from the last commit, one for each MPC generation, in Open MPC's format for controller scripts with a helper.

  python tools/make_release.py dist --packager ../mpc-vst-plugins

--packager is a checkout of https://github.com/open-mpc/mpc-vst-plugins. Its tools/release_devices.py adds the installer, checks the
files and writes the zip.
"""
import argparse
import pathlib
import re
import subprocess
import sys
import tempfile

ROOT = pathlib.Path(__file__).resolve().parent.parent
FOLDER = "Komplete-Kontrol-S61-MK2"
FILES = ["kompleteKontrolS61.ini", "kompleteKontrolS61.lua", "kompleteKontrolS61Controls.ini", "kompleteKontrolS61Controls.lua",
         "LICENSE", "helper/fonts/OFL-TitilliumWeb.txt"]
GENERATIONS = [["helper/out/libs61launch.so", "helper/out/s61helper"], ["helper/out/libs61launch64.so", "helper/out/s61helper64"]]


def committed(path):
    return subprocess.run(["git", "show", "HEAD:" + path], check=True, capture_output=True, cwd=ROOT).stdout


ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
ap.add_argument("out", type=pathlib.Path)
ap.add_argument("--packager", required=True, type=pathlib.Path)
args = ap.parse_args()

version = re.search(rb'#define VERSION "([^"]+)"', committed("helper/version.h")).group(1).decode()
for programs in GENERATIONS:
    if f"{version}\0".encode() not in committed(programs[1]):
        sys.exit(f"{programs[1]} is not version {version}: build it again")
    with tempfile.TemporaryDirectory() as tmp:
        folder = pathlib.Path(tmp) / FOLDER
        folder.mkdir()
        for path in FILES + programs:
            (folder / pathlib.Path(path).name).write_bytes(committed(path))
        subprocess.run([
            sys.executable, str(args.packager / "tools" / "release_devices.py"), "--dir", str(folder),
            "--id", "komplete-kontrol-s61-mk2", "--name", "Komplete Kontrol S61 MK2", "--version", version,
            "--repo", "anthonytheinventor/s61-mpc", "--license", "MIT",
            "--about", "Use a Native Instruments Komplete Kontrol S61 MK2 or S49 MK2 as a full controller, with both of its screens.",
            "--requires", "A Native Instruments Komplete Kontrol S61 MK2 or S49 MK2, connected by USB.",
            "-o", str(args.out),
        ], check=True)
