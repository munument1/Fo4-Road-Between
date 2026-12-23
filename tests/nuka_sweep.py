"""Check both directions, marker/ground targets, water coverage and a measured Nuka-World bridge.
Run with the research tree, after sample.py, bridge.py and sweep.py. Never reads a save.
"""
from pathlib import Path
from itertools import permutations
import json, os, subprocess
from collections import Counter
import contourpy
import numpy as np
import shapely
from shapely.geometry import LineString, Polygon

import check_crossing as bridge  # Verifies the original gate case and supplies the two deck placements.

root=Path(__file__).resolve().parents[2]
out=root/"native/results"
world=root/"work/NukaWorld"
load=lambda path:json.loads(path.read_text(encoding="utf-8-sig"))
test=Path(os.getenv("RB_TEST_EXE",root/"native/build/windows/x64/releasedbg/rbtest.exe"))
cfg=load(out/"sweep-inputs.json")
places=load(world/"anchors.json")["places"]
spec=next(w for w in cfg["worlds"] if w["label"]=="NukaWorld")
spec["routes"]=[
    {"label":a["en"]+" > "+b["en"]+mode,"detail":True,"from":a["xyz"],"to":b["xyz"][:n],"ok":True,"draw":True}
    for a,b in permutations(places,2) for n,mode in ((2," 2D"),(3," 3D"))]
cfg["worlds"]=[spec]
src=out/"nuka-sweep-inputs.json"
raw=out/"nuka-sweep-raw.json"
src.write_text(json.dumps(cfg),encoding="utf8")
with (out/"nuka-sweep.log").open("wb") as f:
    subprocess.run([test,src,raw],stdout=f,stderr=subprocess.STDOUT,check=True)
data=load(raw)
assert data["skipped"]==0 and data["checks"][0]["skipped"]==0
routes=data["checks"][0]["routes"]

# Compute a continuous shoreline per cell, independent of the plugin's 128-unit bit grid.
t=np.load(world/"terrain.npz")
polys=[]
grid=np.arange(33)*128.
for (cx,cy),height,level in zip(t["coords"],t["heights"],t["water"]):
    if height.min()>=level: continue
    d=contourpy.contour_generator(x=grid+4096*cx,y=grid+4096*cy,z=height-level,fill_type="OuterOffset")
    paths,indices=d.filled(-1.e10,0.)
    for coords,parts in zip(paths,indices):
        rings=[coords[i:j] for i,j in zip(parts,parts[1:])]
        polys.append(Polygon(rings[0],rings[1:]))
water=shapely.union_all(polys)
def arrows(r):
    moves=r["messages"]
    pts=[a["from"] for a in moves]+[moves[-1]["to"]]
    return LineString([(p["x"],p["y"]) for p in pts])
rows=[(r,arrows(r).intersection(water),LineString([p[:2] for p in r["path"]]).intersection(water)) for r in routes]
# Cross-check against the separate offline NAVM extraction. This is a 2D footprint, not a collision test.
surfaces=shapely.buffer(shapely.union_all([line for _,line,_ in rows]),640)
shapely.prepare(surfaces)
nav=np.load(world/"nav.npz")
p=nav["geom"][:,:,:2]
candidate=np.load(world/"base.npz")["main"]&((nav["flags"]&8)==0)
candidate&=shapely.intersects_xy(surfaces,p[:,:,0].mean(axis=1),p[:,:,1].mean(axis=1))
dry=shapely.union_all(shapely.polygons(p[candidate]))
counts=Counter()
deck=[]
maxGap=0.
worst=None
mismatches=[]
for r,line,rawLine in rows:
    if rawLine.length: counts["rawOverWater"]+=1
    if line.length: counts["displayOverWater"]+=1
    if bool(line.length)!=bool(rawLine.length): mismatches.append(r["label"])
    if not line.length: continue
    delta=line.difference(dry)
    if delta.length>.01:
        counts["outsideDryFootprint"]+=1
        samples=shapely.points(shapely.get_coordinates(shapely.segmentize(delta,8.)))
        gap=float(shapely.distance(samples,dry).max())
        if gap>maxGap: maxGap=gap; worst=r["label"]
    cut=line.intersection(bridge.window)
    if cut.length:
        deck.append(dict(label=r["label"],arrows=len(r["messages"]),overWater=cut.length,
                         uncovered=cut.difference(bridge.footprint).length))
report=dict(plugins=data["plugins"],markers=len(places),queries=len(rows),accepted=sum(r["visible"] for r in routes),
            counts=counts,waterPresenceDifferences=mismatches,bridge=deck,
            maxSampleStep=8,maxGapToOfflineDryTriangles=maxGap,largestGapRoute=worst)
(out/"nuka-sweep.json").write_text(json.dumps(report,indent=2),encoding="utf8")
print(json.dumps(report,indent=2))
assert len(rows)==180==report["accepted"] and not mismatches
assert len(deck)==4 and all(row["uncovered"]<1 for row in deck)
assert maxGap<40, "inspect proximity to dry triangles and re-check the relevant bridge in-game"

