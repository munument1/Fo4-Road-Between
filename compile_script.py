"""Build the original journey bridge using only a local Fallout 4 Creation Kit."""
import os
import subprocess
import struct
from pathlib import Path
from zipfile import ZipFile
from hashlib import sha256

root = Path(__file__).resolve().parent
game = Path(os.getenv("RB_GAME", r"C:\Games\Steam\steamapps\common\Fallout 4"))
compiler = Path(os.getenv("RB_PAPYRUS", game / "Papyrus Compiler/PapyrusCompiler.exe"))
archive = Path(os.getenv("RB_BASE_ZIP", game / "Data/Scripts/Source/Base/Base.zip"))
src = root / "scripts"
cache = root / "build/papyrus"
out = cache / "out"
out.mkdir(parents=True, exist_ok=True)
if not archive.is_file() or not compiler.is_file():
    raise RuntimeError("Point RB_GAME at Fallout 4 with Creation Kit, or set RB_BASE_ZIP and RB_PAPYRUS.")
# Only root-level types are needed by a standalone script. Never deploy these declarations.
base = cache / ("base-" + sha256(archive.read_bytes()).hexdigest()[:12])
base.mkdir(exist_ok=True)
with ZipFile(archive) as z:
    for item in z.namelist():
        if Path(item).name != item or not item.lower().endswith((".psc", ".flg")):
            continue
        data = z.read(item)
        if not (base / item).exists() or (base / item).read_bytes() != data:
            (base / item).write_bytes(data)
name = "RoadsBetweenJourney"
subprocess.run([str(compiler), name, f"-i={src};{base}", f"-o={out}",
                f"-f={base / 'Institute_Papyrus_Flags.flg'}", "-op", "-r"], cwd=src, check=True)
binary = out / (name + ".pex")
if not binary.exists() or binary.stat().st_size < 300:
    raise RuntimeError("Compiler did not produce a valid script.")
# Papyrus stores the absolute source path, operator and machine in three header fields.
# Only replace metadata. Keep all VM string tables, flags and code exactly as emitted.
data = binary.read_bytes()
if data[:8] != bytes.fromhex("de c0 57 fa 03 09 02 00"):
    raise RuntimeError("Unexpected Fallout 4 PEX format")
offset = 16
for _ in range(3):
    offset += 2 + struct.unpack_from("<H", data, offset)[0]
if offset >= len(data):
    raise RuntimeError("Unexpected PEX metadata")
meta = (b"RoadsBetweenJourney.psc", b"RoadsBetweenFO4", b"Build")
binary.write_bytes(data[:16] + b"".join(struct.pack("<H", len(s)) + s for s in meta) + data[offset:])
print(binary, binary.stat().st_size)
