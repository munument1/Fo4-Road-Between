"""Test the bridge on the released framework DLL and the plugin's loader checks. No game needed.

Usage: run.py <RoadsBetweenFramework.dll> <folder with the example packs>
"""
import ctypes as c, sys, tempfile
from pathlib import Path

BUILD = Path(__file__).resolve().parents[1] / "build/windows/x64/releasedbg"

class Interface(c.Structure):
    _fields_ = [("loader", c.c_uint32), ("game", c.c_uint32), ("editorVersion", c.c_uint32),
                ("editor", c.c_uint32), ("api", c.c_void_p * 4)]
class Info(c.Structure):
    _fields_ = [("size", c.c_uint32), ("name", c.c_char_p), ("version", c.c_uint32)]

lib = c.WinDLL(str(BUILD / "RoadsBetweenFrameworkCompanion.dll"))
query, load = lib.F4SEPlugin_Query, lib.F4SEPlugin_Load
query.argtypes, load.argtypes = [c.POINTER(Interface), c.POINTER(Info)], [c.POINTER(Interface)]
query.restype = load.restype = c.c_bool
OG, AE, OLD, NEW = 0x010A0A30, 0x010B0F00, 0x60170, 0x70090
for loader, game, expected in [(OLD, OG, 1), (NEW, AE, 1), (OLD - 16, OG, 0), (NEW - 16, AE, 0), (OLD, AE, 0),
                               (NEW, OG, 0), (NEW, 0x010A3D80, 0), (NEW, 0x010B0DD0, 0), (0, 0, 0)]:
    for editor in (0, 1):
        api, info = Interface(loader, game, 0, editor), Info()
        ok = query(c.byref(api), c.byref(info))
        assert ok == bool(expected and not editor), (hex(loader), hex(game), editor)
        assert (info.size, info.name, info.version) == (1, b"RoadsBetweenFrameworkCompanion", 0x00060020)
        assert ok or not load(c.byref(api))
print("PASS loader checks for OG 1.10.163 and AE 1.11.240", flush=True)
bridge = c.CDLL(str(BUILD / "bridgetest.dll"))
bridge.test.argtypes = [c.c_wchar_p] * 3
with tempfile.TemporaryDirectory() as temp:
    raise SystemExit(bridge.test(str(Path(sys.argv[1]).resolve()), str(Path(sys.argv[2]).resolve()), temp))
