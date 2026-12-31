"""Audit the user's v2 WAD against the private compact image. Only metadata is exported."""
import argparse
from collections import Counter
import json
from pathlib import Path
import re
import struct
import sys

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'installer'))
from episode1 import (compact, digest, directory, E1_SIZE, E1_SHA256, LIMIT, MAP_PARTS,
                      MUSIC, OLD_SHA256, texture_refs, require)


def label(raw):
    return raw.rstrip(b'\0').decode('ascii').upper()


def inspect(old):
    require(digest(old)==OLD_SHA256,'Use the matching v2 flash image')
    image,removed=compact(old)
    require(len(image)==E1_SIZE<=LIMIT and digest(image)==E1_SHA256,'Image verification')
    require(compact(image)==(image,[]),'Repeated conversion changed the image')
    before,after=directory(old),directory(image)
    lookup={r.name:r for r in after}
    original={r.name:r for r in before}
    old_by_name={r.name:i for i,r in enumerate(before)}
    at={r.name:i for i,r in enumerate(after)}
    require({k for k in at if re.fullmatch('E.M.|MAP..',k)}=={f'E1M{i}' for i in range(1,10)},'Episode bounds')
    require(all(r.offset%4==0 and r.offset+len(r.data)<=len(image)-len(after)*16 for r in after),'Range/alignment')
    require(sum(len(r.data)>0 for r in after)>1000,'Truncated directory')
    textures=texture_refs(lookup['TEXTURE1'].data)
    pnames=lookup['PNAMES'].data
    count,=struct.unpack_from('<I',pnames)
    names=[label(raw) for (raw,) in struct.iter_unpack('<8s',pnames[4:])]
    require(count==len(names)==163 and len(textures)==125,'Texture table')
    patches={r.name for r in after[at['P_START']+1:at['P_END']]}
    flats={r.name for r in after[at['F_START']+1:at['F_END']] if len(r.data)==4096}
    sprites={r.name[:4] for r in after[at['S_START']+1:at['S_END']]}
    for texture,indices in textures.items():
        require(all(0<=idx<count and names[idx] in patches for idx in indices),texture)
        if texture.startswith('SW1'):
            require('SW2'+texture[3:] in textures,'Switch partner '+texture)
    for group in (['NUKAGE1','NUKAGE2','NUKAGE3'],['SLADRIP1','SLADRIP2','SLADRIP3']):
        seq=list(textures) if group[0] in textures else list(at)
        pos=seq.index(group[0])
        require(seq[pos:pos+len(group)]==group,'Animation order')
    require({'SKY1'}<=set(textures) and {'F_SKY1','FLOOR4_8','FLOOR7_2'}<=flats,'Sky, finale or border')
    require({'PLAY','POSS','SPOS','SARG','TROO','BOSS','BAL1','BAL7','BLUD','TFOG','IFOG','BEXP',
             'PUNG','PISG','SHTG','CHGG','SAWG','MISG','MISL','PLSG','BFGG'}<=sprites,'Weapon/sprite set')
    required={'PLAYPAL','COLORMAP','TITLEPIC','CREDIT','HELP1','HELP2','DEMO1','M_EPISOD','M_EPI1',
              'STBAR','WIMAP0','WISPLAT','WIURH0','WIURH1','WIF','WIENTER','DSPISTOL','DSSHOTGN',
              'DSPUNCH','DSRLAUNC','DSSAWUP','DSBRSSIT','DSBRSDTH','DSSWTCHN','DSDOROPN','DSDORCLS'}
    required.update(f'WILV0{i}' for i in range(9))
    required.update(f'WIA0{i:02}{j:02}' for i in range(10) for j in range(3))
    require(required<=set(lookup),f'Missing UI/PCM {required-set(lookup)}')
    require(lookup['DEMO1'].data[2]==1 and 'DEMO2' not in at and 'DEMO3' not in at,'Demo selection')
    require({t for t in lookup if t.startswith('D_')}==MUSIC,'Music identities')
    require(len(set(lookup[n].offset for n in MUSIC))==len(MUSIC),'DFPlayer token alias')
    for s,r in lookup.items():
        if s.startswith('DS'):
            fmt,hz,n=struct.unpack_from('<HHI',r.data)
            require(fmt==3 and hz>0 and 0<n<=len(r.data)-8,'PCM '+s)
        if s not in MAP_PARTS and s!='PNAMES':
            require(original[s].data==r.data,'Modified data '+s)
    # Derive the spawned sprite for every Thing from this engine's own state table.
    info=(ROOT/'Doom/components/prboom/info.c').read_text()
    states={st:sp for sp,st in re.findall(r'\{SPR_(\w+),.*?//\s*(S_\w+)',info)}
    objects={int(k):states.get(v) for k,v in re.findall(r'\n\s*(\d+),\s*//\s*doomednum\s+(\w+),',info)}
    levels=[]
    for number in range(1,10):
        name=f'E1M{number}'
        i,j=old_by_name[name],at[name]
        rows=after[j+1:j+11]
        require(tuple(r.name for r in rows)==MAP_PARTS,name+' directory')
        require(all(x.data==y.data for x,y in zip(before[i:i+11],after[j:j+11])),name+' original map data')
        def records(n,fmt):
            return list(struct.iter_unpack('<'+fmt,rows[n].data))
        things=records(0,'hhhhh')
        lines=records(1,'7H')
        sides=records(2,'hh8s8s8sH')
        vertices=records(3,'hh')
        segs=records(4,'6H')
        subsectors=records(5,'HH')
        nodes=records(6,'14H')
        sectors=records(7,'hh8s8shhh')
        require(all(max(l[0],l[1])<len(vertices) and all(t==65535 or t<len(sides) for t in l[5:]) for l in lines),name+' lines')
        require(all(s[5]<len(sectors) for s in sides),name+' sides')
        require(all(max(a,b)<len(vertices) and idx<len(lines) for a,b,_,idx,_,_ in segs),name+' segs')
        require(all(num+first<=len(segs) for num,first in subsectors),name+' subsectors')
        require(all((k&32767)<(len(subsectors) if k&32768 else len(nodes)) for z in nodes for k in z[12:]),name+' BSP')
        require(len(rows[8].data)*8>=len(sectors)**2,name+' REJECT')
        cells=records(9,'H')
        ncell=cells[2][0]*cells[3][0]
        require(ncell>0 and len(cells)>=4+ncell and all(o[0]<len(cells) for o in cells[4:4+ncell]),name+' BLOCKMAP')
        walls={label(v) for t in sides for v in t[2:5]}-{'-'}
        floors={label(v) for f in sectors for v in f[2:4]}
        require(not walls-set(textures) and floors<=flats,name+' walls or flats')
        types={t[3] for t in things}
        # Player starts, deathmatch starts and invisible teleport destinations are special.
        actors=types-{1,2,3,4,11,14}
        require(all(objects.get(t) in sprites for t in actors),name+' Thing sprites '+str(actors-set(objects)))
        exits={l[3] for l in lines}&{11,51,52,124}
        require((51 in exits)==(number==3),name+' secret switch')
        if number==8:
            require(any(s[5]==11 for s in sectors) and sum(t[3]==3003 for t in things)==2,name+' finale')
        else:
            require(11 in exits or 52 in exits,name+' normal exit')
        levels.append(dict(name=name,things=len(things),walls=sorted(walls),flats=sorted(floors),
                           sprites=sorted({objects[t] for t in actors}),sectors=len(sectors),lines=len(lines),
                           bytes=sum(len(r.data) for r in rows),exits=sorted(exits)))
    for damaged in (old[:15],old[:-1],image[:100],image[:-1],b'PWAD'+image[4:],image[:60]+b'BAD'+image[63:]):
        try:compact(damaged)
        except ValueError:pass
        else:raise AssertionError('Invalid data accepted')
    return dict(old_size=len(old),new_size=len(image),old_count=len(before),new_count=len(after),
                sha256=digest(image),levels=levels,removed=removed,groups=dict(Counter(v[3] for v in removed)),
                switches=sum(s.startswith('SW1') for s in textures),textures=sorted(textures),
                music=sorted(MUSIC),sfx=sorted(s for s in at if s.startswith('DS')),
                sprites=sorted(sprites),flats=sorted(flats),retained=[(r.name,len(r.data),r.offset) for r in after])


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source',type=Path)
    parser.add_argument('--json',type=Path)
    args=parser.parse_args()
    result=inspect(args.source.read_bytes())
    for item in result['levels']:
        print('PASS',item['name'],item['things'],'things',len(item['walls']),'walls',len(item['flats']),'flats')
    print('PASS Episode 1 directory, geometry, sounds, DFPlayer, palettes, textures, animation, switches, exits and malformed inputs')
    if args.json:
        args.json.write_text(json.dumps(result,indent=2)+'\n')
