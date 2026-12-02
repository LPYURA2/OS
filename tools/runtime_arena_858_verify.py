"""S858 bounded EFI arena plus actual existing runtime entry and frame."""
import re
from pathlib import Path
from runtime_entry_858_verify import verify as prior, POLICY as RUNTIME
POLICY=b'STYLEOS S858 ARENA-POLICY bounded-efi=yes runtime-services=yes frame=yes reclaim=no irq=no dma-grant=no production-cr3=deny'
ARENA_POLICY=b'STYLEOS S844 POLICY bounded-efi-arena=yes candidate-grants=no reclaim=no dma-grants=no production-cr3=deny'

def owned_capacity():
    # Trusted checked-out policy, not the UART's self-reported capacity.
    root=Path(__file__).resolve().parents[1]/'include/styleos'
    header=(root/'native_extent_policy.h').read_text()
    arena=(root/'physical_arena_844.h').read_text()
    def number(source,name):
        matches=re.findall(r'^#define '+name+r' ([0-9]+)u$',source,re.M)
        if len(matches)!=1:raise ValueError('invalid capacity policy: '+name)
        return int(matches[0])
    slots=number(arena,'S844_NATIVE_SLOTS')
    pages=slots*sum(number(header,'STYLEOS_NATIVE_'+kind+'_PAGES') for kind in ('CODE','DATA','STACK'))
    if slots!=32 or not 96<=pages<=32768:raise ValueError('invalid owned arena budget')
    return slots,pages

def verify(raw,rc,rva,reference,*,cold=False,host_quit=False,capacity=16,clean_boot=False):
    if capacity!=16 and not (cold and capacity==owned_capacity()[1]):return False,'unsupported arena capacity'
    try:
        lines=raw.splitlines()
        final=[x for x in lines if x.startswith(b'STYLEOS S858 ARENA')]
        if len(final)!=2 or final[-1]!=POLICY:raise ValueError('arena final records')
        ok,obs=prior(b'\n'.join(x for x in lines if not x.startswith(b'STYLEOS S858 ARENA'))+b'\n',rc,rva,reference,host_quit=host_quit,clean_boot=clean_boot)
        if not ok:raise ValueError(obs)
        rec=[x for x in lines if x.startswith(b'STYLEOS S844 ')]
        if len(rec)!=(2 if cold else 4) or (not cold and rec[-1]!=ARENA_POLICY):raise ValueError('S844 records')
        def parse(row,tag,keys):
            m=re.fullmatch(tag+b' '+b' '.join(k.encode()+b'=0x([0-9a-f]{16})' for k in keys),row)
            if not m:raise ValueError('schema '+str(tag))
            return tuple(int(v,16) for v in m.groups())
        a,pages=parse(rec[0],b'STYLEOS S844 RESERVE',('base','pages'))
        base,end,lo,hi,typ,attr=parse(rec[1],b'STYLEOS S844 ADMIT',('base','end','desc-start','desc-end','type','attr'))
        if not (pages==capacity and base==a and end==base+capacity*4096 and 0x100000<=lo<=base<end<=hi<=2**64-1 and end<=0x08000000 and not ((base|lo|hi)&4095) and typ==2 and attr&8 and not attr>>63):raise ValueError('EFI receipt')
        def ranges(tag):
            out=[]
            for line in lines:
                if line.startswith(('STYLEOS MEMMAP '+tag+' ').encode()):
                    l,h=(int(v,16) for v in line.split()[-2:]);
                    if not 0<=l<h<=2**64:raise ValueError('invalid memory range')
                    out.append((l,h))
            return out
        if not any(l<=base<end<=h for l,h in ranges('RESERVED')):raise ValueError('not reserved')
        for tag in ('IMAGE','STACK','HANDOFF','SOURCE','RAM','CANDIDATE'):
            spans=ranges(tag)
            if not spans or any(l<end and base<h for l,h in spans):raise ValueError('overlap/missing '+tag)
        root=obs['active']['root']
        if not cold and parse(rec[2],b'STYLEOS S844 LIVE',('root','a','b','reuse','gen-a','gen-b','gen-reuse','used','zero','refusals'))!=(root,base,base+16384,base,1,2,3,0,1,4):raise ValueError('lease lifecycle')
        if parse(final[0],b'STYLEOS S858 ARENA',('root','base','pages','used','next','zero'))!=(root,base,capacity,0,1 if cold else 4,1):raise ValueError('final arena')
        def index(tag):return next(i for i,x in enumerate(lines) if x.startswith(tag))
        phase=[lines.index(rec[0]),lines.index(b'STYLEOS x86_64 ExitBootServices OK'),lines.index(rec[1]),index(b'STYLEOS S842 READY '),index(b'STYLEOS S851 POLICY ')]
        if not cold:phase.extend((lines.index(rec[2]),lines.index(ARENA_POLICY)))
        phase.extend((index(b'STYLEOS S858 RUNTIME '),lines.index(RUNTIME),lines.index(final[0]),lines.index(POLICY)))
        if not all(a<b for a,b in zip(phase,phase[1:])):raise ValueError('phase order')
        obs['arena']={'base':base,'end':end,'pages':capacity,'used':0,'next':1 if cold else 4,'scrubbed':True,'root':root,'production_grant':False};return True,obs
    except (ValueError,TypeError,KeyError,IndexError,StopIteration) as exc:return False,str(exc)
