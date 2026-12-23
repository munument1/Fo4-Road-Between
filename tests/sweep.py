"""Run a real-data coverage test of all distinct point pairs, using local survey inputs."""
from pathlib import Path
from itertools import combinations
from collections import Counter
from statistics import median
from math import hypot
import json, os, re, sys, subprocess
root=Path(__file__).resolve().parents[2]
work=root/"work"
out=root/"native/results"
game=Path(os.getenv("RB_DATA",r"C:\Games\Steam\steamapps\common\Fallout 4\Data"))
exe=Path(os.getenv("RB_TEST_EXE",root/"native/build/windows/x64/releasedbg/rbtest.exe"))
load=lambda p:json.loads(p.read_text(encoding="utf-8-sig"))
tag=sys.argv[1] if len(sys.argv)>1 else "sweep"
assert re.fullmatch(r"[a-zA-Z0-9-]+",tag)
prior=out/"headless"/"nuka-fixed.log"
if prior.is_file():
    files=[dict(path=str(game/name),prefix=int(slot,16)) for slot,name in re.findall(
        r"\[([0-9A-F]{8})\] (.*?)  records=",prior.read_text(encoding="utf-8"))]
else:
    files=[dict(path=str(game/name),prefix=i<<24) for i,name in enumerate(
        ("Fallout4.esm","DLCRobot.esm","DLCworkshop01.esm","DLCCoast.esm","DLCworkshop02.esm",
        "DLCworkshop03.esm","DLCNukaWorld.esm"))]
assert len(files)>=7 and all(Path(e["path"]).is_file() for e in files)
worlds=[]
for slot,folder in [(0,work),(3,work/"DLC03FarHarbor"),(6,work/"NukaWorld")]:
    m=load(folder/"meta.json")
    anchors=load(folder/"anchors.json")
    if slot: anchors=anchors["places"]
    routes=[dict(label=a["en"]+" -> "+b["en"],**{"from":a["xyz"],"to":b["xyz"]}) for a,b in combinations(anchors,2)]
    worlds.append(dict(label=m.get("editor","Commonwealth"),id=(slot<<24)|(int(m["world"],16)&0xffffff),routes=routes))
config=out/(tag+"-inputs.json")
config.write_text(json.dumps(dict(files=files,worlds=worlds,survey=True)),encoding="utf-8")
raw=out/(tag+"-raw.json")
with (out/(tag+".log")).open("wb") as stream:
    subprocess.run([exe,config,raw],stdout=stream,stderr=subprocess.STDOUT,check=True)
report=load(raw)
summary=dict(plugins=report["plugins"],skipped=report["skipped"],worlds=[])
for w in report["checks"]:
    routes=w["routes"]
    ok=[r for r in routes if r["visible"]]
    short=lambda m:hypot(m["from"]["x"]-m["to"]["x"],m["from"]["y"]-m["to"]["y"])<3600
    counts=[len(r["messages"]) for r in ok]
    total=sum(counts)
    hidden=sum(short(m) for r in ok for m in r["messages"])
    errors=Counter(r["error"] or "display budget" for r in routes if not r["visible"])
    summary["worlds"].append(dict(world=w["label"],pairs=len(routes),drawn=len(ok),errors=errors,arrows=total,
        short=hidden,medianArrows=median(counts),maxArrows=max(counts),medianMs=median([r["ms"]+r["display_ms"] for r in routes])))
print(json.dumps(summary,indent=2))
(out/(tag+".json")).write_text(json.dumps(summary,indent=2),encoding="utf-8")
