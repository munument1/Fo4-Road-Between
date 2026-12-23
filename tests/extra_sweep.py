"""Test all previously auto-selected F34 and NV34 pairs in the final routing library, with and without marker altitude."""
import json, os, sys, subprocess, itertools, collections
from pathlib import Path
root=Path(__file__).resolve().parents[2]
out=root/"native/results"
exe=root/"native/build/windows/x64/releasedbg/rbtest.exe"
extra=Path(os.getenv("RB_FALLOUT34",r"D:\Fallout34\mods\Fallout34 - 0.9.213"))
load=lambda p:json.loads(p.read_text(encoding="utf-8-sig"))
files=load(out/"sweep-inputs.json")["files"]
slots={"Fallout34.esm":0x07000000,"FalloutNV34.esm":0x08000000}
for name,prefix in slots.items():
    files.append(dict(path=str(extra/name),prefix=prefix,masters=[0]))
worlds=[]
want={(w['plugin'],w["world"]):w for w in load(root/"output/auto-worlds.json")["worlds"] if w["status"]=="routed"}
for name in sorted((root/"work/auto").glob("*/*/anchors.json")):
    d=load(name)
    m=d["meta"]
    plugin=m["master"]
    key=(plugin,int(m["world"],16))
    if key not in want:continue
    pairs=list(itertools.combinations(d["places"],2))
    routes=[dict(label=a["en"]+" -> "+b["en"]+" / "+choice,**{"from":a["xyz"],"to":b["xyz"][:size]})
        for a,b in pairs for choice,size in (("marker",3),("click",2))]
    assert len(routes)==want[key]["paths"]
    worlds.append(dict(label=m["editor"],id=slots[plugin]|(key[1]&0xffffff),routes=routes))
assert len(worlds)==29 and sum(len(w['routes']) for w in worlds)==642
cfg=out/"extra-sweep-inputs.json"
cfg.write_text(json.dumps(dict(survey=True,files=files,worlds=worlds)),encoding="utf8")
with (out/"extra-sweep.log").open("wb") as f:
    subprocess.run([exe,cfg,out/"extra-raw.json"],stdout=f,stderr=subprocess.STDOUT,check=True)
data=load(out/"extra-raw.json")
summary=dict(plugins=data["plugins"],skipped=data["skipped"],worlds=len(data["checks"]),results=[],errors=[])
for w in data["checks"]:
    record=dict(name=w["label"],id="%08X"%w["id"],meshes=w["meshes"],skipped=w["skipped"],pairs=len(w["routes"])//2)
    for choice in ("marker","click"):
        allroutes=[r for r in w["routes"] if r["label"].endswith(" / "+choice)]
        record[choice]=sum(1 for r in allroutes if r["visible"])
        for r in allroutes:
            if not r["visible"]:
                summary["errors"].append(dict(world=w["label"],route=r["label"],error=r["error"] or "arrow budget",snap=[r["snap1"],r["snap2"]]))
    summary["results"].append(record)
summary["totals"]={k:sum(r[k] for r in summary["results"]) for k in ("pairs","marker","click","skipped")}
summary["totals"]["worldsWithRoute"]=sum(r["marker"]>0 for r in summary["results"])
(out/"extra-sweep.json").write_text(json.dumps(summary,indent=2),encoding="utf8")
print(summary["totals"])
print(collections.Counter(e["error"] for e in summary["errors"]))
print(summary["errors"][:4])

