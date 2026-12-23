"""Independent Nuka-World regression. Derive a bridge centerline from DLC reference placements."""
import json, math, mmap, os, sys, struct
from pathlib import Path
import numpy as np
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/"src"))
from esm import records, fields, u32, MASTER
out=root/"native/results"
game=Path(os.getenv("RB_DATA",str(MASTER.parent)))
refs={0x0105593B,0x0105593C}
xyz={}
with (game/"DLCNukaWorld.esm").open("rb") as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
    for sig,key,body in records(data,{b"REFR"},0x0100290F,groups={b"WRLD"}):
        if key not in refs:continue
        sub=dict(fields(body))
        assert u32(sub[b"NAME"])==0x4823 # Bridge01Mid01
        xyz[key]=np.array(struct.unpack_from("<3f",sub[b"DATA"]))
        if len(xyz)==2: break
a,b=[xyz[key][:2] for key in sorted(refs)]
center=(a+b)/2
direction=(b-a)/np.linalg.norm(b-a)
def section(line):
    # Intersect each stroke with the vertical plane midway between the two bridge pieces.
    pts=np.array(line)[:,:2]
    signed=(pts-center)@direction
    hits=np.where(np.diff(np.sign(signed)))[0]
    assert len(hits)==1
    i=hits[0]
    x=pts[i]+(pts[i+1]-pts[i])*(-signed[i]/(signed[i+1]-signed[i]))
    return x
bench=json.loads((out/"benchmark.json").read_text(encoding="utf-8"))
job=next(r for world in bench["checks"] for r in world["routes"] if r["label"]=="QA bridge")
pts=np.array(job["path"])
for name in ("nuka-before","nuka-after"):
    raw_path=out/"headless"/(name+".csv")
    if raw_path.exists():
        raw=np.loadtxt(raw_path,delimiter=",",skiprows=1)[:,2:]
        assert np.allclose(raw,pts,rtol=0,atol=.01)
starts=[m["from"] for m in job["messages"]]
poly=[[m["x"],m["y"]] for m in starts+[job["messages"][-1]["to"]]]
# Reproduce the original distance-only simplifier from the raw path. No fixed turn index.
def original(line,min_leg=11500,tolerance=2500,max_arrows=12):
    knots=[0,len(line)-1]
    while len(knots)<=max_arrows:
        best=tolerance
        where=None
        for j,(a,b) in enumerate(zip(knots,knots[1:])):
            p=line[a:b+1,:2]
            v=p-p[0]
            d=v[-1]
            t=np.clip(v@d/(d@d),0,1) if d@d else np.zeros(len(p))
            e=np.linalg.norm(v-d*t[:,None],axis=1)
            e[(np.linalg.norm(v,axis=1)<min_leg)|(np.linalg.norm(p-p[-1],axis=1)<min_leg)]=0
            i=int(e.argmax())
            if e[i]>best:best=e[i];where=(j+1,a+i)
        if where is None:break
        knots.insert(*where)
    return line[knots,:2]
old=original(pts)
assert len(old)==3 and len(poly)==5
before=section(old)
truth=section(pts)
after=section(poly)
metric=lambda x:float(np.linalg.norm(x))
report={"world":"NukaWorld","refs":[f"{k:08X}" for k in sorted(refs)],"bridgeCenter":center.tolist(),
        "pathVertices":len(pts),"navAtBridge":truth.tolist(),"previousAtBridge":before.tolist(),
        "currentAtBridge":after.tolist(),"beforeError":metric(truth-before),"afterError":metric(truth-after),
        "oldOffset":metric(before-center),"newOffset":metric(after-center),"plannedOffset":metric(truth-center),
        "previousArrows":old.tolist(),"arrows":poly}
assert report["beforeError"]>1500 and report["afterError"]<120 and report["newOffset"]<192
print("Bridge cross-section, display offset vs NAVM: %.2f -> %.2f units"%(report["beforeError"],report["afterError"]))
(out/"bridge-check.json").write_text(json.dumps(report,indent=2),encoding="utf-8")

