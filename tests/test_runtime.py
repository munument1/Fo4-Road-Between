"""Verify the just-built plugin's legacy Query ABI without starting Fallout 4.

Pass only rejection cases to Load. Normal loading needs the actual game and F4SE.
"""
import ctypes as c
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
PRODUCT = ROOT / "build/windows/x64/releasedbg/RoadsBetweenFO4.dll"


class Interface(c.Structure):
    # F4SE 0.6.23 has exactly four function slots after these fields.
    _fields_ = [("loader", c.c_uint32), ("game", c.c_uint32),
                ("editorVersion", c.c_uint32), ("editor", c.c_uint32),
                ("api", c.c_void_p * 4)]


class Info(c.Structure):
    _fields_ = [("size", c.c_uint32), ("name", c.c_char_p), ("version", c.c_uint32)]


def run():
    if not __debug__:
        raise RuntimeError("Run without -O")
    major, minor, patch = map(int, re.search(r'^set_version\("([0-9.]+)"\)',
        (ROOT / "xmake.lua").read_text(encoding="utf8"), re.M)[1].split("."))
    lib = c.WinDLL(str(PRODUCT))
    query, load = lib.F4SEPlugin_Query, lib.F4SEPlugin_Load
    query.argtypes = [c.POINTER(Interface), c.POINTER(Info)]
    load.argtypes = [c.POINTER(Interface)]
    query.restype = load.restype = c.c_bool
    og, ae = 0x010A0A30, 0x010B0F00
    old, new = 0x60170, 0x70090
    version = major << 24 | minor << 16 | patch << 4
    cases = [(old, og, True), (new, ae, True), (old - 16, og, False),
             (new - 16, ae, False), (old, ae, False), (new, og, False),
             (new, 0x010A3D80, False), (new, 0x010B0DD0, False),
             (old, 0x01020480, False), (0, 0, False)]
    for loader, game, expected in cases:
        for editor in (0, 1):
            api, info = Interface(loader, game, 0, editor), Info()
            accepted = query(c.byref(api), c.byref(info))
            assert accepted == (expected and not editor), (hex(loader), hex(game), editor)
            assert (info.size, info.name, info.version) == (1, b"RoadsBetweenFO4", version)
            if not accepted:
                assert not load(c.byref(api))
    assert not load(None) and not query(None, None) and not query(c.byref(api), None)
    assert not query(None, c.byref(info))
    print("PASS legacy Query and Load rejection guards, OG 1.10.163 / AE 1.11.240 metadata, 20 pairs + nulls")


if __name__ == "__main__":
    run()
