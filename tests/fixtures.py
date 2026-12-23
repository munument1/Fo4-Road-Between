"""Small generated records for rbtest. Run outside the game. No installed mods or profiles used."""
import json
from pathlib import Path
import struct
import subprocess
import tempfile
import zlib

root = Path(__file__).resolve().parents[1]
exe = root/"build/windows/x64/releasedbg/rbtest.exe"
out = root/"results"
out.mkdir(exist_ok=True)
W = 0x800
A, B, L = 0x900, 0x901, 0x01000901
ESL = 0xFE012000
SRC, DST = [100,100,100], [1900,1900,100]
pack = lambda fmt,*args:struct.pack("<"+fmt,*args)
u32 = lambda n: pack("I",n)
def sub(tag,body,ext=False):
    return (sub(b"XXXX",u32(len(body))) if ext else b"")+pack("4sH",tag,0 if ext else len(body))+body
def rec(tag,key,body=b"",flags=0):
    if flags&0x40000: body=u32(len(body))+zlib.compress(body)
    return pack("4sIIIIHH",tag,len(body),flags,key,0,131,0)+body
def group(label,kind,body):
    if isinstance(label,bytes):label=int.from_bytes(label,"little")
    return pack("4sIIIII",b"GRUP",24+len(body),label,kind,0,0)+body
def plugin(records,masters=(),*,world=W,define=False,light=False,nav=(),extras=b""):
    header=b"".join(sub(b"MAST",k.encode()+b"\0")+sub(b"DATA",b"\0"*8) for k in masters)
    # Both external and interior groups are deliberately absent unless part of the case.
    data=rec(b"TES4",0,header,0x200 if light else 0)
    wrld=rec(b"WRLD",world,sub(b"DNAM",pack("ff",0,0))) if define else b""
    data+=group(b"WRLD",0,wrld+group(world,1,b"".join(records)))
    if nav:
        evidence=b"".join(sub(b"NVMI",u32(i)+bytes(16)+pack("f",v)) for i,v in nav)
        data+=group(b"NAVI",0,rec(b"NAVI",0x850,evidence))
    return data+extras
def mesh(key,left,target,*,z=100,extra=0,flags=0,linkType=0,noLink=False,off=0,north=0,world=W,version=15):
    verts=[(0,0),(2000,0),(0,2000)] if left else [(0,2000),(2000,0),(2000,2000)]
    data=pack("IIIhhI",version,0,world,0,0,len(verts))+b"".join(pack("fff",x+off,y+north,z) for x,y in verts)
    side=1 if left else 0
    neighbors=[-1,-1,-1]
    if not noLink: neighbors[side]=0
    data+=u32(1)+pack("3H3hfBHH",0,1,2,*neighbors,0,extra,flags|(1<<side),0)
    data+=u32(1)+pack("IIhB",linkType,target,0,1-side)+bytes(52)
    return rec(b"NAVM",key,sub(b"NVNM",data,True),0x40000)
def query(ok,error="",start=SRC,end=DST,**kw):
    return dict(label=error or "connected",ok=ok,error=error,maxSnap=64,**{"from":start,"to":end},**kw)
