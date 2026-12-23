"""Validate regional load-order-independent IDs against local masters, without starting Fallout."""
import mmap
import re
from pathlib import Path
from audit_encounters import ROOT, MASTER, TAGS, records, fields, u32, require

TAGS.add(b"WRLD")
INFO = {
    "Fallout4.esm": {
        0x3C: "Commonwealth", 0x05E558: "InstituteFaction", 0x083B31: "SynthFaction",
        0x0C9B0D: "PlayerInstitute_KickedOut", 0x0E37CC: "PlayerInstitute_Destroyed", 0x1E2F27: "PlayerInstitute_Joined"},
    "DLCCoast.esm": {0xB0F: "DLC03FarHarbor", 0x2DB4: "DLC03TrapperFaction"},
    "DLCNukaWorld.esm": {
        0x290F: "NukaWorld", 0xF438: "DLC04GangDisciplesFaction", 0xF439: "DLC04GangOperatorsFaction",
        0xF43A: "DLC04GangPackFaction", 0xCCC1: "DLC04PlayerKickedOut", 0xD370: "DLC04EnemyGang"},
    "DLCRobot.esm": {
        0x4385: "DLC01RaiderFaction", 0x10004: "DLC01MechBotFaction", 0x87B: "DLC01RobotAttacksActive",
        0x4F14: "DLC01MechanistFate", 0x4462: "DLC01MQComplete", 0x3EEC: "DLC01MQPostQuestRadiantsEnabledMechanist",
        0x3EEB: "DLC01MQPostQuestRadiantsEnabledAda", 0x5050: "DLC01LvlBotRaider"},
}
RANKS = {
    "synth": ("Fallout4.esm", "LCharSynth", 0x5E558),
    "trapper": ("DLCCoast.esm", "DLC03_LCharTrapper", 0x2DB4),
    "disciples": ("DLCNukaWorld.esm", "DLC04_LCharRaiderDisciple", 0xF438),
    "operators": ("DLCNukaWorld.esm", "DLC04_LCharRaiderOperator", 0xF439),
    "pack": ("DLCNukaWorld.esm", "DLC04_LCharRaiderPack", 0xF43A),
    "protectron": ("DLCRobot.esm", "DLC01LCharMechProtectron", 0x10004),
    "handy": ("DLCRobot.esm", "DLC01LCharMechMrHandy", 0x10004),
    "raiderBot": ("DLCRobot.esm", "DLC01LCharBotRaiderProtectron", 0x4385),
}


def read(file):
    data = {}
    with file.open("rb") as stream, mmap.mmap(stream.fileno(), 0, access=mmap.ACCESS_READ) as mapped:
        require(mapped[:4] == b"TES4", file.name)
        masters = [v.rstrip(b"\0").decode() for k, v in fields(mapped[24:24 + u32(mapped, 4)]) if k == b"MAST"]
        require(masters == ([] if file.name == "Fallout4.esm" else ["Fallout4.esm"]), masters)
        prefix = len(masters) << 24
        for form, tag, body in records(mapped):
            if form >> 24 != len(masters):
                continue
            parts = list(fields(body))
            label = dict(parts).get(b"EDID", b"").rstrip(b"\0").decode("ascii", "replace")
            data[form & 0xFFFFFF] = label, tag, parts
    return prefix, data


def verify(data, prefix, actor, faction):
    label, tag, fields_list = data[actor]
    sub = dict(fields_list)
    require(tag == b"NPC_" and b"VMAD" not in sub, label)
    flags = u32(sub[b"ACBS"])
    require(not flags & 0xA0004826, (label, "unsafe base"))
    require(any(t == b"SNAM" and z[4] < 128 and u32(z) == prefix | faction for t, z in fields_list),
            (label, "unexpected faction"))
    off = 8 if flags & 0x80 else 6
    return int.from_bytes(sub[b"ACBS"][off:off + 2], "little")


def main():
    source = (ROOT / "src/Regions.cpp").read_text(encoding="utf8")
    tables = dict(re.findall(r"constexpr Rank (\w+)\[\]=\{([^;]+)\};", source))
    require(tables.keys() == RANKS.keys(), "unverified rank table")
    all_code = source + (ROOT / "src/TripDriver.cpp").read_text(encoding="utf8") + (ROOT / "src/Nav.h").read_text()
    ids = {int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", all_code)}
    total = 0
    for master, expected in INFO.items():
        path = MASTER.with_name(master)
        prefix, data = read(path)
        for key, name in expected.items():
            require(key in ids and data[key][0].lower() == name.lower(), (master, hex(key), name, data[key][0]))
        if master == "DLCRobot.esm":
            verify(data, prefix, 0x5050, 0x4385)
            total += 1
        for group, (owner, edid, faction) in RANKS.items():
            if master != owner:
                continue
            _, tag, elements = next(x for x in data.values() if x[0] == edid)
            require(tag == b"LVLN" and data[faction][1] == b"FACT", group)
            levels = {u32(z, 4): int.from_bytes(z[:2], "little") for t, z in elements if t == b"LVLO"}
            last = 0
            for minimum, value in re.findall(r"\{(\d+),(0x[0-9A-F]+)\}", tables[group]):
                actor = int(value, 16)
                gate = int(minimum)
                level = verify(data, prefix, actor, faction)
                require(gate > last and gate == max(levels[prefix | actor], level), (group, value, level, gate))
                last = gate
                total += 1
            require(last > 0, group)
    require(total == 51, total)
    print(f"PASS {total} regional NPC_ forms, {len(RANKS)} lists, {len(INFO)} masters and quest gates")


if __name__ == "__main__":
    main()
