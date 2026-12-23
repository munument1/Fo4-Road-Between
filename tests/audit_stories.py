"""Read-only checks against Fallout4.esm. Does not use game or save APIs."""
import argparse
from pathlib import Path
import re
import struct
import audit_encounters as records

ROOT = Path(__file__).resolve().parents[1]
NAMES = ["Caps001", "BobbyPin", "WaterPurified", "Stimpak", "RadAway", "RadX",
         "NukaCola", "Ammo38Caliber", "AmmoFusionCell", "Ammo10mm"]


def check(address=None):
    source = (ROOT / "src/StoryRuntime.cpp").read_text(encoding="utf8")
    allow = re.findall(r"\{(0x[A-F0-9]+),k(MISC|AMMO|ALCH)\}", source)
    records.require(len(allow) == len(NAMES), "Unexpected supply count")
    expected = {int(form, 16): (kind, name) for (form, kind), name in zip(allow, NAMES)}
    expected[0x068043] = ("FACT", "MinutemenFaction")
    expected[0x0B9B82] = ("GLOB", "PlayerMinutemen_JoinedFaction")
    expected[0x39] = ("GLOB", "GameDaysPassed")
    original = records.TAGS
    records.TAGS = {kind.encode() for kind, _ in expected.values()}
    found = {}
    try:
        with records.MASTER.open("rb") as f, records.mmap.mmap(f.fileno(), 0, access=records.mmap.ACCESS_READ) as db:
            for key, tag, data in records.records(db):
                if key not in expected:
                    continue
                fields = dict(records.fields(data))
                found[key] = tag.decode(), fields[b"EDID"].rstrip(b"\0").decode()
    finally:
        records.TAGS = original
    records.require(found == expected, f"Story forms differ {expected.items() ^ found.items()}")
    print("PASS Fallout4.esm 10 stackable supplies, game clock and 2 Minutemen records")
    if address:
        ids = (ROOT / "vendor/commonlibf4/include/RE/IDs.h").read_text(encoding="utf8")
        method = re.search(r"GetInventoryObjectCount\{\s*(\d+),\s*(\d+)", ids)
        records.require(method is not None, "Inventory binding has changed")
        data = address.read_bytes()
        records.require(len(data) == 8 + struct.unpack_from("<Q", data)[0] * 16, "Expected FO4 address table")
        index = {"version-1-10-163-0.bin": 1, "version-1-11-240-0.bin": 2}.get(address.name.lower())
        records.require(index is not None, "Unsupported Address Library file name")
        expected_id = int(method[index])
        records.require(any(key == expected_id and offset for key, offset in struct.iter_unpack("<QQ", data[8:])),
                        "Inventory count missing from installed Address Library")
        print("PASS", address.name, "inventory count binding", expected_id, "(static comparison)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--address", type=Path, help="version-1-10-163-0.bin or version-1-11-240-0.bin")
    check(**vars(parser.parse_args()))
