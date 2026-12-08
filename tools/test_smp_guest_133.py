#!/usr/bin/env python3
"""Run actual post-EBS AP bring-up; never uses an installed or host data disk."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import shutil
import socket
import subprocess
import time
from test import firmware_path
from build_smp_133 import irq_site, user_site

PREFIX = b'STYLEOS SMP133 '
ITERATIONS = 4096
COOP_PER_CPU = 3
IRQ_PER_CPU = 3
THREADS_PER_CPU = COOP_PER_CPU + IRQ_PER_CPU
THREAD_ROUNDS = 16
PM_ROUNDS = 32
USER_VA = 0x200000000000
PAGE = 4096


def fields(line, prefix, keys):
    if not line.startswith(prefix):
        raise ValueError('wrong receipt')
    out = {}
    for token in line[len(prefix):].split():
        m = re.fullmatch(rb'([a-z0-9-]+)=0x([0-9a-f]{16})', token)
        if not m or m[1].decode() in out:
            raise ValueError('invalid or duplicate field')
        out[m[1].decode()] = int(m[2], 16)
    if set(out) != set(keys):
        raise ValueError('missing or extra fields')
    return out


def verify(raw, count, site, user):
    lines = [line.rstrip(b'\r') for line in raw.split(b'\n')[:-1] if line.startswith(PREFIX)]
    expected = [PREFIX+b'isolated post-EBS bring-up', PREFIX+b'EBS PASS']
    if len(lines) != 5*count+count*THREADS_PER_CPU+7 or lines[:2] != expected:
        raise ValueError('incomplete or repeated boot/EBS receipts')
    root = fields(lines[2], PREFIX+b'OWNED-ROOT ', ('cr3','cpus','image-base','image-size'))
    if root['cpus'] != count or not root['cr3'] or root['cr3'] % 4096:
        raise ValueError('invalid owned root')
    if (not root['image-base'] or root['image-base']%4096 or root['image-size']!=site['image_size']
            or root['image-base']+root['image-size']>2**47):
        raise ValueError('invalid loaded PE extent')
    cpus = [fields(line, PREFIX+b'CPU ', ('id','bsp','rsp','stack-start','stack-end','cr3','work','pm-rounds')) for line in lines[3:3+count]]
    if len({c['id'] for c in cpus}) != count or sum(c['bsp'] for c in cpus) != 1:
        raise ValueError('invalid CPU identities')
    for c in cpus:
        if (c['bsp'] not in (0,1) or c['id'] >= 255 or c['cr3'] != root['cr3'] or c['work'] != ITERATIONS or c['pm-rounds'] != PM_ROUNDS
                or c['stack-start'] % 4096 or c['stack-end']-c['stack-start'] != 32768
                or not c['stack-start'] <= c['rsp'] < c['stack-end']):
            raise ValueError('invalid CPU context')
    ordered = sorted(cpus, key=lambda c:c['stack-start'])
    if any(a['stack-end']+4096 > b['stack-start'] for a,b in zip(ordered,ordered[1:])):
        raise ValueError('shared stack or missing guard')
    threads = [fields(line, PREFIX+b'THREAD ', ('id','cpu','rsp','stack-start','stack-end','yields','dispatches','result','mode','irq','irq-rip','irq-rsp')) for line in lines[3+count:3+count+count*THREADS_PER_CPU]]
    if len(threads)!=count*THREADS_PER_CPU:
        raise ValueError('thread count')
    tail=3+count+count*THREADS_PER_CPU
    thread_summary=fields(lines[tail],PREFIX+b'THREADS ',('count','total','irq-total','spin-start','spin-end'))
    if (thread_summary['count']!=len(threads) or thread_summary['total']!=len(threads)*THREAD_ROUNDS
            or thread_summary['irq-total']!=count*IRQ_PER_CPU*THREAD_ROUNDS
            or not 0<thread_summary['spin-start']<thread_summary['spin-end']<2**47
            or thread_summary['spin-start']!=root['image-base']+site['spin_begin_rva']
            or thread_summary['spin-end']!=root['image-base']+site['spin_end_rva']):
        raise ValueError('inexact thread/IRQ summary')
    for i,t in enumerate(threads):
        if (t['id']!=i or t['cpu']!=cpus[i//THREADS_PER_CPU]['id'] or t['stack-start']%4096
                or t['stack-end']-t['stack-start']!=32768 or not t['stack-start']<=t['rsp']<t['stack-end']
                or t['yields']!=THREAD_ROUNDS or t['dispatches']!=THREAD_ROUNDS+1
                or t['result']!=0x13300000+i+THREAD_ROUNDS):
            raise ValueError('invalid thread context or completion')
        mode=int(i%THREADS_PER_CPU>=COOP_PER_CPU)
        if t['mode']!=mode or t['irq']!=mode*THREAD_ROUNDS:
            raise ValueError('invalid IRQ count or thread mode')
        if mode:
            if not (thread_summary['spin-start']<=t['irq-rip']<thread_summary['spin-end']
                    and t['stack-start']<=t['irq-rsp']<t['stack-end']):
                raise ValueError('invalid interrupted instruction or stack')
        elif t['irq-rip'] or t['irq-rsp']:
            raise ValueError('IRQ attributed to cooperative thread')
    ordered=sorted(cpus+threads,key=lambda t:t['stack-start'])
    if any(a['stack-end']+4096>b['stack-start'] for a,b in zip(ordered,ordered[1:])):
        raise ValueError('overlapping CPU/thread stack or missing guard')
    memory=fields(lines[tail+1],PREFIX+b'MEMORY ',('rounds','pages','free','arrivals'))
    if memory!={'rounds':PM_ROUNDS*count,'pages':3*count,'free':3*count,'arrivals':4*PM_ROUNDS*count}:
        raise ValueError('inexact shared allocator receipts')
    ucpus=[fields(line,PREFIX+b'UCPU ',('id','gdt','tss','rsp0','fx-mask','fx-switches')) for line in lines[tail+2:tail+2+count]]
    if [c['id'] for c in ucpus]!=[c['id'] for c in cpus] or len({c['gdt'] for c in ucpus})!=count or len({c['tss'] for c in ucpus})!=count:
        raise ValueError('CPU-local TSS/GDT identity')
    for c in ucpus:
        if not c['gdt'] or c['gdt']%8 or c['tss']!=c['gdt']+64 or c['rsp0']%PAGE or c['rsp0']<=32768 or c['fx-switches']!=5 or c['fx-mask']&~0xffff or c['fx-mask']&0x3f80!=0x3f80:
            raise ValueError('TSS extent')
    if len({c['fx-mask'] for c in ucpus})!=1:
        raise ValueError('incompatible CPU FP masks')
    all_stacks=sorted(cpus+threads+[{'stack-start':c['rsp0']-32768,'stack-end':c['rsp0']} for c in ucpus],key=lambda t:t['stack-start'])
    if any(a['stack-end']+PAGE>b['stack-start'] for a,b in zip(all_stacks,all_stacks[1:])):
        raise ValueError('overlapping privileged stacks')
    jobs=[fields(line,PREFIX+b'USER ',('id','cpu','pid','serial','root','vector','error','rip','frame','forbidden','stack','cookie','cr2','cs','ss','flags','pre-serial','pre-cpu','pre-rip','pre-frame','pre-flags','pre-vector','ready-rip','ready-frame','ready-flags','ready-vector','fx-clean','fx-xmm0','fx-xmm15','fx-x87','fx-mxcsr','fx-pre')) for line in lines[tail+2+count:-2-count]]
    if len(jobs)!=2*count or {j['serial'] for j in jobs}!=set(range(count+1,3*count+1)) or {j['pre-serial'] for j in jobs[:count]}!=set(range(1,count+1)) or len({j['pid'] for j in jobs})!=2*count or len({j['root'] for j in jobs})!=2*count:
        raise ValueError('user identity or ticket count')
    if {j['pre-cpu'] for j in jobs[:count]}!={c['id'] for c in ucpus}:
        raise ValueError('initial user timer slices not on every CPU')
    for wave in range(2):
        if {j['cpu'] for j in jobs[wave*count:(wave+1)*count]}!={c['id'] for c in ucpus}:
            raise ValueError('user wave not executed on every CPU')
    for i,j in enumerate(jobs):
        fault=i>=count
        expected_target=jobs[i-count]['stack'] if fault else 0
        cpu=next((c for c in ucpus if c['id']==j['cpu']),None)
        if (j['id']!=i or not j['pid'] or not j['root'] or j['root']%PAGE or j['root']==root['cr3']
                or j['root']!=jobs[0]['root']+i*6*PAGE or j['stack']!=j['root']+5*PAGE
                or j['vector']!=(14 if fault else 128) or j['error']!=(5 if fault else 0)
                or j['rip']!=USER_VA+user['fault_offset' if fault else 'exit_offset']
                or j['forbidden']!=expected_target or j['cr2']!=expected_target or j['cookie']!=0x13310800+i
                or j['cs']!=35 or j['ss']!=43 or not j['flags']&2 or j['flags']&~0x10ad7 or bool(j['flags']&0x200)==fault
                or (not count<j['serial']<=2*count if fault else not 2*count<j['serial']<=3*count)
                or cpu is None or j['frame']!=cpu['rsp0']-56):
            raise ValueError('invalid CPL3 hardware frame or process ownership')
        if (j['fx-clean']!=1 or j['fx-xmm0']!=j['cookie'] or j['fx-xmm15']!=((1<<64)-1)^j['cookie']
                or j['fx-x87']!=1<<63 or j['fx-mxcsr']!=0x3f80 or j['fx-pre']!=(0 if fault else j['cookie'])):
            raise ValueError('invalid legacy FP state or isolation')
        if fault:
            if any(j[k] for k in ('pre-serial','pre-cpu','pre-rip','pre-frame','pre-flags','pre-vector','ready-rip','ready-frame','ready-flags','ready-vector')):
                raise ValueError('unexpected preemption on fault job')
        else:
            old=next((c for c in ucpus if c['id']==j['pre-cpu']),None)
            if (old is None or (count>1 and j['pre-cpu']==j['cpu']) or j['pre-frame']!=old['rsp0']-56 or j['pre-vector']!=224
                    or not USER_VA+user['spin_begin_offset']<=j['pre-rip']<USER_VA+user['spin_end_offset']
                    or j['pre-flags']&0x202!=0x202 or j['pre-flags']&~0x10ad7
                    or j['ready-rip']!=USER_VA+user['ready_offset'] or j['ready-frame']!=j['pre-frame']
                    or j['ready-vector']!=129 or j['ready-flags']&0x202!=2 or j['ready-flags']&~0x10ad7):
                raise ValueError('invalid user timer interrupt evidence')
    reused=[fields(line,PREFIX+b'REUSE ',('id','old-pid','pid','cpu','serial','root','stack','old-root-gen','root-gen','old-stack-gen','stack-gen','cookie','vector','error','cr2','rip','frame','fx-clean')) for line in lines[-2-count:-2]]
    if len(reused)!=count or {j['cpu'] for j in reused}!={c['id'] for c in ucpus} or {j['serial'] for j in reused}!=set(range(3*count+1,4*count+1)) or len({j['pid'] for j in jobs+reused})!=3*count:
        raise ValueError('reused identity or ticket count')
    generations=[]
    for i,j in enumerate(reused):
        old=jobs[i];cpu=next(c for c in ucpus if c['id']==j['cpu'])
        if (j['id']!=i or not j['pid'] or j['old-pid']!=old['pid'] or j['root']!=old['root'] or j['stack']!=old['stack']
                or j['cookie']!=0x13310900+i or j['vector']!=14 or j['error']!=5 or j['cr2']!=jobs[count+i]['stack']
                or j['rip']!=USER_VA+user['fault_offset'] or j['frame']!=cpu['rsp0']-56 or j['fx-clean']!=1
                or not 0<j['old-root-gen']<j['root-gen'] or not 0<j['old-stack-gen']<j['stack-gen']):
            raise ValueError('invalid reallocated root or new hardware execution')
        generations.extend(j[k] for k in ('old-root-gen','root-gen','old-stack-gen','stack-gen'))
    if set(generations)!=set(range(1,4*count+1)):
        raise ValueError('inexact distinct physical lease generations')
    us=fields(lines[-2],PREFIX+b'USERS ',('count','pages','free','arrivals','preemptions','migrations','reused','audit-pages'))
    if us['count']!=2*count or us['pages']!=us['free'] or not us['pages'] or us['arrivals']!=8*count or us['reused']!=count or us['audit-pages']!=5*count or us['preemptions']!=count or us['migrations']!=(count if count>1 else 0):
        raise ValueError('inexact user process retirement')
    summary = fields(lines[-1], PREFIX+b'PASS ', ('cpus','total'))
    if summary != {'cpus':count,'total':count*ITERATIONS}:
        raise ValueError('inexact shared work')
    return {'root':root['cr3'],'cpus':cpus,'total':summary['total'],'threads':threads,'thread_total':thread_summary['total'],'irq_total':thread_summary['irq-total'],'memory':memory,'ucpus':ucpus,'users':jobs,'reused':reused,'user_summary':us,'spin_start':thread_summary['spin-start'],'spin_end':thread_summary['spin-end']}


def selftest():
    def line(name, **kv):
        return PREFIX+name.encode()+b' '+b' '.join(k.encode()+b'=0x%016x'%v for k,v in kv.items())+b'\n'
    a = line('CPU', id=0,bsp=1,rsp=0x2008,cr3=0x1000,work=4096,**{'stack-start':0x2000,'stack-end':0xa000,'pm-rounds':32})
    b = line('CPU', id=3,bsp=0,rsp=0xb008,cr3=0x1000,work=4096,**{'stack-start':0xb000,'stack-end':0x13000,'pm-rounds':32})
    jobs=b''
    for i in range(2*THREADS_PER_CPU):
        lo=0x14000+i*0x9000; mode=int(i%THREADS_PER_CPU>=COOP_PER_CPU)
        jobs+=line('THREAD',id=i,cpu=0 if i<THREADS_PER_CPU else 3,rsp=lo+8,yields=16,dispatches=17,result=0x13300000+i+16,mode=mode,irq=16*mode,**{'stack-start':lo,'stack-end':lo+32768,'irq-rip':0x900000*mode,'irq-rsp':(lo+16)*mode})
    jobs+=line('THREADS',count=12,total=192,**{'irq-total':96,'spin-start':0x900000,'spin-end':0x90002b})
    ucpus=b''
    ucpus+=line('UCPU',id=0,gdt=0x200000,tss=0x200040,rsp0=0x100000,**{'fx-mask':0xffff,'fx-switches':5})
    ucpus+=line('UCPU',id=3,gdt=0x200100,tss=0x200140,rsp0=0x109000,**{'fx-mask':0xffff,'fx-switches':5})
    for i in range(4):
        fault=i>=2; target=0x305000+(i-2)*6*PAGE if fault else 0
        ucpus+=line('USER',id=i,cpu=3 if (i%2 if fault else not i%2) else 0,pid=i+1,serial=i+1 if fault else i+5,root=0x300000+i*6*PAGE,vector=14 if fault else 128,error=5 if fault else 0,rip=USER_VA+(110 if fault else 106),frame=(0x109000 if (i%2 if fault else not i%2) else 0x100000)-56,forbidden=target,stack=0x305000+i*6*PAGE,cookie=0x13310800+i,cr2=target,cs=35,ss=43,flags=2 if fault else 0x202,**{'pre-serial':0 if fault else i+1,'pre-cpu':0 if fault or i==0 else 3,'pre-rip':0 if fault else USER_VA+78,'pre-frame':0 if fault else (0x109000 if i%2 else 0x100000)-56,'pre-flags':0 if fault else 0x202,'pre-vector':0 if fault else 224,'ready-rip':0 if fault else USER_VA+78,'ready-frame':0 if fault else (0x109000 if i%2 else 0x100000)-56,'ready-flags':0 if fault else 2,'ready-vector':0 if fault else 129,'fx-clean':1,'fx-xmm0':0x13310800+i,'fx-xmm15':((1<<64)-1)^(0x13310800+i),'fx-x87':1<<63,'fx-mxcsr':0x3f80,'fx-pre':0 if fault else 0x13310800+i})
    for i in range(2):
        ucpus+=line('REUSE',id=i,pid=5+i,cpu=3 if i else 0,serial=7+i,root=0x300000+i*6*PAGE,stack=0x305000+i*6*PAGE,cookie=0x13310900+i,vector=14,error=5,cr2=0x305000+(i+2)*6*PAGE,rip=USER_VA+110,frame=(0x109000 if i else 0x100000)-56,**{'old-pid':i+1,'old-root-gen':2*i+1,'old-stack-gen':2*i+2,'root-gen':5+2*i,'stack-gen':6+2*i,'fx-clean':1})
    ucpus+=line('USERS',count=4,pages=16,free=16,arrivals=16,preemptions=2,migrations=2,reused=2,**{'audit-pages':10})
    raw=PREFIX+b'isolated post-EBS bring-up\n'+PREFIX+b'EBS PASS\n'+line('OWNED-ROOT',cr3=0x1000,cpus=2,**{'image-base':0x8ff000,'image-size':0x3000})+a+b+jobs+line('MEMORY',rounds=64,pages=6,free=6,arrivals=256)+ucpus+line('PASS',cpus=2,total=8192)
    site={'image_size':0x3000,'spin_begin_rva':0x1000,'spin_end_rva':0x102b}
    user={'exit_offset':106,'fault_offset':110,'spin_begin_offset':78,'spin_end_offset':104,'ready_offset':78}
    verify(raw,2,site,user)
    for bad in (raw.replace(b'EBS PASS',b'EBS FAIL'), raw.replace(b, a), raw.replace(b'rsp=0x000000000000b008',b'rsp=0x0000000000002008'),raw.replace(b'total=0x0000000000002000',b'total=0x0000000000002001'),raw[:-1],raw+a,raw.replace(b'yields=0x0000000000000010',b'yields=0x000000000000000f',1),raw.replace(b'cpu=0x0000000000000003',b'cpu=0x0000000000000000',1),raw.replace(b'rsp=0x0000000000014008',b'rsp=0x0000000000002008',1),
                raw.replace(b'irq=0x0000000000000010',b'irq=0x0000000000000000',1),
                raw.replace(b'irq-rip=0x0000000000900000',b'irq-rip=0x000000000090002b',1),
                raw.replace(b'irq-rsp=0x000000000002f010',b'irq-rsp=0x0000000000002008',1),
                raw.replace(b'irq-total=0x0000000000000060',b'irq-total=0x000000000000005f',1),
                raw.replace(b'mode=0x0000000000000001',b'mode=0x0000000000000000',1),
                raw.replace(b'spin-start=0x0000000000900000',b'spin-start=0x00000000008fffff',1),
                raw.replace(b'pm-rounds=0x0000000000000020',b'pm-rounds=0x000000000000001f',1),
                raw.replace(b'free=0x0000000000000006',b'free=0x0000000000000005',1),
                raw.replace(b'arrivals=0x0000000000000100',b'arrivals=0x00000000000000ff',1),
                raw.replace(b'cs=0x0000000000000023',b'cs=0x0000000000000018',1),
                raw.replace(b'error=0x0000000000000005',b'error=0x0000000000000004',1),
                raw.replace(b'cr2=0x0000000000305000',b'cr2=0x0000000000305008',1),
                raw.replace(b'tss=0x0000000000200140',b'tss=0x0000000000200040',1),
                raw.replace(b'rip=0x000020000000006e',b'rip=0x000020000000006a',1),
                raw.replace(b'cookie=0x0000000013310800',b'cookie=0x0000000013310801',1),
                raw.replace(b'free=0x0000000000000010',b'free=0x000000000000000f',1),
                raw.replace(b'pre-vector=0x00000000000000e0',b'pre-vector=0x0000000000000080',1),
                raw.replace(b'pre-rip=0x000020000000004e',b'pre-rip=0x000020000000006a',1),
                raw.replace(b'pre-flags=0x0000000000000202',b'pre-flags=0x0000000000000002',1),
                raw.replace(b'pre-serial=0x0000000000000001',b'pre-serial=0x0000000000000002',1),
                raw.replace(b'preemptions=0x0000000000000002',b'preemptions=0x0000000000000001',1),
                raw.replace(b'migrations=0x0000000000000002',b'migrations=0x0000000000000001',1),
                raw.replace(b'ready-vector=0x0000000000000081',b'ready-vector=0x0000000000000080',1),
                raw.replace(b'ready-rip=0x000020000000004e',b'ready-rip=0x000020000000006a',1),
                raw.replace(b'ready-flags=0x0000000000000002',b'ready-flags=0x0000000000000202',1),
                raw.replace(b'ready-frame=0x00000000000fffc8',b'ready-frame=0x0000000000108fc8',1),
                raw.replace(b'fx-clean=0x0000000000000001',b'fx-clean=0x0000000000000000',1),
                raw.replace(b'fx-xmm0=0x0000000013310800',b'fx-xmm0=0x0000000013310801',1),
                raw.replace(b'fx-xmm15=0xffffffffeccef7ff',b'fx-xmm15=0xffffffffeccef7fe',1),
                raw.replace(b'fx-x87=0x8000000000000000',b'fx-x87=0x0000000000000000',1),
                raw.replace(b'fx-mxcsr=0x0000000000003f80',b'fx-mxcsr=0x0000000000001f80',1),
                raw.replace(b'fx-pre=0x0000000013310800',b'fx-pre=0x0000000000000000',1),
                raw.replace(b'fx-switches=0x0000000000000005',b'fx-switches=0x0000000000000003',1),
                raw.replace(b'fx-mask=0x000000000000ffff',b'fx-mask=0x000000000000ffbf',1),
                raw.replace(b'old-pid=0x0000000000000001',b'old-pid=0x0000000000000002',1),
                raw.replace(b'root-gen=0x0000000000000005',b'root-gen=0x0000000000000001',1),
                raw.replace(b'stack-gen=0x0000000000000006',b'stack-gen=0x0000000000000002',1),
                raw.replace(b'cookie=0x0000000013310900',b'cookie=0x0000000013310800',1),
                raw.replace(b'audit-pages=0x000000000000000a',b'audit-pages=0x0000000000000009',1),
                raw.replace(b'reused=0x0000000000000002',b'reused=0x0000000000000001',1)):

        try: verify(bad,2,site,user)
        except ValueError: continue
        raise AssertionError('malformed receipt accepted')
    print('SMP133 verifier valid and forty-nine invalid receipts PASS')
    page_walk_selftest()


# Independent physical page-table walk. The UART only supplies the owned root
# addresses; QMP reads actual guest RAM. Fail closed on large leaves or dirty
# non-present entries rather than treating an incomplete walk as isolation.
PA_MASK = 0x000ffffffffff000
NX = 1 << 63


def walk4(read64, root, va):
    if not root or root % PAGE or not 0 <= va < 2**47:
        raise ValueError('invalid page walk input')
    table = root
    write, user, nx = True, True, False
    for shift in (39, 30, 21, 12):
        entry = read64(table + 8*((va >> shift)&511))
        if not entry&1:
            if entry:
                raise ValueError('nonzero absent page entry')
            return None
        if shift != 12 and entry&128:
            raise ValueError('unexpected huge page or reserved bit')
        write = write and bool(entry&2)
        user = user and bool(entry&4)
        nx = nx or bool(entry&NX)
        table = entry&PA_MASK
        if not table:
            raise ValueError('zero page frame')
    return (table, write, user, nx)


def audit_user_pages(read64, result):
    safe = result['root']
    if walk4(read64, safe, USER_VA) is not None:
        raise ValueError('safe root maps user VA')
    checks = []
    for j in result['users']:
        root, stack = j['root'], j['stack']
        code = root+4*PAGE
        probes = [(root,USER_VA,(code,False,True,False)),
                  (root,USER_VA+PAGE,None),
                  (root,USER_VA+2*PAGE,(stack,True,True,True)),
                  (root,code,(code,False,False,True)),
                  (safe,code,(code,False,False,True)),
                  (root,stack,(stack,True,False,True))]
        if j['forbidden']:
            at=j['forbidden']
            probes.append((root,at,(at,True,False,True)))
        for cr3,va,want in probes:
            got=walk4(read64,cr3,va)
            if got!=want:
                raise ValueError(f'physical page walk mismatch root={cr3:#x} va={va:#x}: {got!r} != {want!r}')
        checks.append({'root':root,'probes':len(probes),'user_rx':code,'user_rw_nx':stack})
    # Rebuilt roots remain pinned for independent final inspection. The
    # old receipt is historical; inspect the new stack's actual contents.
    for j in result.get('reused',[]):
        if walk4(read64,j['root'],j['cr2'])!=(j['cr2'],True,False,True) or read64(j['stack']+PAGE-8)!=j['cookie']:
            raise ValueError('reused root isolation or physical stack signature')
    for cpu in result['ucpus']:
        at=cpu['rsp0']-32768
        if walk4(read64,safe,at-PAGE) is not None or walk4(read64,safe,at)!=(at,True,False,True):
            raise ValueError('privilege stack/guard physical page walk')
    return checks


def page_walk_selftest():
    words={};next_table=0x100000
    def map_page(root,va,pa,flags):
        nonlocal next_table
        table=root
        for shift in (39,30,21):
            key=table+8*((va>>shift)&511)
            if key not in words:
                words[key]=next_table|3|(flags&4);next_table+=PAGE
            table=words[key]&PA_MASK
        key=table+8*((va>>12)&511);words[key]=pa|flags|1
        return key
    safe,child=0x1000,0x5000
    code,stack=child+4*PAGE,child+5*PAGE
    at=0x900000
    for r in (safe,child):
        alias=map_page(r,code,code,NX)
        map_page(r,stack,stack,2|NX)
        map_page(r,at,at,2|NX)
    code_leaf=map_page(child,USER_VA,code,4)
    stack_leaf=map_page(child,USER_VA+2*PAGE,stack,6|NX)
    result={'root':safe,'users':[{'root':child,'stack':stack,'forbidden':0}],'ucpus':[{'rsp0':at+32768}]}
    read=lambda p: words.get(p,0)
    assert len(audit_user_pages(read,result))==1
    for key,mask in ((alias,2),(code_leaf,2),(code_leaf,4),(stack_leaf,NX),(stack_leaf,PAGE)):
        words[key]^=mask
        try:
            audit_user_pages(read,result)
        except ValueError:
            pass
        else:
            raise AssertionError('bad physical permission/identity accepted')
        finally:
            words[key]^=mask
    guard=map_page(child,USER_VA+PAGE,stack,6|NX)
    try:
        audit_user_pages(read,result)
    except ValueError:
        pass
    else:
        raise AssertionError('mapped guard accepted')
    del words[guard]
    result['reused']=[{'root':child,'stack':stack,'cr2':at,'cookie':0x13310900}]
    words[stack+PAGE-8]=0x13310900
    assert len(audit_user_pages(read,result))==1
    words[stack+PAGE-8]^=1
    try:
        audit_user_pages(read,result)
    except ValueError:
        pass
    else:
        raise AssertionError('stale physical stack signature accepted')
    print('SMP133 independent page-walk verifier: valid and seven invalid cases PASS')


def qmp_registers(path, result, count):
    # Independent hypervisor observation after the guest's complete receipt.
    with socket.socket(socket.AF_UNIX) as s:
        s.settimeout(10)
        s.connect(str(path))
        with s.makefile('rwb') as f:
            hello=json.loads(f.readline()); assert 'QMP' in hello
            def command(name, args=None):
                f.write((json.dumps({'execute':name, 'arguments':args or {}})+'\n').encode());f.flush()
                while True:
                    line=f.readline()
                    if not line: raise RuntimeError('QMP disconnected')
                    msg=json.loads(line)
                    if 'error' in msg: raise RuntimeError(msg['error'])
                    if 'return' in msg: return msg['return']
            command('qmp_capabilities')
            cpus=command('query-cpus-fast')
            if len(cpus)!=count: raise ValueError('QMP CPU count')
            reports=[];seen=set()
            for cpu in cpus:
                index=cpu['cpu-index']
                regs=command('human-monitor-command',{'command-line':'info registers','cpu-index':index})
                rsp=re.search(r'\bRSP=([0-9a-fA-F]+)',regs);cr3=re.search(r'\bCR3=([0-9a-fA-F]+)',regs)
                rfl=re.search(r'\bRFL=([0-9a-fA-F]+)',regs);cr4=re.search(r'\bCR4=([0-9a-fA-F]+)',regs)
                if not rsp or not cr3 or not rfl or not cr4 or int(cr4[1],16)&((1<<7)|(1<<17)) or int(cr3[1],16)!=result['root'] or int(rfl[1],16)&0x200:
                    raise ValueError('QMP register root or interrupts enabled after completion')
                match=[c['id'] for c in result['cpus'] if c['stack-start']<=int(rsp[1],16)<c['stack-end']]
                if len(match)!=1 or match[0] in seen: raise ValueError('QMP per-CPU stack')
                local=next(c for c in result['ucpus'] if c['id']==match[0])
                tr=re.search(r'\bTR\s*=\s*0030\s+([0-9a-fA-F]+)\s+([0-9a-fA-F]+)',regs)
                gd=re.search(r'\bGDT\s*=\s*([0-9a-fA-F]+)\s+([0-9a-fA-F]+)',regs)
                if not tr or not gd or (int(tr[1],16),int(tr[2],16))!=(local['tss'],103) or (int(gd[1],16),int(gd[2],16))!=(local['gdt'],63):
                    raise ValueError('QMP CPU-local GDT/TSS')
                seen.add(match[0]);reports.append({'index':index,'id':match[0],'registers':regs})
            cache={}
            def read64(addr):
                if addr not in cache:
                    raw=command('human-monitor-command',{'command-line':f'xp /1gx 0x{addr:x}'})
                    m=re.fullmatch(r'\s*(?:0x)?[0-9a-fA-F]+:\s*(?:0x)?([0-9a-fA-F]{16})\s*',raw)
                    if not m:
                        raise ValueError(f'invalid QMP physical read: {raw!r}')
                    cache[addr]=int(m[1],16)
                return cache[addr]
            result['page_audit']=audit_user_pages(read64,result)
            result['page_audit_read_count']=len(cache)
            return reports


def run(disk, output):
    manifest=json.loads((disk.parent/'build.json').read_text())
    efi=disk.parent/'BOOTX64.EFI'
    site=irq_site(efi,disk.parent/'kernel.map')
    user=user_site(efi,disk.parent/'kernel.map')
    if (user!=manifest['user_site'] or site!=manifest['irq_site'] or hashlib.sha256(disk.read_bytes()).hexdigest()!=manifest['artifact_sha256']['smp133.img']
            or hashlib.sha256(efi.read_bytes()).hexdigest()!=manifest['artifact_sha256']['BOOTX64.EFI']):
        raise ValueError('build evidence does not match guest image')
    q=shutil.which('qemu-system-x86_64'); code=firmware_path('OVMF_CODE','OVMF_CODE'); var=firmware_path('OVMF_VARS','OVMF_VARS')
    if not q or not code or not var: raise RuntimeError('QEMU and OVMF are mandatory')
    output.mkdir(parents=True,exist_ok=False)
    version=subprocess.check_output([q,'--version'],text=True)
    (output/'qemu-version.txt').write_text(version)
    if not re.match(r'QEMU emulator version 8\.2\.2(?:\s|$)',version): raise RuntimeError('QEMU 8.2.2 required')
    # Every run must pass; repeat the eight-CPU case on independent cold
    # boots. These are additional acceptance trials, not retries of failures.
    for packages, cores, threads, trial in ((1,1,1,1),(1,2,1,1),(1,4,1,1),(2,2,2,1),(2,2,2,2),(2,2,2,3)):
        count=packages*cores*threads;d=output/f'p{packages}-c{cores}-t{threads}-r{trial}';d.mkdir()
        nvram,uart,monitor=d/'vars.fd',d/'serial.log',d/'qmp.sock';shutil.copyfile(var,nvram)
        cmd=[q,'-machine','q35','-accel','tcg,thread=multi','-cpu','max,vendor=GenuineIntel',
             '-smp',f'{count},sockets={packages},cores={cores},threads={threads}', '-m','512M','-display','none','-vga','std','-net','none',
             '-serial',f'file:{uart}','-qmp',f'unix:{monitor},server=on,wait=off','-monitor','none','-no-reboot',
             '-drive',f'if=pflash,format=raw,readonly=on,file={code}','-drive',f'if=pflash,format=raw,file={nvram}',
             '-drive',f'if=none,id=boot,format=raw,readonly=on,file={disk}','-device','virtio-blk-pci,drive=boot,bootindex=1']
        (d/'command.json').write_text(json.dumps(cmd,indent=2))
        with (d/'qemu.log').open('wb') as log, subprocess.Popen(cmd,stdout=log,stderr=log) as vm:
            try:
                deadline=time.monotonic()+120
                while time.monotonic()<deadline:
                    raw=uart.read_bytes() if uart.exists() else b''
                    if re.search(rb'^STYLEOS SMP133 PASS [^\n]*\n',raw,re.M):
                        result=verify(raw,count,site,user)
                        # Give the already completed workers time to enter their terminal halt.
                        time.sleep(.2)
                        result['qmp']=qmp_registers(monitor,result,count)
                        (d/'result.json').write_text(json.dumps(result,indent=2)+'\n')
                        print(f'SMP133 post-EBS actual {count} CPUs trial {trial}, independent QMP stacks/root and exact atomic work and {len(result["threads"])} stackful threads, {result["irq_total"]} hardware timer preemptions, {result["memory"]["rounds"]} shared allocator cycles, {len(result["users"])} CPL3 processes (exit/fault), {result["user_summary"]["preemptions"]} CPL3 timer slices, {result["user_summary"]["migrations"]} cross-CPU resumptions, isolated x87/SSE and kernel FP restore, {len(result["reused"])} reclaimed/reused roots PASS',flush=True)
                        break
                    if vm.poll() is not None or PREFIX+b'FAIL ' in raw: raise RuntimeError(f'guest failure: {raw[-4000:]!r}')
                    time.sleep(.05)
                else: raise RuntimeError(f'no complete post-EBS SMP evidence: {d}')
            finally:
                if vm.poll() is None:
                    vm.terminate()
                    try: vm.wait(timeout=5)
                    except subprocess.TimeoutExpired: vm.kill();vm.wait()


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__);p.add_argument('--selftest',action='store_true');p.add_argument('--raw',type=Path);p.add_argument('--output',type=Path)
    a=p.parse_args();selftest()
    if not a.selftest:
        if not a.raw or not a.output:p.error('--raw and --output required')
        run(a.raw.resolve(),a.output.resolve())
