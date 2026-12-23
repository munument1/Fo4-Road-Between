"""Run the Author Kit checker on good and bad packs. Usage: checker.py <RBF-Check.exe> <folder with the example packs>"""
import json, subprocess, sys, tempfile
from pathlib import Path
exe, docs = str(Path(sys.argv[1]).resolve()), Path(sys.argv[2])
def check(path):
    run = subprocess.run([exe, str(path)], capture_output=True, text=True, encoding="utf-8", timeout=60)
    return run.returncode, run.stdout.strip()
for p in sorted(docs.glob("*.json")):
    code, text = check(p)
    if json.loads(p.read_text(encoding="utf-8")).get("enabled", True): assert code == 0, (p.name, text)
print("PASS shipped example packs")
def pack(who, **more):
    return {"schemaVersion": 1, "id": "t", "stories": [{"id": "s", "title": "T", "text": "Text", "companion": who,
            "actions": [{"label": "Go", "win": {"text": "Done"}}], **more}]}
forms = lambda n: [f"Fallout4.esm|{0x800 + i:X}" for i in range(n)]
good = [pack(w) for w in ("required", "none", "DLCRobot.esm|00FD5A", ["Kit.esp|1A"], forms(8))] + [pack(forms(2), requiresPerks=forms(7))]
bad = [pack(w) for w in ("any", True, None, {}, [], forms(9), ["none"], "Kit.esp|0", "Kit.esl|1000", ["Kit.esp|1A", "KIT.esp|01a"])] + [pack(forms(1), requiresPerks=forms(8))]
with tempfile.TemporaryDirectory() as temp:
    file = Path(temp, "p.json")
    for packs, want in ((good, 0), (bad, 1)):
        for p in packs:
            file.write_text(json.dumps(p), encoding="utf-8")
            code, text = check(file)
            assert code == want, (p["stories"][0]["companion"], code, text)
print(f"PASS {len(good)} valid and {len(bad)} invalid companion conditions")
