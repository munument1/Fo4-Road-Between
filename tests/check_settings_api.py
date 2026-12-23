"""Compare the checked-in Fusion Settings adapter with a local Framework DLL without loading it."""
import argparse
from pathlib import Path
import re
import struct

import pefile


def check(library):
    adapter = Path(__file__).resolve().parents[1] / "src" / "FusionSettings.cpp"
    source = adapter.read_text(encoding="utf8")
    methods = re.findall(r'bind\((\w+),"([^"]+)"\)', source)
    if len(methods) != 14 or len(dict(methods)) != 14 or len({m[1] for m in methods}) != 14:
        raise ValueError("Review the expected set of Fusion Settings controls")
    with pefile.PE(str(library), fast_load=True) as pe:
        pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_EXPORT"]])
        if pe.FILE_HEADER.Machine != 0x8664:
            raise ValueError("Expected an x64 Framework build")
        exports = {symbol.name: symbol.address for symbol in pe.DIRECTORY_ENTRY_EXPORT.symbols}
        version = pe.get_data(exports[b"F4SEPlugin_Version"], 8)
        header, v = struct.unpack("<II", version)
        if header != 1 or not (0x02020000 <= v < 0x04000000):
            raise ValueError("Unsupported Framework version")
        label = f"{v >> 24}.{(v >> 16) & 255}.{(v >> 4) & 4095}"
        if not exports.get(b"?CurrentHotkey@keys@fusionui@@YA?AU?$pair@HH@std@@PEBD0@Z"):
            raise ValueError("Missing Fusion Map hotkey lookup")
        for func, name in methods:
            if not exports.get(name.encode("ascii")):
                raise ValueError(f"Missing {func} control: {name}")
        needed = set()
        for file in ("TravelPanel.cpp", "MapOverlay.cpp", "Plugin.cpp", "Vehicles.cpp"):
            src = (adapter.parent / file).read_text(encoding="utf8")
            needed.update(re.findall(r'"(\?[A-Za-z_][A-Za-z0-9_?$@]+Z)"', src))
        if len(needed) < 22:
            raise ValueError("Review the draw, input and Framework API export checks")
        missing = sorted(name for name in needed if name.encode("ascii") not in exports)
        if missing:
            raise ValueError(f"Missing exports: {missing}")
    print(f"PASS Fusion Framework {label} x64, {len(methods)} settings and {len(needed)} UI, input and API exports (static only)")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("library", type=Path)
    check(**vars(parser.parse_args()))
