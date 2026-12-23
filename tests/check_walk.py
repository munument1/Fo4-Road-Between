"""Verify 0.1.1 player movements across the Nuka-World bridge in both directions."""
import json
from math import dist
from shapely.geometry import LineString
import check_crossing as bridge

results={}
for direction,names in [("outbound",("verifyfirst","verifysecond")),("return",("return","arrive"))]:
    legs=[bridge.load(bridge.headless/f"walk-{name}.json")["results"] for name in names]
    pts=legs[0]+legs[1]
    first,last=(s["along"] for s in (pts[0],pts[-1]))
    if direction=="outbound":
        assert first<-1800 and last>1900
    else:
        assert first>1900 and last<-1800
    assert all(s["supported"] for s in pts)
    xyz=[s["xyz"] for s in pts]
    step=max(dist(a,b) for a,b in zip(xyz,xyz[1:]))
    assert step<450 and min(p[2] for p in xyz)>325
    report=bridge.measure(LineString([p[:2] for p in xyz]))
    assert report["overWater"]>1000 and report["uncovered"]<1
    results[direction]=dict(files=list(names),samples=len(pts),maxStep=step,start=first,end=last,
        supported=sum(s["supported"] for s in pts),minZ=min(p[2] for p in xyz),waterZ=325,projected=report)
(bridge.report/"walk-check.json").write_text(json.dumps(results,indent=2),encoding="utf8")
print(json.dumps(results,indent=2))

