"""Run a representative real-data benchmark with locally owned FO4 files and survey anchors."""
import json
import os
import subprocess
from pathlib import Path
root = Path(__file__).resolve().parents[2]
work = root/'work'
out = root/'native'/'results'
out.mkdir(exist_ok=True)
game = Path(os.getenv("RB_DATA",r"C:\Games\Steam\steamapps\common\Fallout 4\Data"))
extra = Path(os.getenv("RB_FALLOUT34",r"D:\Fallout34\mods\Fallout34 - 0.9.213"))
files = []
worlds = []
load = lambda p: json.loads(p.read_text(encoding="utf-8-sig"))
def route(a,b,detail=True,ground=False):
    return {"label": a["en"]+" -> "+b["en"], "from":a["xyz"], "to":b["xyz"][:2 if ground else 3],"detail":detail,"ok":True}
for idx,folder in [(0,work),(3,work/"DLC03FarHarbor"),(6,work/"NukaWorld"),(9,work/"F3_Wasteland"),(13,work/"FNV_WastelandNV")]:
    if not (folder/'anchors.json').exists():
        continue
    meta = load(folder/'meta.json')
    path = (extra if idx>6 else game) / meta["master"]
    if not path.is_file():
        continue
    files.append({"path":str(path),"prefix":idx<<24})
    p=load(folder/"anchors.json")
    if idx==0:
        pairs=[(0,1),(0,2),(27,28),(27,29),(2,19),(23,24)]
    else:
        p=p["places"]
        pairs=[(0,1),(0,len(p)-1)]
    cases=[route(p[a],p[b]) for a,b in pairs]
    cases.append(route(p[0],p[1],False,True))
    if idx==6:
        cases.append(dict(label="QA bridge",detail=True,ok=True,
            **{"from":[915.62915,-20931.0254,481.22977],"to":[-10054,-1034,466]}))
    worlds.append({"id":(idx<<24)|(int(meta['world'],16)&0xffffff),"label":meta.get("editor","Commonwealth"),"routes":cases})
config = out / "sample.json"
if not worlds:
    raise SystemExit("No local survey anchors or game files, benchmark did not run")
config.write_text(json.dumps(dict(files=files,worlds=worlds)),encoding="utf-8")
subprocess.run([root/"native/build/windows/x64/releasedbg/rbtest.exe",config,out/"benchmark.json"],check=True)

