"""Validate the exact versioned installable package, not the outer Actions ZIP."""
import configparser
import json
import pathlib
import re
import struct
import zipfile

ROOT = pathlib.Path(__file__).resolve().parent.parent

def require(condition, message):
    if not condition:
        raise SystemExit(message)

def main():
    source = (ROOT / "src/main.cpp").read_text(encoding="utf-8")
    match = re.search(r'kVersionName = "([^"]+)"', source)
    require(match is not None, "Missing plugin version")
    version = match.group(1)
    archive = ROOT / "dist" / f"NVReactiveRagdoll-{version}.zip"
    files = {
        "Config/NVReactiveRagdoll.ini": ROOT / "data/NVReactiveRagdoll.ini",
        "MCM/NVReactiveRagdoll.json": ROOT / "data/MCM/NVReactiveRagdoll.json",
        "NVSE/Plugins/NVReactiveRagdoll-LICENSE.txt": ROOT / "LICENSE",
    }
    dll_path = "NVSE/Plugins/NVReactiveRagdoll.dll"
    with zipfile.ZipFile(archive) as z:
        names = z.namelist()
        require(len(names) == len(files) + 1 and set(names) == set(files) | {dll_path},
                "Unexpected, missing or duplicate install paths")
        require(z.testzip() is None, "Corrupt ZIP entry")
        for entry, original in files.items():
            require(z.read(entry) == original.read_bytes(), f"Stale packaged file: {entry}")
        dll = z.read(dll_path)
        require(len(dll) >= 64 and dll[:2] == b"MZ", "Missing DOS header")
        pe = struct.unpack_from("<I", dll, 60)[0]
        require(pe + 26 <= len(dll) and dll[pe:pe+4] == b"PE\0\0", "Missing PE header")
        require(struct.unpack_from("<H", dll, pe + 4)[0] == 0x14C, "DLL is not x86")
        require(struct.unpack_from("<H", dll, pe + 24)[0] == 0x10B, "DLL is not PE32")
        require(struct.unpack_from("<H", dll, pe + 22)[0] & 0x2000, "PE is not a DLL")
        ini = configparser.ConfigParser(interpolation=None)
        ini.read_string(z.read("Config/NVReactiveRagdoll.ini").decode("utf-8-sig"))
        enabled = {
            "General": ("bEnabled", "bElements"),
            "Death": ("bAdaptiveDeaths", "bDeferFatalPush", "bWrithe"),
            "Balance": ("bEnabled", "bJointMuscles"),
            "Muscles": ("bEnabled", "bOnDeath"),
            "Creatures": ("bEnabled", "bMuscles"),
        }
        disabled = {
            "General": ("bLivingReactions", "bLivingBalance", "bNativeFeedback", "bRecoveryAssist", "bReactPlayer"),
            "Stand": ("bTerrainAware", "bBraceEnvironment", "bGripEnvironment", "bHavokClock"),
            "Creatures": ("bContactSupport",),
            "Death": ("bHeadshotLimp",),
        }
        for group, expected in ((enabled, True), (disabled, False)):
            for section, keys in group.items():
                for key in keys:
                    require(ini.getboolean(section, key) == expected, f"Unexpected default {section}.{key}")
        require(1 <= ini.getint("General", "iMaxActiveRagdolls") <= 24, "Invalid actor budget")
        json.loads(z.read("MCM/NVReactiveRagdoll.json").decode("utf-8-sig"))
    print(f"Validated {archive.name}: PE32 x86, paths, CRC, MCM, defaults and license")

if __name__ == "__main__":
    main()
