"""Two local mod worlds previously rejected by the survey's connectivity check."""
import json,mmap,struct,subprocess,sys
from pathlib import Path
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/"src"))
from esm import fields,records,u32
out=root/"native/results"
read=lambda p:json.loads(p.read_text(encoding="utf8"))
sources=read(out/"extra-sweep-inputs.json")["files"]
inventory=read(root/"output/auto-worlds.json")["worlds"]
worlds=[]
for entry in inventory:
    if 'No anchor pair' not in entry["status"]:continue
    file=next(f for f in sources if Path(f['path']).name==entry["plugin"])
    markers={}
    loc={}
    with Path(file["path"]).open("rb") as f,mmap.mmap(f.fileno(),0,access=mmap.ACCESS_READ) as m:
        for sig,key,data in records(m,{b"REFR"},entry["world"],groups={b"WRLD"}):
            sub=dict(fields(data))
            if b"DATA" not in sub:continue
            loc[key]=struct.unpack_from("<3f",sub[b"DATA"])
            if b"XMRK" not in sub:continue
            link=sub.get(b"XLKR",b"")
            markers[key]=u32(link,4) if len(link)>=8 and not u32(link) else 0
    assert len(markers)==2
    coords=[loc.get(markers[k],loc[k]) for k in markers]
    routes=[]
    for a,b in [(0,1),(1,0)]:
        for n in [3,2]:
            routes.append(dict(label=f"{a} -> {b} / {n}d",**{"from":coords[a],"to":coords[b][:n]}))
    worlds.append(dict(label=entry["editor"],id=file["prefix"]|(entry["world"]&0xffffff),routes=routes))
assert len(worlds)==2
cfg=out/"islands-input.json"
cfg.write_text(json.dumps(dict(files=sources,survey=True,worlds=worlds)),encoding="utf8")
subprocess.run([root/"native/build/windows/x64/releasedbg/rbtest.exe",cfg,out/"islands.json"],check=True)

