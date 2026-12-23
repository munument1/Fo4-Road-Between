"""Validate the playable template and CommonLib binding locations without running Fallout."""
from argparse import ArgumentParser
from pathlib import Path
import json
import re
import struct

import pefile
import audit_encounters as records

ROOT = Path(__file__).resolve().parents[1]
TYPES = {('PERK','Locksmith01'),('KYWD','PlayerKeyword'),('WEAP','TireIron'),('ARMO','Armor_Gasmask'),
         ('AVIF','Health'),('AVIF','ActionPoints')}
BINDINGS = (('Actor','GetPerkRank'),('ActorEquipManager','Singleton'),('ActorEquipManager','EquipObject'),
            ('BGSInventoryItem','GetInstanceData'),('BGSObjectInstance','ctor'),('ActorValue','Singleton'),
            ('ProcessLists','Singleton'),('TESObjectREFR','GetInventoryObjectCount'),('BSReadWriteLock','lock_read'))

def check_records():
    doc=json.loads((ROOT/'tools/FieldTrial.json').read_bytes())
    row=doc['stories'][0]
    action=row['actions'][0]
    def local(name):
        plugin,value=name.split('|')
        if plugin!='Fallout4.esm':raise ValueError('The field trial should be playable with the base game')
        return int(value,16)
    expected={local(row['requiresPerks'][0]):('PERK','Locksmith01'),
              local(row['requiresKeywords'][0]):('KYWD','PlayerKeyword'),
              local(action['win']['equip']['form']):('WEAP','TireIron'),
              local(action['lose']['equip']['form']):('ARMO','Armor_Gasmask'),
              0x2d4:('AVIF','Health'),0x2d5:('AVIF','ActionPoints')}
    records.require(set(expected.values())==TYPES,'Duplicate reference')
    found={}
    player=set()
    orig=records.TAGS
    records.TAGS={k.encode() for k,v in TYPES}|{b'NPC_'}
    try:
        with records.MASTER.open('rb') as f,records.mmap.mmap(f.fileno(),0,access=records.mmap.ACCESS_READ) as db:
            for form,tag,data in records.records(db):
                if form==7:
                    player.update(x for x, in struct.iter_unpack('<I',dict(records.fields(data))[b'KWDA']))
                if form in expected:
                    name=dict(records.fields(data))[b'EDID'].rstrip(b'\0').decode('ascii')
                    found[form]=tag.decode(),name
    finally:
        records.TAGS=orig
    records.require(found==expected and local(row['requiresKeywords'][0]) in player,'Mismatch with Fallout4.esm')
    print('PASS FieldTrial PERK, KYWD on Player, WEAP, ARMO, Health and ActionPoints in Fallout4.esm')

def check_bindings(game,lib):
    slot={'version-1-10-163-0.bin':0,'version-1-11-240-0.bin':2}[lib.name.lower()]
    raw=lib.read_bytes()
    count,=struct.unpack_from('<Q',raw)
    records.require(8+count*16==len(raw),'Address library length')
    index=dict(struct.iter_unpack('<QQ',memoryview(raw)[8:]))
    definitions=(ROOT/'vendor/commonlibf4/include/RE/IDs.h').read_text(encoding='utf-8')
    with pefile.PE(str(game),fast_load=True) as pe:
        pe.parse_data_directories(directories=[2])
        version=pe.VS_FIXEDFILEINFO[0]
        got=(version.FileVersionMS>>16,version.FileVersionMS&65535,
             version.FileVersionLS>>16,version.FileVersionLS&65535)
        records.require(lib.name.lower()=='version-'+'-'.join(map(str,got))+'.bin','Wrong EXE and address library pair')
        for owner,member in BINDINGS:
            body=definitions.split('namespace '+owner+'\n',1)[1].split('\n\t}',1)[0]
            match=re.search(r'VariantID\s+'+member+r'\s*\{([^}]+)',body)
            values=[int(i.strip()) for i in match[1].split(',')]
            key=values[min(slot,len(values)-1)]
            rva=index[key]
            section=pe.get_section_by_rva(rva)
            data=owner in ('ActorEquipManager','ProcessLists') and member=='Singleton'
            records.require(rva and section and ((section.Characteristics & 0x80000000) if data else
                            (section.Characteristics & 0x20000000)),owner+'::'+member+' location')
            print(owner+'::'+member,key,'data' if data else 'code',hex(rva))
    print('PASS',lib.name,len(BINDINGS),'CommonLib address bindings. No native calls executed.')

if __name__=='__main__':
    parser=ArgumentParser(description=__doc__)
    parser.add_argument('game',type=Path)
    parser.add_argument('library',type=Path)
    parser.add_argument('--records',action='store_true')
    args=parser.parse_args()
    check_bindings(args.game,args.library)
    if args.records:check_records()
