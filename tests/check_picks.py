"""Replay the exact Fusion Map choices and start positions captured by the 0.1.1 game test."""
import json, re, subprocess
from pathlib import Path

import check_crossing as bridge
from shapely.geometry import LineString

root=Path(__file__).resolve().parents[2]
out=root/"native/results"
logs=out/"headless"
load=lambda file:json.loads(file.read_text(encoding="utf-8-sig"))
log=(logs/"verify.log").read_text(encoding="utf8")
ui=(logs/"verify-map.log").read_text(encoding="utf8")
picks={int(i):json.loads(s) for i,s in re.findall(r"route pick (\d+): (\{.*\})",ui)}
picks={i:d for i,d in picks.items() if d.get("world")==0x0600290f and d.get("op")=="destinationPicked"}
counts={int(i):int(n) for n,i in re.findall(r"Fusion Map accepted (\d+) arrows for #(\d+)",log)}
portals={int(i):int(n) for i,n in re.findall(r"Route #(\d+) world 0600290F .*?portals=(\d+)",log)}
starts={}
for line in (logs/"run.jsonl").read_text(encoding="utf8").splitlines():
    cmd,args,state=json.loads(line)
    if cmd!="plugin.call" or args["module"]!="RoadsBetweenFO4.dll":continue
    i=state.get("sequence")
    if i in picks and state.get("state")=="drawn" and state.get("world")==0x0600290f and state.get("arrows")==counts[i]:
        starts[i]=state["player"]
assert len(picks)==3 and set(starts)==set(picks)
cfg=load(out/"sweep-inputs.json")
world=next(w for w in cfg["worlds"] if w["label"]=="NukaWorld")
world["routes"]=[dict(label=str(i),ok=True,detail=True,draw=True,**{"from":starts[i],
                  "to":[point[k] for k in ("x","y","z") if k in point]}) for i,point in picks.items()]
cfg["worlds"]=[world]
src=out/"pick-inputs.json"
raw=out/"pick-raw.json"
src.write_text(json.dumps(cfg),encoding="utf8")
exe=root/"native/build/windows/x64/releasedbg/rbtest.exe"
with (out/"pick-check.log").open("wb") as f:
    subprocess.run([exe,src,raw],stdout=f,stderr=subprocess.STDOUT,check=True)
rows=[]
for r in load(raw)["checks"][0]["routes"]:
    i=int(r["label"])
    msgs=r["messages"]
    assert len(msgs)==counts[i] and r["vertices"]==portals[i]
    points=[m["from"] for m in msgs]+[msgs[-1]["to"]]
    arrows=LineString([(m["x"],m["y"]) for m in points])
    detail=LineString([p[:2] for p in r["path"]])
    row=dict(id=i,start=starts[i],pick=picks[i],vertices=r["vertices"],arrows=len(msgs),
             display=bridge.measure(bridge.clip(arrows)),route=bridge.measure(bridge.clip(detail)))
    rows.append(row)
(out/"pick-check.json").write_text(json.dumps(rows,indent=2),encoding="utf8")
for row in rows:
    print(row["id"],row["arrows"],row["display"])
    for key in ("route","display"):
        assert row[key]["overWater"]>1000 and row[key]["uncovered"]<1.

