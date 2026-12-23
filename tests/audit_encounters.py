"""Read-only validation of the group allow-list against a locally installed Fallout4.esm."""
from pathlib import Path
import mmap
import os
import re
import struct
import zlib

ROOT = Path(__file__).resolve().parents[1]
GAME = Path(os.environ.get("RB_GAME", r"C:\Games\Steam\steamapps\common\Fallout 4"))
MASTER = Path(os.environ.get("FO4_ESM", GAME / "Data/Fallout4.esm"))
TAGS = {b"NPC_", b"LVLN", b"FACT", b"QUST", b"GLOB"}


def require(ok, detail):
    if not ok:
        raise ValueError(detail)


def u32(b, offset=0):
    return struct.unpack_from("<I", b, offset)[0]


def fields(data):
    p = 0
    while p < len(data):
        tag, n = struct.unpack_from("<4sH", data, p)
        p += 6
        if tag == b"XXXX":
            require(n == 4, "Bad XXXX size")
            n = u32(data, p)
            tag = data[p + 4:p + 8]
            p += 10
        require(p + n <= len(data), "Truncated subrecord")
        yield tag, data[p:p + n]
        p += n


def records(data, start=0, end=None):
    end = len(data) if end is None else end
    while start < end:
        kind, count, flags, key = struct.unpack_from("<4sIII", data, start)
        after = start + count + (0 if kind == b"GRUP" else 24)
        require(start + 24 <= after <= end, f"Invalid record offset {start}")
        if kind == b"GRUP":
            if key != 0 or data[start + 8:start + 12] in TAGS:
                yield from records(data, start + 24, after)
        elif kind in TAGS and not flags & 32:
            payload = data[start + 24:after]
            if flags & 0x40000:
                size = u32(payload)
                payload = zlib.decompress(payload[4:])
                require(len(payload) == size, f"Compressed size mismatch at {key:06X}")
            yield key, kind, payload
        start = after


def main():
    source = (ROOT / "src/Encounters.cpp").read_text(encoding="utf8")
    tiers = dict(re.findall(r"constexpr Tier (\w+)\[\]=\{([^;]+)\};", source))
    affiliation = {k: int(value, 16) for k, value in re.findall(r"case Scene::(\w+): return (0x[0-9A-F]+);", source)}
    lists = dict(raider=("LCharRaider", "LCharRaiderMelee"), feral=("LCharFeralGhoul",),
                 dog=("LCharViciousDog",), mutant=("LCharSuperMutantRifle", "LCharSuperMutantMelee"),
                 gunner=("LCharGunner",), yaoGuai=("LCharYaoGuai",), brotherhood=("LCharBoSSoldier",),
                 railroad=("LCharRRAgent",))
    require(set(lists) == set(tiers) and len(affiliation) == 10, "Unverified group table")
    selected = {int(x, 16) for x in re.findall("0x([0-9A-F]{6})", source)}
    data = {}
    bands = {}
    triggers = {0x01C21C: "PlayerFaction", 0x0C87F1: "BoSPrydwenArrived", 0x0C9B0C: "PlayerBoS_KickedOut",
                0x0E37CB: "PlayerBOS_Destroyed", 0x223339: "PlayerBOS_DestroyedFaction",
                0x0B42DC: "PlayerRailroad_KickedOut", 0x0B42DB: "PlayerRailroad_Destroyed",
                0x098134: "PlayerRailroad_IsInFaction", 0x098135: "PlayerRailroad_JoinedFaction",
                0x0459D2: "RR101", 0x06FA37: "RR102"}
    with MASTER.open("rb") as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as master:
        require(master[:4] == b"TES4", "Invalid master")
        for key, kind, payload in records(master):
            if kind == b"LVLN":
                values = list(fields(payload))
                label = dict(values).get(b"EDID", b"").rstrip(b"\0").decode("ascii", "replace")
                if label in {title for group in lists.values() for title in group}:
                    bands[label] = {u32(z, 4): int.from_bytes(z[:2], "little") for f, z in values if f == b"LVLO"}
            elif key in selected or key in triggers or key == 0x02F5FD:  # REMerchantFaction on the guard
                data[key] = (kind, list(fields(payload)))

    def edid(form):
        return dict(data[form][1])[b"EDID"].rstrip(b"\0").decode()

    driver = (ROOT / "src/TripDriver.cpp").read_text(encoding="utf8")
    for key, label in triggers.items():
        require(edid(key) == label and f"0x{key:06X}" in driver, (hex(key), label))
    require(len(bands) == 10, "Missing a vanilla list")
    checked = set()

    def verify(form, faction):
        kind, parts = data[form]
        sub = dict(parts)
        require(kind == b"NPC_" and b"VMAD" not in sub, edid(form))
        acbs = sub[b"ACBS"]
        # Reject essential, unique, protected, ghost and invulnerable templates.
        require(not u32(acbs) & 0xA0000822, ("unsafe actor", edid(form)))
        factions = {u32(z) for f, z in parts if f == b"SNAM" and z[4] < 128}
        require(faction in factions and data[faction][0] == b"FACT", ("affiliation", edid(form)))
        checked.add(form)
        return int.from_bytes(acbs[6:8], "little")

    for group, ranks in tiers.items():
        last = 0
        for row in re.findall(r"\{([^{}]+)\}", ranks):
            rank, *forms = (int(item.strip(), 0) for item in row.split(","))
            require(rank > last and len(forms) == len(lists[group]), (group, rank))
            last = rank
            for i, form in enumerate(forms):
                minimum = bands[lists[group][i]][form]
                npc_level = verify(form, affiliation[group])
                if minimum == 1 and group in {"mutant", "gunner", "yaoGuai"}:
                    minimum = int.from_bytes(dict(data[forms[0]][1])[b"ACBS"][6:8], "little")
                require(minimum == rank and npc_level > 0, (group, rank, form))

    for form, label, faction in ((0x1C4033, "LvlMerchant", affiliation["merchants"]),
                                 (0x02F5FC, "REMerchantGuard", 0x02F5FD),
                                 (0x05DB93, "REFarmerNoScript", affiliation["settlers"])):
        require(edid(form) == label and f"0x{form:06X}" in source, label)
        verify(form, faction)
        parts = dict(data[form][1])
        require(not int.from_bytes(parts[b"ACBS"][14:16], "little") & 0x200, "Inherits a script")
    require(len(checked) == 80 and checked == selected - set(affiliation.values()), "Unexpected template")
    print(f"PASS {len(checked)} NPC_ forms, {len(bands)} leveled lists, {len(affiliation)} groups, {len(triggers)} story and player records")


if __name__ == "__main__":
    main()
