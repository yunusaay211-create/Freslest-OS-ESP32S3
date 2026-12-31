"""Private, deterministic conversion of a matching user-owned IWAD. No bundled game data."""
import hashlib
import re
import struct
from typing import NamedTuple

LIMIT = 4 * 1024 * 1024
OLD_SIZE = 9717304
OLD_SHA256 = '1fa18da619b869402c3079e6116c26adb35a21e5a389d80cda6f664015bf5ab2'
E1_SHA256 = '31eb554dc3fa5ba04fa675aa2e4c0b58d2a77652a75c066bdd4a656e87b1c01d'
E1_SIZE = 4042224
MAP_PARTS = ('THINGS', 'LINEDEFS', 'SIDEDEFS', 'VERTEXES', 'SEGS', 'SSECTORS',
             'NODES', 'SECTORS', 'REJECT', 'BLOCKMAP')
SOUND_OTHER = {'CACSIT','CYBSIT','SPISIT','SKLATK','CACDTH','SKLDTH','CYBDTH','SPIDTH','HOOF','METAL'}
SPRITES_OTHER = {'CYBR', 'SPID', 'HEAD', 'SKUL'}
MUSIC = {f'D_E1M{i}' for i in range(1,10)} | {'D_INTER','D_INTRO','D_VICTOR','D_INTROA'}


class Lump(NamedTuple):
    raw: bytes
    data: bytes
    offset: int

    @property
    def name(self):
        return self.raw.rstrip(b'\0').decode('ascii').upper()


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def directory(data):
    require(12 <= len(data) <= 16*1024*1024, 'Invalid IWAD size')
    magic, count, start = struct.unpack_from('<4sII', data)
    require(magic == b'IWAD' and 0 < count <= 8192 and 12 <= start <= len(data) - count*16,
            'Invalid IWAD directory')
    rows = []
    for pos, size, name in struct.iter_unpack('<II8s', data[start:start+16*count]):
        require(pos + size <= len(data) and (not size or 12 <= pos <= start-size),
                'Invalid IWAD data range')
        rows.append(Lump(name, data[pos:pos+size], pos))
    return rows


def encode(rows):
    image = bytearray(12)
    table = bytearray()
    stored = {}
    for raw, data, _ in rows:
        # Keep distinct DFPlayer identities even if a future score has repeated bytes.
        offset = stored.get(data) if not raw.startswith(b'D_') else None
        if offset is None:
            image.extend(bytes(-len(image) % 4))
            offset = len(image)
            image.extend(data)
            stored[data] = offset
        table.extend(struct.pack('<II8s', offset, len(data), raw))
    image.extend(bytes(-len(image) % 4))
    struct.pack_into('<4sII', image, 0, b'IWAD', len(rows), len(image))
    return bytes(image + table)


def legacy_image(original):
    """Same identity records as the old DFPlayer packer. No soundtrack is embedded."""
    rows = directory(original)
    require(len(rows) == 2194, 'Unsupported IWAD edition')
    for i, row in enumerate(rows):
        if row.raw.startswith(b'D_') and row.data.startswith(b'MUS\x1a'):
            token = struct.pack('<4s6H', b'MUS\x1a', 1, 16, 0, 0, 0, 0) + b'\x60' + row.raw + struct.pack('<I',i)
            rows[i] = row._replace(data=token)
    return encode(rows)


def texture_refs(block):
    require(len(block) >= 4, 'Missing texture count')
    count, = struct.unpack_from('<I',block)
    require(0 < count <= (len(block)-4)//4, 'Invalid texture count')
    refs = {}
    for (pos,) in struct.iter_unpack('<I',block[4:4+4*count]):
        require(4+4*count <= pos <= len(block)-22, 'Invalid texture offset')
        name = block[pos:pos+8].rstrip(b'\0').decode('ascii').upper()
        n, = struct.unpack_from('<H',block,pos+20)
        require(n and pos+22+n*10 <= len(block), 'Invalid patch references')
        refs[name] = [struct.unpack_from('<H',block,pos+26+j*10)[0] for j in range(n)]
    return refs


def compact(data):
    """Return a checked image and a removal inventory containing no game assets."""
    if digest(data) == E1_SHA256:
        return data, []
    if digest(data) != OLD_SHA256:
        data = legacy_image(data)
    # P1/F1 boundaries, indexed texture references and enemy sets are specific to
    # this edition. Never infer a safe reduction from names in an arbitrary mod.
    require(digest(data) == OLD_SHA256, 'Unsupported WAD. Use the original matching Freslest v2 flash WAD.')
    rows = directory(data)
    last = {row.name:i for i,row in enumerate(rows)}
    refs = texture_refs(rows[last['TEXTURE1']].data)
    indices = set().union(*refs.values())
    require(indices == set(range(163)), 'Unexpected TEXTURE1 patch indices')
    omit = {}
    for name,i in last.items():
        if re.fullmatch('E[23]M[1-9]',name):
            require(tuple(r.name for r in rows[i+1:i+11]) == MAP_PARTS, 'Incomplete map '+name)
            for k in range(i,i+11):
                omit[k] = name
    for ns in ('P2','F2'):
        for i in range(last[ns+'_START'],last[ns+'_END']+1):
            omit[i] = ns
    keep, removed = [], []
    for i,row in enumerate(rows):
        name = row.name
        reason = omit.get(i)
        if name in ('DEMO2','DEMO3','TEXTURE2','VICTORY2','PFUB1','PFUB2'):
            reason = 'E2/E3'
        elif re.fullmatch(r'END[0-6]|M_EPI[23]|WIMAP[12]|WIA[12]\d{4}|WILV[12]\d',name):
            reason = 'E2/E3 UI'
        elif last['S_START'] < i < last['S_END'] and name[:4] in SPRITES_OTHER:
            reason = 'E2/E3 sprites'
        elif name[:2] in ('DS','DP') and name[2:] in SOUND_OTHER:
            reason = 'E2/E3 SFX'
        elif name.startswith('D_') and name not in MUSIC:
            reason = 'E2/E3 DFPlayer'
        elif name.startswith(('D_','DS','DP')) and last[name] != i:
            # PrBoom searches backwards. Retain the last definition, including
            # its original DFPlayer identity bytes. Never fold map-local names.
            reason = 'Earlier audio entry'
        if reason:
            removed.append((i,name,len(row.data),reason))
            continue
        if name == 'PNAMES':
            row = row._replace(data=struct.pack('<I',len(indices))+row.data[4:4+8*len(indices)])
        keep.append(row)
    result = encode(keep)
    require(len(result) <= LIMIT, 'Episode 1 exceeds the WAD partition')
    require([(r.raw,r.data) for r in directory(result)] == [(r.raw,r.data) for r in keep],
            'IWAD round trip failed')
    require(len(result) == E1_SIZE and digest(result) == E1_SHA256, 'Unexpected Episode 1 image')
    return result,removed


def read_owned(path):
    with path.open('rb') as f:
        data = f.read(16*1024*1024+1)
    return compact(data)[0]
