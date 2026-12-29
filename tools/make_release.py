#!/usr/bin/env python3
"""Pack the release zip from the last commit: python tools/make_release.py FOLDER"""
import pathlib
import re
import subprocess
import sys
import zipfile

FOLDER = "Komplete Kontrol S61 MK2/"
FILES = {
    **{FOLDER + name: name for name in ("kompleteKontrolS61.ini", "kompleteKontrolS61.lua", "kompleteKontrolS61Controls.ini", "kompleteKontrolS61Controls.lua")},
    **{FOLDER + name: "helper/out/" + name for name in ("s61helper", "s61helper64", "libs61launch.so", "libs61launch64.so")},
    "S61-MK2-for-MPC-Manual.pdf": "manual/S61-MK2-for-MPC-Manual.pdf",
    "Licenses/LICENSE.txt": "LICENSE",
    "Licenses/OFL-TitilliumWeb.txt": "helper/fonts/OFL-TitilliumWeb.txt",
}


def committed(path):
    return subprocess.run(["git", "show", "HEAD:" + path], check=True, capture_output=True, cwd=pathlib.Path(__file__).parent.parent).stdout


version = re.search(rb'#define VERSION "([^"]+)"', committed("helper/version.h")).group(1).decode()
for path in ("helper/out/s61helper", "helper/out/s61helper64"):
    if f"{version}\0".encode() not in committed(path):
        sys.exit(f"{path} is not version {version}: build it again")
out = pathlib.Path(sys.argv[1]) / f"S61-MK2-for-MPC-{version}.zip"
with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
    for name, path in FILES.items():
        info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
        info.create_system, info.external_attr = 3, (0o100755 if "helper/out/" in path else 0o100644) << 16
        info.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(info, committed(path))
print(out)
