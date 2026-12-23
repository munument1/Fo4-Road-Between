"""Fallout4.esm on-disk coverage. No game, saves, installed mods or network required.
The locations reproduce the root-map XY and raw marker Z returned by Fusion Map 2.2.
Optional argument 2 compares non-blocked routes with the prior host executable."""
import json
from pathlib import Path
from subprocess import run
import sys

root=Path(__file__).resolve().parents[1]
exe=root/"build/windows/x64/releasedbg/rbtest.exe"
out=root/"results/vehicle-destinations"
out.mkdir(parents=True,exist_ok=True)
esm=Path(sys.argv[1]).resolve(strict=True)
# Form IDs identify the source of the fixtures only. The plugin matches data from the active load order.
blocked={
    "Vault 81 Atrium / 0021DDB9": [-40789.652,-20621.436,2789.353],
    "Railroad HQ / 0014D16F": [32562.096,234.412,542.148],
    "Institute / 0002B7CC": [-16775.348,1159.661,1116.982],
    "Diamond City Market / 0001CAD8": [-15010.579,-27441.979,-1345.237],
    "Diamond City / 0001CAD5": [-17464.94,-29950.375,-804.307],
    "Home Plate / 00156897": [-13221.471,-25991.395,-1288.283],
    "Goodneighbor / 00022628": [20826.12,-11904.714,762.975],
    "Unknown marker": [-64555.125,75111.25,6123.5]
}
outside={
    "Concord / 00082138": [-60286.012,72977.789,6511.331],
    "Red Rocket / 00024FBE": [-69379,80148.047,7341.836],
    "Vault 81 / 00047650": [-37803.199,-23720.891,2060.54],
    "Lexington / 00024F9C": [-33029.695,41006.219,5372.536],
    "Bunker Hill / 0002B880": [18232.314,14378.211,1271.716],
    "Diamond City outer road (2D)": [-14466.8,-28763.5],
    "Unnamed exterior XYZ": [-14466.8,-28763.5,1471.0],
}
cases=[]
for name,end in (blocked|outside).items():
    for mode in ("foot","road","air"):
        cases.append({"label":name+" / "+mode,"from":[-80352,89600,7784],"to":end,
            "pickedLocation":len(end)==3 and not name.startswith("Unnamed"),"mode":mode})
config={"files":[{"path":str(esm),"prefix":0}],
        "worlds":[{"id":60,"label":"Commonwealth","routes":cases}]}
(out/"inputs.json").write_text(json.dumps(config),encoding="utf8")
def probe(binary,kind):
    with (out/(kind+".log")).open("wb") as stream:
        run([Path(binary).resolve(strict=True),"inputs.json",kind+".json"],check=True,stdout=stream,
            stderr=stream,cwd=out)
    return json.loads((out/(kind+".json")).read_text(encoding="utf8"))["checks"][0]["routes"]
rows=probe(exe,"current")
prior=probe(sys.argv[2],"baseline") if len(sys.argv)>2 else [None]*len(cases)
report=[]
for case,after,before in zip(cases,rows,prior,strict=True):
    name=case["label"]
    reject=case["mode"]!="foot" and name.rsplit(" / ",1)[0] in blocked
    assert (after["error"]=="vehicle exterior only")==reject,(name,after["error"])
    if reject:
        assert not after["vertices"] and not after["visited"] and not after["visible"],name
    elif before:
        for k in ("vertices","visited","distance","pref","snap1","snap2","error","visible"):
            assert after[k]==before[k],(name,k,before[k],after[k])
    report.append(dict(label=name,rejected=reject,after=after["error"] or "routed",
        before=(before["error"] or "routed") if before else None))
(out/"summary.json").write_text(json.dumps(report,indent=2)+"\n",encoding="utf8")
print("PASS",len(rows),"probes,",sum(r["rejected"] for r in report),"blocked before search.",
    "Previous routing compared." if prior[0] else "No prior build supplied.")
