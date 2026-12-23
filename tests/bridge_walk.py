"""Inspect and cross a DLC bridge through the isolated HeadlessHarness connection.
Positioning is exclusively for staging a start. Measurement uses forward and strafe inputs.
"""
from pathlib import Path
from math import atan2, degrees, hypot
import json, sys, time
root=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(root/"native/tests"))
import harness as hh
hh.h=hh.connect()
out=hh.out
center=(-6947.38599,-1003.37567)
length=hypot(-1440.97,531.89)
axis=(-1440.97/length,531.89/length)
angle=degrees(atan2(*axis))%360
def report():
    state=hh.route()
    xyz=state["player"]
    rx,ry=xyz[0]-center[0],xyz[1]-center[1]
    result=dict(xyz=xyz,along=axis[0]*rx+axis[1]*ry,side=axis[0]*ry-axis[1]*rx,
        yaw=hh.call("console.run",command="player.getangle z")["output"],
        supported=hh.call("world.get",ref=0x14)["ref"]["supported"])
    return result
def prep():
    print(hh.call("console.run",command="cow NukaWorld -2 -1"),flush=True)
    hh.frames(60)
    assert hh.call("wait.state",state="ingame",timeoutMs=90000)["reached"]
    hh.frames(190)
    print(report())
def start(offset,side):
    pos=(center[0]+axis[0]*offset-axis[1]*side,center[1]+axis[1]*offset+axis[0]*side,698)
    assert -2450<=offset<=-1100 and -295<=side<=295
    print("Stage",pos,angle,flush=True)
    for dim,x in zip("xyz",pos):
        hh.call("console.run",command=f"player.setpos {dim} {x:.3f}")
    hh.call("console.run",command=f"player.setangle z {angle:.3f}")
    hh.call("console.run",command="player.setangle x 0")
    hh.call("camera.set",mode="first")
    hh.frames(65)
    print(report())
def walk(name,ms,n):
    assert name.isalnum() and 50<=ms<=1600 and 1<=n<=24
    data=[report()]
    print("Start",data[0],flush=True)
    hh.shot(f"walk-{name}-start")
    for i in range(n):
        assert hh.call("input.button",key="event:Forward",holdMs=ms)["released"]
        hh.frames(5)
        q=report()
        print(i,round(q["along"]),round(q["side"]),tuple(map(round,q["xyz"])),flush=True)
        if data[-1]["along"]<0<=q["along"]: hh.shot(f"walk-{name}-middle")
        delta=q["along"]-data[-1]["along"]
        data.append(q)
        if (i>0 and delta<15) or abs(q["side"])>600 or q["xyz"][2]<450 or q["along"]>2200: break
    hh.shot(f"walk-{name}-end")
    (out/f"walk-{name}.json").write_text(json.dumps(dict(center=center,axis=axis,angle=angle,
        input="event:Forward",holdMs=ms,results=data),indent=2),encoding="utf-8")
try:
    assert hh.route().get("world")==0x0600290F and hh.call("harness.status")["state"]=="ingame"
    for part in sys.argv[1:]:
        cmd,_,params=part.partition(":")
        if cmd=="prep":prep()
        elif cmd=="start":start(*map(float,params.split(",")))
        elif cmd=="inspect":
            print(report())
            print(hh.call("world.get",ref=0x14))
            for ref in (0x0605593B,0x0605593C):
                print(hh.call("world.get",ref=ref))
        elif cmd=="shot":hh.shot(params)
        elif cmd=="tilt":
            pitch=int(params)
            assert abs(pitch)<=80
            print(hh.call("console.run",command=f"player.setangle x {pitch}"))
            hh.frames(8)
        elif cmd=="strafe":
            amount=int(params)
            assert 0<abs(amount)<=1200
            print(hh.call("input.button",key="A" if amount>0 else "D",holdMs=abs(amount)))
            hh.frames(10)
            print(report())
        elif cmd=="walk":
            name,ms,n=params.split(",")
            walk(name,int(ms),int(n))
        else: raise ValueError(cmd)
finally: hh.h.close()
