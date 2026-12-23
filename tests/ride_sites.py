"""Read-only AE call-site verification and OG binding checks. Never launches the game."""
import argparse
from pathlib import Path
import re
import struct

import pefile


def require(value, text):
    if not value:
        raise RuntimeError(text)


def check(game, library, vehicles):
    raw = library.read_bytes()
    count, = struct.unpack_from("<Q", raw)
    require(len(raw) == 8 + count * 16, "Expected a Fallout 4 Address Library")
    database = dict(struct.iter_unpack("<QQ", memoryview(raw)[8:]))
    image = pefile.PE(str(game), fast_load=True)
    require(image.FILE_HEADER.Machine == 0x8664, "Not an AMD64 game")
    exe = image.get_memory_mapped_image()
    src = (Path(__file__).resolve().parents[1] / "src/RideControl.cpp").read_text(encoding="utf-8")
    fv = pefile.PE(str(vehicles))
    export = next(x for x in fv.DIRECTORY_ENTRY_EXPORT.symbols if x.name == b"F4SEPlugin_Version")
    header, encoded = struct.unpack("<II", fv.get_data(export.address, 8))
    require(header == 1 and 0x02020000 <= encoded < 0x04000000, "vehicle build")
    print(f"Fusion Vehicles {encoded >> 24}.{(encoded >> 16) & 255}.{(encoded >> 4) & 4095}")
    if library.name == "version-1-10-163-0.bin":
        og = src.split("bool ogCalls() {")[1].split("bool aeCalls() {")[0]
        ids = {k: int(v) for k, v in re.findall(r"(\w+)=REL::ID\{(\d+)\}\.address\(\)", og)}
        v = {k: database[key] for k, key in ids.items()}
        require(v["positionEnd"] - v["position"] == 0x1172 and v["fastEnd"] - v["fast"] == 0x846 and
                v["resist"] - v["before"] == 0x26 and v["after"] - v["resist"] == 0xb4, "OG boundaries")
        pdata = image.OPTIONAL_HEADER.DATA_DIRECTORY[3]
        starts = {a for a, b, _ in struct.iter_unpack("<III", image.get_data(pdata.VirtualAddress, pdata.Size))}
        require(all(v[n] in starts for n in ("position", "fast", "speed", "resist", "damage", "reference", "adjust")), "OG entries")
        print("PASS OG 1.10.163 Address Library entries, unwind boundaries and vehicle declaration")
        print("OG call sites are checked in the game by the plugin. This check does not guarantee installation.")
        return
    require(library.name == "version-1-11-240-0.bin", "Unsupported runtime")
    src = src.split("bool aeCalls() {")[1]
    ids = {k: int(v) for k, v in re.findall(r"(\w+)=REL::ID\{(\d+)\}\.address\(\)", src)}
    require(set(ids) == {"position", "fast", "speed", "resistance", "damage"}, "unexpected REL IDs")
    base = {k: database[v] for k, v in ids.items()}

    def addr(expr):
        name, *terms = re.findall(r"[a-z]+|[+-](?:0x[0-9a-f]+|[0-9]+)", expr.replace(" ", ""))
        return base[name] + sum(int(x, 0) for x in terms)

    def rel32(ip):
        return ip + 4 + struct.unpack_from("<i", exe, ip)[0]

    guards = re.findall(r'!signature\(([^,]+),"((?:\\x[0-9a-f]{2})+)"\)', src)
    require(len(guards) >= 6, "signature inventory")
    for expression, mask in guards:
        expected = bytes.fromhex(mask.replace("\\x", ""))
        require(exe[addr(expression):].startswith(expected), "different build at " + expression)
    calls = re.findall(r"Call\{([^,]+),(\w+),std::bit_cast<std::uintptr_t>\(&(\w+)\)(,true)?\}", src)
    require(len(calls) == 4, "expected two clock calls and two resistance paths")
    for expression, target, callback, tail in calls:
        site = addr(expression)
        require(exe[site] == (0xe9 if tail else 0xe8) and rel32(site + 1) == base[target], callback)
        print(f"PASS {callback} {expression} -> {ids[target]} ({'tail' if tail else 'call'})")
    # Confirm the walk fallback, the scalar divide and that the calendar reads TimeScale.
    fast = base["fast"]
    require(struct.unpack_from("<f", exe, rel32(fast + 0x20e))[0] == 1, "walk fallback")
    require(rel32(fast + 0x27c) == database[2228558], "calendar call")
    calendar = database[2228558]
    require(exe[calendar + 9:calendar + 13] == bytes.fromhex("48 8b 41 30"), "time scale global")
    require(exe[calendar + 0x27:calendar + 0x2c] == bytes.fromhex("f3 0f 59 70 30"), "time scale multiplier")
    require(abs(struct.unpack_from("<f", exe, rel32(calendar + 0x34))[0] - 1 / 3600) < 1e-10,
            "calendar hours conversion")
    require(rel32(database[2200752] + 0x61) == base["resistance"], "reference damage to resistance")
    print(f"PASS {len(guards)} instruction guards, clock constants, vehicle damage route and vehicle declaration")
    print("Static file checks only. No process, injection, game load or live physics.")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("game", "library", "vehicles"):
        parser.add_argument(name, type=Path)
    check(**vars(parser.parse_args()))
