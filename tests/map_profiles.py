"""Reproduce drawing fingerprints from three local reference DLLs. Does not load or patch them."""
import argparse
from pathlib import Path
import hashlib
import subprocess
import struct
import tempfile
import capstone as cs
import pefile

# name, SHA-256, canvas, length, route call, checked world helper calls, size lookup
REFS = (
    ("220", "4ef1703a8a33b58d478bf696a4356266d339e0261fc699b04b40e8637ef98424",
     0x175510,7640,0x175c21,0x1758f4,0x1759f5,0x1730d0),
    ("300", "5b4dcd8a48f21e1134bf3de477ac2d35e0d141e8464ebbfc196904ddf2855841",
     0x17bbc0,8411,0x17c2d6,0x17bfa1,0x17c0a2,0x179800),
    ("310", "4fbc3a064e8d9ca78b0b594d4dc085bc10351dbb52f13122d167e151ad017044",
     0x1802e0,8411,0x1809f6,0x1806c1,0x1807c2,0x17df20),
)

def fingerprint(image, start, size):
    # Mask only relative external addresses. Keep object members, stack,
    # control flow inside each body, registers and other constants exact.
    md = cs.Cs(cs.CS_ARCH_X86, cs.CS_MODE_64)
    md.detail = True
    body = bytearray(image[start:start+size])
    skips = []
    consumed = 0
    for ins in md.disasm(bytes(body),start):
        consumed += ins.size
        for op in ins.operands:
            if op.type == cs.x86.X86_OP_MEM and op.mem.base == cs.x86.X86_REG_RIP:
                assert ins.disp_size == 4
                skips.append(ins.address-start+ins.disp_offset)
            if (op.type == cs.x86.X86_OP_IMM and
                (ins.group(cs.CS_GRP_CALL) or ins.group(cs.CS_GRP_JUMP)) and
                not start <= op.imm < start+size):
                assert ins.imm_size == 4
                skips.append(ins.address-start+ins.imm_offset)
    assert size == consumed
    for k in skips:
        body[k:k+4] = b'\0'*4
    return size, skips, hashlib.sha256(body).hexdigest()

def collect(path, ref, profiles, tester):
    tag, sha, canvas, size, call, bounds, editor, dimensions = ref
    if hashlib.sha256(path.read_bytes()).hexdigest() != sha:
        raise ValueError("Provide original reviewed Map " + tag + " for profile generation")
    with pefile.PE(str(path),fast_load=True) as pe:
        image = pe.get_memory_mapped_image()
        text = next(s for s in pe.sections if s.Name.rstrip(b'\0') == b'.text')
        table = pe.OPTIONAL_HEADER.DATA_DIRECTORY[3]
        def target(rva,opcode=0xe8):
            assert image[rva] == opcode
            return rva + 5 + struct.unpack_from('<i',image,rva+1)[0]
        draw = target(call)
        project = target(draw+0x157)
        assert project == target(draw+0x1a1)
        camera = target(project+0x11,0xe9)
        for name,offset,length in (('canvas'+tag,canvas,size),('routes',draw,0x34d),
                                  ('projection',project,50),('camera',camera,0x1c5),
                                  ('bounds',target(bounds),756), ('editor',target(editor),1776),
                                  ('dimensions',dimensions,173)):
            # 3.1 moved UiState::world, which the route pass reads.
            if name in ('dimensions','bounds','editor') or (name == 'routes' and tag == '310'):
                name += tag
            sig = fingerprint(image,offset,length)
            if name in profiles and profiles[name] != sig:
                raise ValueError('Different code for '+name)
            profiles[name] = sig
        print('Fusion Map', tag, 'reviewed interfaces', hex(call),hex(draw),hex(project),flush=True)
        if tester:
            with tempfile.TemporaryDirectory() as temp:
                data = Path(temp)/'sections.bin'
                start = text.VirtualAddress
                data.write_bytes(struct.pack('<6I',start,text.Misc_VirtualSize,call,draw,project,canvas)
                                 +image[start:start+text.Misc_VirtualSize]
                                 +image[table.VirtualAddress:table.VirtualAddress+table.Size])
                subprocess.run([str(tester.resolve()),str(data)],check=True)

def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('map220',type=Path)
    parser.add_argument('map300',type=Path)
    parser.add_argument('map310',type=Path)
    parser.add_argument('--tester',type=Path)
    parser.add_argument('--write',action='store_true')
    args = parser.parse_args()
    profiles = {}
    for path,ref in zip([args.map220,args.map300,args.map310],REFS):
        collect(path,ref,profiles,args.tester)
    out = ['// Generated from reviewed builds by tests/map_profiles.py. No game code included.']
    for name,(size,skips,digest) in profiles.items():
        out.append('constexpr std::uint16_t '+name+'Relative[]={')
        for i in range(0,len(skips),14):
            out.append('    '+','.join(map(str,skips[i:i+14]))+',')
        out.extend(['};', 'constexpr Body '+name+'{'+str(size)+','+name+'Relative,digest("'+digest+'")};'])
    header = Path(__file__).resolve().parents[1]/'src/MapProfiles.h'
    content = '\n'.join(out)+'\n'
    if args.write:
        header.write_text(content,encoding='utf8',newline='\n')
    if header.read_text(encoding='utf8') != content:
        raise RuntimeError('Reviewed profiles differ')
    print('PASS three complete sets of seven layout checks')

if __name__ == '__main__':
    main()
