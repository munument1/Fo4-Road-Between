"""Independent local Nuka-World deck test, using measured height and collision-on movement samples."""
from pathlib import Path
import sys, math, json, csv, mmap, struct
import numpy as np
import contourpy
import shapely
from shapely.affinity import rotate,translate
from shapely.geometry import Polygon, LineString, Point, box
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/"src"))
from esm import fields,records,MASTER,u32
from surface import models
report=root/"native/results"
headless=report/"headless"
load=lambda p:json.loads(p.read_text(encoding="utf8"))
b=load(report/"bridge-check.json")
terrain=np.load(root/"work/NukaWorld/terrain.npz")
z=np.full((97,97),np.nan)
for (cx,cy),ht,wl in zip(terrain["coords"],terrain["heights"],terrain["water"]):
    if -3<=cx<=-1 and -2<=cy<=0:
        dx=(cx+3)*32
        dy=(cy+2)*32
        z[dy:dy+33,dx:dx+33]=ht-wl
assert np.isfinite(z).all()
gen=contourpy.contour_generator(x=(np.arange(97)-96)*128,y=(np.arange(97)-64)*128,z=z,fill_type='OuterOffset')
def below(level):
    paths,indices=gen.filled(-1.e10,level)
    polys=[]
    for coords,parts in zip(paths,indices):
        rings=[coords[i:j] for i,j in zip(parts,parts[1:])]
        polys.append(Polygon(rings[0],rings[1:]))
    return shapely.union_all(polys)
water=below(0)
name='architecture/unique/bridge01/bridge01mid01.nif'
m=dict(models({name}))[name]
n=np.cross(m[:,1]-m[:,0],m[:,2]-m[:,0])
u=m[n[:,2]>0.75*np.linalg.norm(n,axis=1)]
# Keep upward faces near the road and sidewalk surfaces. Do not use the understructure.
t=u[(u[:,:,2].min(1)>=446)&(u[:,:,2].max(1)<=491)]
deck=shapely.union_all(shapely.polygons(t[:,:,:2]))
pieces=[]
with (MASTER.parent/"DLCNukaWorld.esm").open("rb") as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as data:
    for sig,i,body in records(data,{b"REFR"},0x0100290F,groups={b"WRLD"}):
        if f"{i:08X}" not in b["refs"]:continue
        rec=dict(fields(body))
        assert u32(rec[b"NAME"])==0x4823
        x,y,h,rx,ry,r=struct.unpack("<6f",rec[b"DATA"])
        assert abs(rx)+abs(ry)<.00001 and b"XSCL" not in rec
        pieces.append(translate(rotate(deck,-r,origin=(0,0),use_radians=True),xoff=x,yoff=y))
assert len(pieces)==2
footprint=shapely.union_all(pieces)
pts=np.loadtxt(headless/"nuka-after.csv",delimiter=",",skiprows=1)[:,2:]
assert np.array_equal(np.loadtxt(headless/"nuka-before.csv",delimiter=",",skiprows=1)[:,2:],pts)
path=LineString(pts[:,:2])
old=LineString(b["previousArrows"])
now=LineString(b["arrows"])
samples=sum([load(headless/f"walk-{k}.json")["results"] for k in ("firstleg","secondleg")],[])
assert all(p["supported"] for p in samples)
assert samples[0]["along"]<-1700 and samples[-1]["along"]>1900
walk=LineString([s["xyz"][:2] for s in samples])
def measure(line):
    onwater=line.intersection(water)
    return dict(overWater=onwater.length,overBridge=onwater.intersection(footprint).length,
        uncovered=onwater.difference(footprint).length)
window=box(-10800,-4500,-2800,1400)
clip=lambda p:p.intersection(window)
evidence=dict(reference=b["refs"],units="FO4 world units",bounds=window.bounds,
    old=measure(clip(old)),new=measure(clip(now)),calculated=measure(clip(path)),inputSegments=measure(walk),
    samples=len(samples),supported=sum(s["supported"] for s in samples),
    alongBridge=[samples[0]["along"],samples[-1]["along"]],minZ=min(s["xyz"][2] for s in samples),waterZ=325,
    inDeck=sum(footprint.covers(Point(*s["xyz"][:2])) for s in samples))
assert evidence["old"]["uncovered"]>1500
for label in ("new","calculated","inputSegments"):
    assert evidence[label]["overWater"]>1000 and evidence[label]["uncovered"]<1.
assert evidence["minZ"]>evidence["waterZ"] and len(samples)==15
print(json.dumps(evidence,indent=2))
(report/"crossing.json").write_text(json.dumps(evidence,indent=2),encoding="utf8")
def lines(geom):
    result=[]
    def parts(g):
        if g.is_empty:return
        if g.geom_type=="Polygon":
            parts(g.exterior)
            for r in g.interiors:parts(r)
        elif hasattr(g,"geoms"):
            for e in g.geoms:parts(e)
        elif g.geom_type!="Point":
            result.append([[round(x),round(y)] for x,y in g.coords])
    parts(geom)
    return result
contours=[]
for level in [48,96,144,192,240,288,336,384]:
    for x in gen.lines(level):
        if len(x)>1:
            contours+=lines(clip(LineString(x)).simplify(12))
detail=dict(water=lines(clip(water).simplify(8)),contours=contours,
    decks=[lines(q.buffer(1).buffer(-1).simplify(5)) for q in pieces],old=lines(clip(old))[0],now=lines(clip(now))[0],
    raw=lines(clip(path))[0],walk=lines(walk)[0],stop=load(headless/"walk-deck.json")["results"][-1]["xyz"][:2])
(report/"crossing-view.json").write_text(json.dumps(detail,separators=(",",":")),encoding="utf8")