def verify(temp,case,files,worlds,**kw):
    sources=[]
    for name,prefix,content,*masters in files:
        f=temp/name
        f.write_bytes(content)
        sources.append(dict(path=str(f),prefix=prefix,masters=masters))
    request=temp/"config.json"
    request.write_text(json.dumps(dict(files=sources,worlds=worlds,**kw)),encoding="utf-8")
    result=subprocess.run([exe,request,temp/"result.json"],stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
    if result.returncode:
        raise RuntimeError(case+"\n"+result.stdout.decode("utf8","replace"))
    print("PASS",case)
    passed.append(case)
def vehicle_cases(temp):
    M,ARRIVE=0x930,0x931
    def persistent(*records):
        return group(0x810,6,group(0x810,8,b"".join(records)))
    def interior(*records):
        return group(b"CELL",0,group(0,2,group(0,3,persistent(*records))))
    def position(ref,marker=False,link=None,flags=0x400):
        data=sub(b"NAME",u32(0x10 if marker else 0x34))
        if marker:data+=sub(b"XMRK",b"")
        if link is not None:data+=sub(b"XLKR",pack("II",0,link))
        data+=sub(b"DATA",pack("6f",*DST,0,0,0))
        return rec(b"REFR",ref,data,flags)
    def base(*records,extra=b""):
        return ("Base.esm",0,plugin([mesh(A,True,B),mesh(B,False,A),persistent(*records)],
                                  define=True,extras=extra))
    def patch(*records,extra=b""):
        return ("Over.esl",ESL,plugin([persistent(*records)],["Base.esm"],light=True,extras=extra),0)
    def probe(label,allowed,*files):
        routes=[query(True,pickedLocation=True),query(True,mode="road",end=DST[:2]),query(True,mode="air")]
        for mode in ("road","air"):
            routes.append(query(allowed,"" if allowed else "vehicle exterior only",mode=mode,pickedLocation=True))
        verify(temp,"Mounted marker - "+label,files,[dict(id=W,label="Generated",routes=routes)])
    icon=position(M,True,ARRIVE,0x40400)
    target=position(ARRIVE)
    valid=base(icon,target)
    probe("same exterior",True,valid)
    hidden=position(M,True,ARRIVE,0xc00)
    probe("quest-revealed exterior",True,base(hidden,target))
    probe("quest-revealed interior",False,base(hidden,extra=interior(target)))
    probe("without default link",True,base(position(M,True)))
    probe("interior link",False,base(icon,extra=interior(target)))
    probe("different exterior",False,base(icon,extra=group(b"WRLD",0,group(W+1,1,persistent(target)))))
    probe("projected child only",False,base(extra=group(b"WRLD",0,group(W+1,1,persistent(icon,target)))))
    probe("ambiguous",False,base(icon,target,position(M+4,True)))
    probe("disabled arrival",False,base(icon,position(ARRIVE,flags=0xc00)))
    probe("ESL inserts valid marker",True,base(target),patch(position(0x01000933,True,ARRIVE)))
    probe("ESL deletes marker",False,valid,patch(rec(b"REFR",M,flags=0x20)))
    probe("ESL moves arrival indoors",False,valid,patch(extra=interior(target)))
    probe("ESL restores arrival outside",True,base(icon,extra=interior(target)),patch(target))

def test(temp):
    base=("Base.esm",0,plugin([mesh(A,True,B,extra=2),mesh(B,False,A)],define=True,nav=[(A,1),(B,0)]))
    main=("Patch.esl",ESL,plugin([mesh(A,True,L,extra=2),rec(b"NAVM",B,flags=0x20),mesh(L,False,A,flags=64)],
            ["BASE.ESM"],light=True,nav=[(L,1)]),0)
    def descriptor(*routes,**kw):
        return [dict(id=W,label="Generated",routes=routes,**kw)]
    def trigger(key,kind=0x2e503,flags=0x400,extra=b""):
        body=sub(b"NAME",u32(kind))+sub(b"XPRM",pack("fff",300,300,160)+bytes(16)+u32(1))
        return rec(b"REFR",key,body+extra+sub(b"DATA",pack("6f",900,800,120,0,0,0)),flags)
    def triggers(*boxes):
        return group(0x810,6,group(0x810,8,b"".join(boxes)))
    refs=triggers(trigger(0x910),trigger(0x911,0x2e504,0x40400),trigger(0x912,0x2e506),
                  trigger(0x913,0x2dfe5,0xc00),trigger(0x914,0x2e505,extra=sub(b"XESP",bytes(8))),
                  trigger(0x915,extra=sub(b"VMAD",b"EventNum")))
    rebase=("Base.esm",0,plugin([mesh(A,True,B),mesh(B,False,A),refs],define=True))
    verify(temp,"standard and compressed game triggers, conditional exclusions",[rebase],descriptor(query(True)),sites=2)
    edited=triggers(rec(b"REFR",0x910,flags=0x20),trigger(0x911,0xac4f4),trigger(0x01000915))
    verify(temp,"winning encounter references include ESL additions and remove deleted sites",
        [rebase,("Sites.esl",ESL,plugin([edited],["Base.esm"],light=True),0)],descriptor(query(True)),sites=1)
    verify(temp,"compressed XXXX, bilateral portal, no Z, snap limits", [base],descriptor(
        query(True),query(True,end=DST[:2]),query(False,"already there",end=SRC),
        query(False,"no dry mesh near player",start=[-999,0,0]),
        query(False,"no dry mesh near destination",end=[0,0,1000]),
        query(False,"invalid coordinates or settings",roadBias=0),meshes=2,dry=2,preferred=1,edges=1))
    verify(temp,"ESL adds replacement, deletes original and links to full master", [base,main],
        descriptor(query(True),meshes=2,dry=2,preferred=2,edges=1),replaced=2,deleted=1,expectedWorlds=[W])
    def override(name,body,expected,*,deleted=1,**counts):
        last=("Last.esp",0x05000000,plugin([body],["base.esm","patch.esl"]),0,ESL)
        verify(temp,name,[base,main,last],descriptor(expected,**counts),replaced=3,deleted=deleted)
    dry=query(False,"no dry mesh near destination")
    disconnected=query(False,"no connected dry route")
    split=("Split.esm",0,plugin([mesh(A,True,B,noLink=True),mesh(B,False,A,noLink=True)],define=True))
    verify(temp,"direct flight from altitude over disconnected ground", [split],descriptor(
        query(True,mode="air",start=[-18000,-21000,6100],end=DST[:2]),
        query(True,mode="air"),query(False,"no connected dry route",mode="road",cost=9),
        query(False,"unsupported ride",mode="passenger")))
    verify(temp,"flight over absent ground resumes from moving and paused stops", [split],descriptor(
        query(True,mode="air",start=[-18000,-21000,6100],end=DST[:2])),compareRides=True,checkStops=True)
    samples=json.loads((temp/"result.json").read_text(encoding="utf8"))["checks"][0]["routes"][0]["stops"]
    assert len(samples)==3 and all(x["continued"] and x["laterStop"] for x in samples)
    verify(temp,"road preference and unchanged pedestrian cost",[base],descriptor(
        query(True,mode="road",cost=9),query(True,mode="road",roadBias=13,cost=13),query(True,cost=3.8)))
    override("no aircraft landing on water",mesh(L,False,A,extra=4),
             query(False,"no dry mesh near destination",mode="air",start=[500,300,4000]),dry=1)
    override("full plugin deletes ESL-owned mesh",rec(b"NAVM",L,flags=0x20),dry,deleted=2,meshes=1,edges=0)
    override("modern water bit",mesh(L,False,A,extra=4),dry,dry=1,edges=0,water=[
        dict(position=[1664,1664],wet=True),dict(position=[128,128],wet=False)])
    override("legacy water bit",mesh(L,False,A,flags=64|512),dry,dry=1,edges=0)
    override("deleted triangle",mesh(L,False,A,flags=8),dry,dry=1,edges=0)
    override("below WRLD waterline",mesh(L,False,A,z=-10),query(False,"no dry mesh near destination",end=DST[:2]),dry=1)
    override("one-way connection",mesh(L,False,A,noLink=True),disconnected,dry=2,edges=0)
    override("do not use a drop-only link",mesh(L,False,A,linkType=1),disconnected,edges=0)
    override("misaligned portal",mesh(L,False,A,off=25),disconnected,edges=0)
    override("incompatible NVNM version",mesh(L,False,A,version=12),dry,skipped=1,meshes=1)
    override("truncated NVNM cannot revive old mesh",rec(b"NAVM",L,sub(b"NVNM",bytes(2))),dry,skipped=1)
    deleted=rec(b"TES4",0,sub(b"MAST",b"Base.esm\0"))+group(b"WRLD",0,rec(b"WRLD",W,flags=0x20))
    verify(temp,"deleted parent world",[base,("Del.esp",0x01000000,deleted)],descriptor(unavailable=True),expectedWorlds=[])
    invalid=plugin([rec(b"NAVM",A,flags=0x20)],["Base.esm"],extras=b"bad")
    verify(temp,"reject truncated plugin transaction",[base,("Invalid.esp",0x06000000,invalid)],
        descriptor(query(True),meshes=2,edges=1),skipped=1,replaced=0,deleted=0)
    missing=plugin([rec(b"NAVM",A,flags=0x20)],["unknown.esm"])
    verify(temp,"missing master",[base,("Missing.esp",0x03000000,missing)],descriptor(query(True)),skipped=1)
    own=0x01000800
    light=("World.esl",ESL,plugin([mesh(0x01000900,True,L,world=own),mesh(L,False,0x01000900,world=own)],
        ["BASE.esm"],world=own,define=True,light=True),0)
    verify(temp,"unregistered ESL-owned worldspace",[base,light],
        [dict(id=ESL|0x800,label="light",routes=[query(True)],meshes=2,edges=1)],expectedWorlds=[W,ESL|0x800])
    # A negative cell has custom water at 50 and flat ground at 40. Test signed cell keys and VHGT.
    cell=rec(b"CELL",0x810,sub(b"XCLC",pack("ii",-1,-2))+sub(b"XCLW",pack("f",50)))
    land=rec(b"LAND",0x811,sub(b"VHGT",pack("f",5)+bytes(1092)))
    water=plugin([mesh(A,True,B),mesh(B,False,A),cell,group(0x810,6,group(0x810,9,land))],define=True)
    verify(temp,"negative exterior cell and XCLW override",[("Water.esm",0,water)],descriptor(query(True),
        water=[dict(position=[-500,-4400],wet=True),dict(position=[1,1],wet=False)]))
    # Direct path would cut through a flooded square, but dry triangles trace its southern edge.
    # Eight 1024-unit tiles following a U-shaped walk. A single arrow must fail closed.
    tiles=[(0,2),(0,1),(0,0),(1,0),(2,0),(3,0),(3,1),(3,2)]
    vertices={}
    faces=[]
    def vertex(p):
        return vertices.setdefault(p,len(vertices))
    for x,y in tiles:
        a,b,c,d=[vertex((x+u,y+v)) for u,v in [(0,0),(1,0),(0,1),(1,1)]]
        faces.extend([(a,b,c),(c,b,d)])
    edges={(face[k],face[(k+1)%3]):i for i,face in enumerate(faces) for k in range(3)}
    data=pack("IIIhhI",15,0,W,0,0,len(vertices))+b"".join(pack("fff",1024*x,1024*y,100) for x,y in vertices)
    data+=u32(len(faces))
    for face in faces:
        neighbors=[edges.get((face[(k+1)%3],face[k]),-1) for k in range(3)]
        data+=pack("3H3hfBHH",*face,*neighbors,0,0,0,0)
    data+=bytes(56)
    # Two additional wet faces on the inside of the U, no LAND record.
    waterA=mesh(0x950,True,0x951,extra=4,off=1024,north=1024)
    waterB=mesh(0x951,False,0x950,extra=4,off=1024,north=1024)
    u=plugin([rec(b"NAVM",A,sub(b"NVNM",data)),waterA,waterB],define=True)
    verify(temp,"water without LAND, bank detour, insufficient arrow budget",[
        ("Detour.esm",0,u)],descriptor(
            query(True,start=[500,2500,100],end=[3600,2500,100],draw=True),
            query(True,start=[500,2500,100],end=[3600,2500,100],maxArrows=1,draw=False),
            water=[dict(position=[1800,2100],wet=True),dict(position=[1300,800],wet=False)]))
    # The center of a narrow, curved bridge is 160 units off the chord. A 192-unit
    # path-deviation test accepts a shortcut through open water. The deck test must not.
    cell=rec(b"CELL",0x810,sub(b"XCLC",pack("ii",0,0))+sub(b"XCLW",pack("f",50)))
    pts=[(1024*x,1500+dy+edge,100) for x,dy in enumerate([0,80,160,80,0]) for edge in [-40,40]]
    faces=[face for k in range(0,8,2) for face in [(k,k+2,k+1),(k+1,k+2,k+3)]]
    links={(f[j],f[(j+1)%3]):i for i,f in enumerate(faces) for j in range(3)}
    data=pack("IIIhhI",15,0,W,0,0,len(pts))+b"".join(pack("fff",*p) for p in pts)+u32(len(faces))
    for f in faces:
        neighbors=[links.get((f[(j+1)%3],f[j]),-1) for j in range(3)]
        data+=pack("3H3hfBHH",*f,*neighbors,0,0,0,0)
    curved=plugin([rec(b"NAVM",A,sub(b"NVNM",data+bytes(56))),cell,group(0x810,6,group(0x810,9,land))],define=True)
    a,b=[64,1505,100],[4032,1505,100]
    verify(temp,"narrow curved bridge inside normal LAND tolerance",[("Curved.esm",0,curved)],descriptor(
        query(True,start=a,end=b,maxArrows=1,draw=False),
        query(True,start=a,end=b,maxArrows=2,draw=True),
        query(True,start=b,end=a[:2],maxArrows=1,draw=False),
        query(True,start=b,end=a[:2],maxArrows=2,draw=True),
        water=[dict(position=[2048,1505],wet=True)]))
def local_cases(temp):
    """World names, file order and the faction are arbitrary on purpose."""
    prefix=0x22000000
    world,faction=0x800,0x812
    actor,ref,other,table,wrapper=0x910,0xa00,0x911,0x920,0x921
    data=lambda tag,label:sub(tag,label.encode()+b"\0")
    def npc(key,*,label="CoastalHunter",flags=8,ai=2,level=4,mask=0,tpl=None,extra=b"",team=faction):
        body=data(b"EDID",label)+sub(b"ACBS",pack("I6H",flags,0,level,0,0,0,mask)+bytes(4))
        body+=sub(b"SNAM",u32(team)+b"\0")+sub(b"AIDT",bytes([ai])+bytes(19))
        if tpl:body+=sub(b"TPLT",u32(tpl))
        return rec(b"NPC_",key,body+extra,0x40000)
    def leveled(key,items,extra=b""):
        body=data(b"EDID","CharHunter")+sub(b"LLCT",bytes([len(items)]))
        for level,id in items:body+=sub(b"LVLO",pack("III",level,id,1))
        return rec(b"LVLN",key,body+extra)
    def placed(key,base=actor,extra=b"",flags=0,x=None):
        if x is None:x=(key&255)*400
        return rec(b"ACHR",key,sub(b"NAME",u32(base))+sub(b"DATA",pack("6f",x,0,10,0,0,0))+extra,flags)
    def assets(bases,lists=b"",quests=b""):
        return group(b"NPC_",0,bases)+group(b"LVLN",0,lists)+group(b"QUST",0,quests)
    def source(placements,definitions=None):
        if definitions is None:definitions=assets(npc(actor))
        fact=group(b"FACT",0,rec(b"FACT",faction,data(b"EDID","HunterFaction")))
        return ("Coast.esm",prefix,plugin(placements,define=True,extras=fact+definitions))
    def patch(placements=(),definitions=b""):
        return ("Changes.esl",ESL,plugin(placements,["Coast.esm"],extras=definitions,light=True),prefix)
    def check(title,files,expected,*,skipped=0,solo=False):
        verify(temp,title,files,[],areas=[prefix|world],skipped=skipped)
        report=json.loads((temp/"result.json").read_text())
        area=report["areas"][0]
        assert area["custom"]
        assert all(n["solitary"] == solo for n in area["actors"]),title
        actual=[(n["form"],n["faction"],n["min"],n["enemyOnly"]) for n in area["actors"]]
        if actual!=expected:raise ValueError((title,actual,expected))
    ordinary=[placed(ref),placed(ref+1)]
    good=[(prefix|actor,prefix|faction,4,False)]
    original=source(ordinary)
    check("unregistered world and compressed actor", [original], good)
    check("large creature from mixed case editor id",
          [source(ordinary,assets(npc(actor,label="CoastalDEATHclaw")))],good,solo=True)
    check("large creature through an inherited base",
          [source(ordinary,assets(npc(actor,tpl=other,mask=1)+npc(other,label="Mod_YaoGuai")))],good,solo=True)
    check("local winning override can replace large creature classification",
          [source(ordinary,assets(npc(actor,label="GiantDeathclaw"))),patch(definitions=assets(npc(actor)))],good)
    check("single reference or overlapping references provide insufficient evidence",
          [source([placed(ref),placed(ref+1,x=0)])],[])
    check("deleted reference overrides earlier local placement",[original,patch([rec(b"ACHR",ref,b"",0x20)])],[])
    check("winning light override repoints to scripted actor",
          [original,patch(definitions=assets(npc(actor,extra=sub(b"VMAD",b"Script"))))],[])
    check("deleted faction overrides earlier definition",
          [original,patch(definitions=group(b"FACT",0,rec(b"FACT",faction,flags=32)))],[])
    check("malformed override cannot revive older NPC",
          [original,patch(definitions=assets(rec(b"NPC_",actor,b"bad")))],[])
    check("partial index disables inferred actors",
          [original,("Broken.esp",0x41000000,plugin([],["Missing.esm"]))],[],skipped=1)
    check("ESL owns new NPC in master world",
          [original,patch([placed(ref,0x01000911),placed(ref+1,0x01000911)],assets(npc(0x01000911,ai=1)))],
          [(ESL|other,prefix|faction,4,True)])
    potential=[placed(ref)]
    for n,tag in enumerate((b"XESP",b"XOWN",b"VMAD",b"EDID",b"XLKR",b"XEZN",b"XRGB",b"XLCM")):
        potential.append(placed(ref+1+n,extra=sub(tag,u32(4))))
    for n,flags in enumerate((32,0x200,0x800,0xC00,0x1000)):
        potential.append(placed(ref+20+n,flags=flags))
    check("gated, named, linked, unsafe and initially dead placements",[source(potential)],[])
    for tag,target in ((b"ALFR",ref),(b"ALUA",actor),(b"ALCO",actor)):
        check("explicit quest alias "+tag.decode(),[source(ordinary,assets(npc(actor),
              quests=rec(b"QUST",0x980,sub(tag,u32(target)))))],[])
    persistent=[placed(ref+i,flags=0x400) for i in range(3)]
    check("two persistent refs are insufficient",[source(persistent[:2])],[])
    check("three independent persistent samples",[source(persistent)],good)
    bad=[dict(flags=flags) for flags in (0,2,4,32,0x808,0x20000008,0x80000008)]
    bad+=[dict(label="MQ01Hunter"),dict(label="HunterBoss"),dict(label="CampCheckpoint"),
          dict(extra=sub(b"VMAD",b"script")),dict(ai=0),dict(ai=3),dict(tpl=0x950,mask=22)]
    for i in range(len(bad)):bad[i]["key"]=0xb00+i
    placements=[placed(ref+i*2+j,item["key"]) for i,item in enumerate(bad) for j in (0,1)]
    check("nonrespawning, unsafe flags, quest names, missing templates and AI",
          [source(placements,assets(b"".join(npc(**item) for item in bad)))],[])
    roots=[placed(ref+i,wrapper) for i in range(2)]
    nested=leveled(table,[(6,0x932),(4,other),(3,table)])+leveled(0x932,[(1,actor),(13,actor)])
    bases=npc(actor)+npc(other,flags=40)+npc(wrapper,tpl=table,mask=22,flags=0)
    check("nested leveled lists, cycles, excluded unique branch, and minimum level",
          [source(roots,assets(bases,nested))],[(prefix|actor,prefix|faction,6,False)])
    check("per-field template redirect and wrapper faction override",
          [source(roots,assets(npc(actor)+npc(wrapper,tpl=table,mask=18),nested))],[])
    check("different per-component sources are not flattened",
          [source(roots,assets(npc(actor)+npc(wrapper,tpl=table,mask=22,extra=sub(b"TPTA",u32(other)+bytes(48))),nested))],[])
    check("chance and conditional entries are not forced",
          [source(roots,assets(bases,leveled(table,[(1,actor)],sub(b"LVLD",b"\x14"))))],[])
    check("winning LVLN deletion clears entire branch",
          [source(roots,assets(bases,nested)),patch(definitions=assets(b"",rec(b"LVLN",table,flags=32)))],[])
passed=[]
with tempfile.TemporaryDirectory(dir=out,prefix="rbtest-") as directory:
    test(Path(directory))
    vehicle_cases(Path(directory))
    local_cases(Path(directory))
(out/"fixtures.json").write_text(json.dumps(passed,indent=2),encoding="utf-8")
print("Passed",len(passed),"generated suites.")
