#!/usr/bin/env python3
"""Canonical StyleOS .tea v1 ZIP packer/verifier. Not a guest executable loader."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import zipfile

ARCH_MACHINE={'x86_64':62,'aarch64':183}
APP_ID=re.compile(r'[a-z][a-z0-9_]*(\.[a-z][a-z0-9_]*){1,7}\Z')
VERSION=re.compile(r'(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\Z')
MAX_ELF=zipfile.ZIP64_LIMIT  # stdlib ZIP32 writer boundary, not a 16 MiB quota
MAX_MANIFEST=4096

class TeaError(ValueError): pass

def validate_elf(blob,arch):
    if len(blob)<64 or blob[:4]!=b'\x7fELF' or blob[4:6]!=b'\x02\x01':
        raise TeaError('payload must be little-endian ELF64')
    typ,machine=struct.unpack_from('<HH',blob,16)
    if typ not in (2,3) or machine!=ARCH_MACHINE[arch]:
        raise TeaError('ELF architecture/type mismatch')
    entry,phoff=struct.unpack_from('<QQ',blob,24)
    phentsize,phnum=struct.unpack_from('<HH',blob,54)
    if phentsize!=56 or not (1<=phnum<=64) or phoff>len(blob) or phnum*phentsize>len(blob)-phoff:
        raise TeaError('invalid program header table')
    can_execute=False
    for i in range(phnum):
        typ,flags,off,vaddr,_,filesz,memsz,_=struct.unpack_from('<IIQQQQQQ',blob,phoff+i*56)
        if typ!=1:continue
        if flags&3==3:raise TeaError('RWX segment forbidden')
        if filesz>memsz or off>len(blob) or filesz>len(blob)-off or vaddr+memsz>2**64:
            raise TeaError('invalid load segment')
        if flags&1 and vaddr<=entry<vaddr+memsz:can_execute=True
    if not can_execute:raise TeaError('entry outside executable segment')
    if blob[7]==255:validate_vm2(blob,arch)

def validate_vm2(blob,arch):
    """Match the installed VM2 loader's static geometry contract."""
    if arch!='x86_64' or len(blob)<176 or blob[7:9]!=b'\xff\x02':
        raise TeaError('VM2 requires marked x86-64 ELF64')
    typ,machine,version,entry,phoff=struct.unpack_from('<HHIQQ',blob,16)
    ehsize,phsize,count=struct.unpack_from('<HHH',blob,52)
    if (typ,machine,version,ehsize,phsize)!=(2,62,1,64,56) or blob[6]!=1 or count not in (2,3) or phoff<64 or phoff+56*count>len(blob):
        raise TeaError('invalid VM2 ELF header')
    page=4096;limit=1<<47;maxpages=(1<<32)-1
    rounded=lambda n:(n+page-1)//page*page
    regions=[];last=phoff+56*count
    for i,rights in enumerate((5,6)):
        kind,flags,off,va,_,files,mem,align=struct.unpack_from('<IIQQQQQQ',blob,phoff+56*i)
        if (kind,flags,align)!=(1,rights,page) or off<last or off%page or off+files>len(blob) or not 0<mem<=maxpages*page or files>mem:
            raise TeaError('invalid VM2 load segment')
        if i==0 and not (files and va<=entry<va+files):
            raise TeaError('VM2 entry outside file-backed RX')
        regions.append((va,rounded(mem)));last=off+files
    stack=16*page
    if count==3:
        kind,flags,off,va,pa,files,mem,align=struct.unpack_from('<IIQQQQQQ',blob,phoff+112)
        if (kind,flags,off,va,pa,files,align)!=(0x6474e551,6,0,0,0,0,page) or not 0<mem<=maxpages*page:
            raise TeaError('invalid VM2 stack request')
        stack=rounded(mem)
    regions.append((limit-page-stack,stack))
    if sum(n//page for _,n in regions)>maxpages:
        raise TeaError('VM2 page receipt overflow')
    for i,(va,n) in enumerate(regions):
        if va<2*page or va%page or va+n>limit-page:
            raise TeaError('VM2 noncanonical or unaligned region')
        for b,m in regions[:i]:
            if va-page<b+m+page and b-page<va+n+page:
                raise TeaError('VM2 region/guard overlap')


def validate_manifest(m):
    if not isinstance(m,dict) or set(m)!={'format','schema_version','id','name','version','architecture','entry','sha256','permissions'}:
        raise TeaError('invalid manifest fields')
    arch=m['architecture']
    if m['format']!='styleos.tea' or type(m['schema_version']) is not int or m['schema_version']!=1:
        raise TeaError('unsupported .tea version')
    if not isinstance(arch,str) or arch not in ARCH_MACHINE:raise TeaError('invalid architecture')
    if not isinstance(m['id'],str) or not APP_ID.fullmatch(m['id']):raise TeaError('invalid app id')
    if not isinstance(m['name'],str) or not 1<=len(m['name'])<=64:raise TeaError('invalid name')
    if not isinstance(m['version'],str) or not VERSION.fullmatch(m['version']):raise TeaError('invalid version')
    if m['entry']!=f'bin/{arch}/app.elf':raise TeaError('noncanonical entry path')
    if not isinstance(m['permissions'],list) or m['permissions']!=[]:raise TeaError('ambient permissions denied')
    h=m['sha256']
    if not isinstance(h,str) or len(h)!=64 or any(x not in '0123456789abcdef' for x in h):
        raise TeaError('invalid digest')
    return arch

def inspect(path):
    path = Path(path)
    if path.suffix != '.tea':
        raise TeaError('native format is .tea only')
    # A native package is a canonical, comment-free ZIP. Python's ZipFile
    # normally accepts arbitrary bytes appended after the final directory,
    # which would make archive identity ambiguous for installers/signatures.
    if not 22<=path.stat().st_size<=0xffffffff:
        raise TeaError('outside .tea v1 ZIP32 length')
    with path.open('rb') as raw:
        raw.seek(-22, 2)
        trailer = raw.read(22)
    if trailer[:4] != b'PK\x05\x06' or trailer[-2:] != b'\x00\x00':
        raise TeaError('noncanonical ZIP trailer or appended data')
    with zipfile.ZipFile(path) as z:
        entries=z.infolist()
        if len(entries)!=2 or len({e.filename for e in entries})!=2:
            raise TeaError('exactly two members required')
        for e in entries:
            if e.compress_type!=zipfile.ZIP_STORED or e.flag_bits&1 or e.is_dir() or \
               e.file_size>MAX_ELF or e.compress_size!=e.file_size or \
               (e.external_attr>>16)&0o170000==0o120000:
                raise TeaError('unsafe member')
        if 'manifest.json' not in z.namelist() or z.getinfo('manifest.json').file_size>MAX_MANIFEST:
            raise TeaError('manifest missing or oversized')
        try:m=json.loads(z.read('manifest.json').decode('utf-8'))
        except (ValueError,UnicodeDecodeError) as ex:raise TeaError('invalid JSON') from ex
        arch=validate_manifest(m)
        if set(z.namelist())!={'manifest.json',m['entry']}:
            raise TeaError('unexpected member')
        data=z.read(m['entry'])
        if not data or len(data)>MAX_ELF or hashlib.sha256(data).hexdigest()!=m['sha256']:
            raise TeaError('payload integrity failure')
        validate_elf(data,arch)
        return m

def pack(path,elf,app_id,name,version,arch,vm2=False):
    if Path(path).suffix!='.tea':raise TeaError('output must end .tea')
    data=Path(elf).read_bytes()
    if vm2:
        if len(data)<64 or data[:6]!=b'\x7fELF\x02\x01' or data[7:9] not in (b'\0\0',b'\xff\x02'):
            raise TeaError('VM2 marking requires ELF64 with compatible ABI')
        data=data[:7]+b'\xff\x02'+data[9:]
    if len(data)>MAX_ELF:raise TeaError('ELF too large')
    validate_elf(data,arch)
    m={'format':'styleos.tea','schema_version':1,'id':app_id,'name':name,
       'version':version,'architecture':arch,'entry':f'bin/{arch}/app.elf',
       'sha256':hashlib.sha256(data).hexdigest(),'permissions':[]}
    validate_manifest(m)
    metadata=(json.dumps(m,ensure_ascii=False,sort_keys=True,separators=(',',':'))+'\n').encode()
    if len(metadata)>MAX_MANIFEST:raise TeaError('manifest too large')
    with zipfile.ZipFile(path,'x',allowZip64=False) as z:
        for n,b in [('manifest.json',metadata),(m['entry'],data)]:
            i=zipfile.ZipInfo(n,date_time=(2000,1,1,0,0,0))
            i.compress_type=zipfile.ZIP_STORED
            i.external_attr=0o100644<<16
            z.writestr(i,b)
    return inspect(path)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    sp=p.add_subparsers(dest='cmd',required=True)
    q=sp.add_parser('pack')
    for key in ('out','elf','id','name','version','arch'):
        q.add_argument('--'+key,required=True)
    q.add_argument('--vm2',action='store_true',help='mark and validate independently placed VM2 image')
    s=sp.add_parser('verify');s.add_argument('package')
    a=p.parse_args()
    result=pack(a.out,a.elf,a.id,a.name,a.version,a.arch,a.vm2) if a.cmd=='pack' else inspect(a.package)
    print(json.dumps(result,ensure_ascii=False,indent=2))
