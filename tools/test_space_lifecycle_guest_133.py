#!/usr/bin/env python3
"""Installed Style Space lifecycle, using normal desktop input only.

Requires a disposable signed installation and QEMU 8.2.2. --contract
checks the evidence parser with synthetic receipts; it is NOT guest acceptance.
"""
import argparse
from pathlib import Path
import re
import subprocess
import tempfile

from install_stylefs import helper, install_signed_pool
from sign_installed_generation import sign
from system_update import raw_public
from test_users_guest_132 import (DISK_BYTES, SESSION, VIEW, catalog_exit_ready,
    catalog_refresh_ready, catalog_wait_until, complete_serial_lines, fresh,
    guest, initial_welcome, keys, require, session, verify, view, wait,
    welcome_ordinal)

PAGE = b'STYLEOS SPACE133 PAGE '
ROW = b'STYLEOS SPACE133 ROW '
END = b'STYLEOS SPACE133 PAGE END'
LAUNCH = b'STYLEOS TEA69 LAUNCHED '
RESOURCES = b'STYLEOS TEA70 RESOURCES '


def lines(d):
    return complete_serial_lines(d.uart.read_bytes())


def nums(line, prefix, names):
    pattern = re.escape(prefix) + b' '.join(n.encode()+rb'=([0-9]+)' for n in names)
    m = re.fullmatch(pattern, line)
    require(m, 'malformed decimal evidence: '+repr(line))
    return tuple(map(int,m.groups()))


def page_after(log):
    """Last complete presented page, never a partial serial write."""
    start = None
    latest = None
    for i, line in enumerate(log):
        if line.startswith(PAGE) and line != END:
            start = i
        elif line == END and start is not None:
            p = nums(log[start],PAGE,('catalog','result','status','first','count','selected','name-bytes'))
            catalog,result,status,first,count,selected,name_bytes=p
            require(catalog in (0,1) and result in (0,1) and count<=5 and (not result or not count), 'invalid page')
            fields=('index','active','closing','background') if catalog else ('index','window','supported','selected')
            rows=[nums(l,ROW,fields) for l in log[start+1:i]]
            require(len(rows)==count and all(r[0]==j for j,r in enumerate(rows)), 'page rows incomplete/out of order')
            if catalog:
                require(all(r[1] in (0,1) and r[2] in (0,1) and r[2]<=r[1] and r[3] in (0,1) and r[3]<=r[1] and not (r[2] and r[3]) for r in rows), 'invalid catalog activity')
            else:
                require(all(r[2] in (0,1) and r[3] in (0,1) for r in rows), 'invalid selection')
            latest=p,rows
            start=None
    return latest


def presented(d,start):
    catalog_wait_until(d,start,lambda log: page_after(log) is not None,'missing fully presented Space page')
    return page_after(lines(d)[start:])


def result_page(d,start):
    catalog_wait_until(d,start,lambda log:bool(page_after(log) and page_after(log)[0][1]),'missing final Space result page')
    return page_after(lines(d)[start:])


def field_hex(x):
    return f'0x{x:016x}'.encode()


def layout_rows(log, phase, count, owners=None):
    prefix=b'STYLEOS SPACE133 '+phase+b' LAYOUT '
    pattern=re.escape(prefix)+rb'index=(0x[0-9a-f]{16}) window=(0x[0-9a-f]{16}) x=(0x[0-9a-f]{16}) y=(0x[0-9a-f]{16}) width=(0x[0-9a-f]{16}) height=(0x[0-9a-f]{16}) flags=(0x[0-9a-f]{16})'
    records=[]
    def signed(v):return v-(1<<64) if v>=1<<63 else v
    for line in log:
        if not line.startswith(prefix):continue
        match=re.fullmatch(pattern,line);require(match,'malformed layout receipt')
        index,window,x,y,width,height,flags=map(lambda v:int(v,16),match.groups())
        require(index==len(records) and window and width>0 and height>0 and not flags&~5,'invalid layout')
        records.append((window,(flags,signed(x),signed(y),width,height)))
    require(len(records)==count and len({w for w,_ in records})==count,'wrong layout count')
    if owners is not None:require({w for w,_ in records}=={int(o[3],16) for o in owners},'layout owner mismatch')
    return [layout for _,layout in records]


def owner(line):
    m=re.fullmatch(re.escape(LAUNCH)+rb'pid=(0x[0-9a-f]{16}) gen=(0x[0-9a-f]{16}) root=(0x[0-9a-f]{16}) window=(0x[0-9a-f]{16})',line)
    require(m and all(int(v,16)>0 for v in m.groups()),'missing exact launch identity')
    return m.groups()


def retired(log, identity):
    pid,gen,root,window=identity
    return (catalog_exit_ready(log,pid,gen,root,0x3e) and
            b'STYLEOS TEA69 RETIRED pid='+pid+b' window='+window in log)


def close_evidence(log, selected, untouched, previous_pages):
    if not all(retired(log,o) for o in selected):return False
    if untouched:
        pid,gen,root,window=untouched
        require(not any(l.startswith(b'STYLEOS NATIVE TERMINAL pid='+pid+b' gen='+gen+b' root='+root+b' ') or l==b'STYLEOS TEA69 RETIRED pid='+pid+b' window='+window for l in log),'unselected process retired')
    pids={o[0] for o in selected}
    receipts=[dict(re.findall(rb'([a-z]+)=(0x[0-9a-f]{16})',l)) for l in log if l.startswith(RESOURCES)]
    closed=[r for r in receipts if r.get(b'phase')==field_hex(2) and r.get(b'pid') in pids]
    return ({r[b'pid'] for r in closed}==pids and int(closed[-1][b'pages'],16)<previous_pages)


def latest_pages(log):
    r=next(l for l in reversed(log) if l.startswith(RESOURCES))
    return int(re.search(rb' pages=(0x[0-9a-f]+)',r)[1],16)


def expect(d, start, prefix):
    catalog_wait_until(d,start,lambda log:any(l.startswith(prefix) for l in log),'missing '+repr(prefix))
    return next(l for l in lines(d)[start:] if l.startswith(prefix))


def park_after(d,start,pid,receipt):
    marker=b'STYLEOS TEA70 PARK pid='+pid+b' '
    def parked(log):
        matching=[i for i,l in enumerate(log) if l.startswith(receipt)]
        return bool(matching and any(l.startswith(marker) for l in log[matching[-1]+1:]))
    catalog_wait_until(d,start,parked,'Explorer did not complete and park')
    return next(l for l in lines(d)[start:] if l.startswith(receipt))


def explorer(d,profile,another=False):
    start=len(lines(d)); keys(d,'shift-f7' if another else 'f7')
    o=owner(expect(d,start,LAUNCH))
    marker=b'STYLEOS SYSTEM EXPLORER RECEIPT pid='+o[0]+b' op='+field_hex(14)+b' status='+field_hex(0)+b' directory='
    require(park_after(d,start,o[0],marker)==marker+field_hex(profile),'Explorer did not open personal root')
    return o


def login(d, identity):
    initial_welcome(d);keys(d,'down','ret');view(d,'SECRET');keys(d,'t','e','a','7','ret')
    actual=session(wait(d,SESSION,seconds=120));require(actual[:2]==identity[:2],'wrong account/profile')
    wait(d,b'STYLEOS DESKTOP READY',seconds=120)
    f=d.screen('desktop');d.x,d.y=f.w//2,f.h*3//4
    return f


def open_wizard(d,frame,catalog):
    start=len(lines(d));d.click(60,frame.h-28);expect(d,start,VIEW+b'START')
    start=len(lines(d));d.click(100,frame.h-348);expect(d,start,b'STYLEOS START132 SPACE')
    start=len(lines(d));d.click(345,frame.h-308+(42 if catalog else 0))
    p,rows=presented(d,start);require(p[:3]==(int(catalog),0,0),'wrong wizard')
    return p,rows


def click_row(d,f,index):
    y=(f.h-54-438)//2+82+40*index+18
    start=len(lines(d));d.click(f.w//2,y);return presented(d,start)


def create(d,f,selected):
    p,rows=open_wizard(d,f,False)
    target={int(o[3],16) for o in selected}
    require(len(rows)==3 and target.issubset({r[1] for r in rows if r[2]}),'wrong admitted windows')
    for index,window,supported,_ in rows:
        if window in target:
            p,current=click_row(d,f,index);require(current[index][1:]==(window,1,1),'selection was not applied')
    start=len(lines(d));keys(d,*'workspace')
    catalog_wait_until(d,start,lambda log:bool(page_after(log) and page_after(log)[0][-1]==len('workspace')),'complete name not presented')
    p,rows=page_after(lines(d)[start:])
    require({r[1] for r in rows if r[3]}==target and p[-2]==len(target),'unexpected selected windows')
    start=len(lines(d));keys(d,'ret');expect(d,start,b'STYLEOS SPACE133 CREATE status='+field_hex(0));p,_=result_page(d,start)
    require(p[:3]==(0,1,0),'create not successful');d.screen('created');keys(d,'esc')


def select_saved(d,f,active,background=False):
    p,rows=open_wizard(d,f,True)
    require(rows==[(0,int(active),0,int(background))],'unexpected saved workspace activity')
    p,rows=click_row(d,f,0);require(rows==[(0,int(active),0,int(background))],'catalog selection changed activity')


def background_roundtrip(d,f,selected):
    select_saved(d,f,True);start=len(lines(d))
    d.click(f.w//2,(f.h-54-438)//2+318)
    expect(d,start,b'STYLEOS SPACE133 BACKGROUND status='+field_hex(0)+b' windows='+field_hex(len(selected)))
    p,_=presented(d,start);require(p[:3]==(1,1,0),'background action failed');keys(d,'esc')
    select_saved(d,f,True,True);restore=len(lines(d));keys(d,'ret')
    expect(d,restore,b'STYLEOS SPACE133 FOREGROUND status='+field_hex(0)+b' windows='+field_hex(len(selected)))
    p,_=presented(d,restore);require(p[:3]==(1,1,0),'foreground action failed');keys(d,'esc')
    select_saved(d,f,True);keys(d,'esc')
    log=lines(d)[start:];require(not any(l.startswith(LAUNCH) for l in log),'background duplicated processes')
    for pid,gen,root,window in selected:
        require(not any(l.startswith(b'STYLEOS NATIVE TERMINAL pid='+pid+b' gen='+gen+b' root='+root+b' ') or l==b'STYLEOS TEA69 RETIRED pid='+pid+b' window='+window for l in log),'background retired selected process')
    print('SPACE133 background and foreground without process restart PASS',flush=True)


def save_current(d,f,selected,background=False):
    select_saved(d,f,True,background);start=len(lines(d))
    w=620 if f.w>650 else f.w-24
    d.click((f.w-w)//2+20+(w-48)//4,(f.h-54-438)//2+357)
    expect(d,start,b'STYLEOS SPACE133 SAVE CURRENT status='+field_hex(0)+b' windows='+field_hex(len(selected)))
    p,_=result_page(d,start);require(p[:3]==(1,1,0),'save-only failed');keys(d,'esc')
    p,rows=open_wizard(d,f,True);require(rows==[(0,1,0,int(background))],'save-only changed workspace activity');keys(d,'esc')
    log=lines(d)[start:]
    require(not any(l.startswith(LAUNCH) for l in log),'save-only duplicated processes')
    for pid,gen,root,window in selected:
        require(not any(l.startswith(b'STYLEOS NATIVE TERMINAL pid='+pid+b' gen='+gen+b' root='+root+b' ') or l==b'STYLEOS TEA69 RETIRED pid='+pid+b' window='+window for l in log),'save-only retired selected process')
    print('SPACE133 save current while live PASS',flush=True)


def save_close(d,f,selected,untouched=None,evidence=close_evidence):
    select_saved(d,f,True);before=latest_pages(lines(d));start=len(lines(d))
    w=620 if f.w>650 else f.w-24
    d.click((f.w-w)//2+28+3*(w-48)//4,(f.h-54-438)//2+357)
    expect(d,start,b'STYLEOS SPACE133 SAVE CLOSE REQUEST status='+field_hex(0)+b' windows='+field_hex(len(selected)))
    p,_=result_page(d,start);require(p[:3]==(1,1,0),'close request failed')
    catalog_wait_until(d,start,lambda log:evidence(log,selected,untouched,before),'normal retirement/root release/image-page reduction missing')
    d.screen('close-complete');keys(d,'esc')
    p,rows=open_wizard(d,f,True);require(rows==[(0,0,0,0)],'workspace is not closed');keys(d,'esc')
    print('SPACE133 actual cooperative retirement, exact root release and native image-page reduction PASS',flush=True)


def poweroff_desktop(d):
    keys(d,'ctrl-alt-q');welcome_ordinal(d,3,0)
    f=d.screen('chooser-poweroff');d.x,d.y=f.w//2,f.h*3//4
    d.click(980*f.w//1024,706*f.h//768);view(d,'POWEROFF');keys(d,'ret')
    require(d.proc.wait(timeout=120)==0 and b'STYLEOS S863 POWEROFF REQUEST Q35' in lines(d),'actual guest poweroff missing')


def poweroff_live_desktop(d,f,selected):
    # Use the real desktop power menu, not Ctrl+Alt+Q (logout). The latter
    # correctly requests separate confirmation while Explorer is still live.
    start=len(lines(d));d.click(60,f.h-28);expect(d,start,VIEW+b'START')
    start_power=len(lines(d));keys(d,'up','ret');expect(d,start_power,b'STYLEOS START132 POWER')
    confirm=len(lines(d));keys(d,'down','ret');expect(d,confirm,VIEW+b'POWEROFF')
    log=lines(d)[start:]
    require(d.proc.poll() is None,'guest exited before confirmation')
    require(not any(l.startswith(LAUNCH) or l.startswith(VIEW+b'APPS_LOGOUT') for l in log),'power menu launched an app or requested logout')
    for pid,gen,root,window in selected:
        require(not any(l.startswith(b'STYLEOS NATIVE TERMINAL pid='+pid+b' gen='+gen+b' root='+root+b' ') or l==b'STYLEOS TEA69 RETIRED pid='+pid+b' window='+window for l in log),'selected process retired before poweroff confirmation')
    d.screen('live-poweroff-confirm');keys(d,'ret')
    require(d.proc.wait(timeout=120)==0 and b'STYLEOS S863 POWEROFF REQUEST Q35' in lines(d)[confirm:],'actual live guest poweroff missing')


def main(efi,out):
    out.mkdir(parents=True,exist_ok=False)
    version=subprocess.check_output(['qemu-system-x86_64','--version'],text=True)
    require(re.search(r'\bversion 8\.2\.2\b',version),'QEMU 8.2.2 required');(out/'qemu-version.log').write_text(version)
    public=out/'public.bin';pkg=out/'system.supdate';disk=out/'installed.raw';program=helper(out)
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        key=Path(tmp)/'key.pem';subprocess.run(['openssl','genpkey','-algorithm','ED25519','-out',key],check=True)
        public.write_bytes(raw_public(key));sign(efi,pkg,13226,key)
    install_signed_pool(pkg,public,disk,DISK_BYTES)
    with guest(out/'fresh',disk,True) as d:a,b=fresh(d,True)
    verify(program,disk,public,pkg)
    with guest(out/'create-close',disk,True) as d:
        f=login(d,b);one=explorer(d,b[1]);other=explorer(d,b[1],True);two=explorer(d,b[1],True)
        create(d,f,(one,two))
        # Start/menu pointer routing clears native keyboard focus. Closing
        # the wizard does not select an Explorer. Click the last-launched,
        # raised Explorer in its non-interactive header (local 60,15).
        # Both later windows overlap at (240,160); the compositor prefers
        # the raised window. Keep exact PID evidence for navigation below.
        d.click(300,175)
        # Change the selected window AFTER creation. Ctrl+J is confirmed
        # by an exact receipt and park; select Documents by its visible row
        # rather than relying on numeric keyboard dispatch.
        start=len(lines(d));keys(d,'ctrl-j');park_after(d,start,two[0],b'STYLEOS SYSTEM EXPLORER RECEIPT pid='+two[0]+b' op='+field_hex(12)+b' status='+field_hex(0))
        # Raised Explorer origin (240,160); first known row local (220,156).
        start=len(lines(d));d.click(460,316);marker=b'STYLEOS SYSTEM EXPLORER RECEIPT pid='+two[0]+b' op='+field_hex(2)+b' status='+field_hex(0)+b' directory='
        target=int(park_after(d,start,two[0],marker)[len(marker):],16);require(target and target!=b[1],'did not change directory')
        save_current(d,f,(one,two))
        background_roundtrip(d,f,(one,two))
        save_close(d,f,(one,two),other)
        start=len(lines(d));keys(d,'f7','f5');catalog_wait_until(d,start,lambda log:catalog_refresh_ready(log,other[0]),'unrelated Explorer no longer responsive')
        require(not any(l.startswith(LAUNCH) for l in lines(d)[start:]),'unrelated Explorer was replaced')
        keys(d,'esc');wait(d,b'STYLEOS TEA69 RETIRED pid='+other[0]+b' ',seconds=120)
        poweroff_desktop(d)
    verify(program,disk,public,pkg)
    with guest(out/'cold-restore',disk,True) as d:
        f=login(d,b);select_saved(d,f,False);start=len(lines(d));keys(d,'ret')
        expect(d,start,b'STYLEOS SPACE133 RESTORE status='+field_hex(0)+b' windows='+field_hex(2));p,_=presented(d,start);require(p[:3]==(1,1,0),'cold restore failed')
        restored=[owner(l) for l in lines(d)[start:] if l.startswith(LAUNCH)];require(len(restored)==2,'wrong restored process count')
        directories=[]
        for o in restored:
            marker=b'STYLEOS SYSTEM EXPLORER RECEIPT pid='+o[0]+b' op='+field_hex(14)+b' status='+field_hex(0)+b' directory='
            directories.append(int(park_after(d,start,o[0],marker)[len(marker):],16))
        require(sorted(directories)==sorted((b[1],target)),'cold restore lost updated path')
        d.screen('cold-restored');keys(d,'esc');select_saved(d,f,True);start=len(lines(d));keys(d,'ret');p,_=presented(d,start)
        require(p[:3]==(1,1,0) and not any(l.startswith(LAUNCH) for l in lines(d)[start:]),'reopening duplicated workspace');keys(d,'esc')
        save_current(d,f,restored);poweroff_live_desktop(d,f,restored)
    verify(program,disk,public,pkg)
    with guest(out/'cold-after-save',disk,True) as d:
        f=login(d,b);select_saved(d,f,False);start=len(lines(d));keys(d,'ret')
        expect(d,start,b'STYLEOS SPACE133 RESTORE status='+field_hex(0)+b' windows='+field_hex(2));p,_=presented(d,start);require(p[:3]==(1,1,0),'restore after save-only poweroff failed')
        restored=[owner(l) for l in lines(d)[start:] if l.startswith(LAUNCH)];require(len(restored)==2,'wrong restored process count')
        directories=[]
        for o in restored:
            marker=b'STYLEOS SYSTEM EXPLORER RECEIPT pid='+o[0]+b' op='+field_hex(14)+b' status='+field_hex(0)+b' directory='
            directories.append(int(park_after(d,start,o[0],marker)[len(marker):],16))
        require(sorted(directories)==sorted((b[1],target)),'save-only poweroff lost saved paths')
        d.screen('cold-after-save');keys(d,'esc');save_close(d,f,restored);poweroff_desktop(d)
    verify(program,disk,public,pkg)
    print('SPACE133 save current, poweroff while live and cold restore PASS',flush=True)
    print('SPACE133 installed create, update, close, unrelated window, poweroff, cold restore and no duplicate PASS',flush=True)


def contract():
    page=b'STYLEOS SPACE133 PAGE catalog=0 result=0 status=0 first=0 count=1 selected=1 name-bytes=0'
    row=b'STYLEOS SPACE133 ROW index=0 window=7 supported=1 selected=1'
    assert page_after([page,row]) is None
    assert page_after([page,row,END])==((0,0,0,0,1,1,0),[(0,7,1,1)])
    for invalid in ([page,END],[page,row.replace(b'index=0',b'index=1'),END]):
        try:page_after(invalid)
        except RuntimeError:pass
        else:raise AssertionError('malformed page accepted')
    cat=page.replace(b'catalog=0',b'catalog=1')
    crow=b'STYLEOS SPACE133 ROW index=0 active=1 closing=0 background=1'
    assert page_after([cat,crow,END])[1]==[(0,1,0,1)]
    for invalid in (crow.replace(b'active=1',b'active=0'),crow.replace(b'closing=0',b'closing=1')):
        try:page_after([cat,invalid,END])
        except RuntimeError:pass
        else:raise AssertionError('malformed background accepted')
    o=tuple(field_hex(i) for i in (2,17,0xa420000,7));pid,gen,root,window=o
    assert owner(LAUNCH+b'pid='+pid+b' gen='+gen+b' root='+root+b' window='+window)==o
    key=b'STYLEOS TEA70 INPUT-COUNTS pid='+pid+b' gen='+gen+b' kind='+field_hex(1)+b' code='+field_hex(0x3e)
    release=b'STYLEOS PM132 ROOT RELEASE slot='+field_hex(0)+b' root='+root+b' gen='+field_hex(3)+b' pages='+field_hex(16)
    terminal=b'STYLEOS NATIVE TERMINAL pid='+pid+b' gen='+gen+b' root='+root+b' state='+field_hex(4)
    receipt=b'STYLEOS TEA69 RETIRED pid='+pid+b' window='+window
    resources=RESOURCES+b'phase='+field_hex(2)+b' pid='+pid+b' pages='+field_hex(80)
    log=[key,release,terminal,receipt,resources]
    assert close_evidence(log,[o],None,100)
    for i in range(len(log)):assert not close_evidence(log[:i]+log[i+1:],[o],None,100)
    assert not close_evidence(log,[o],None,80)
    print('SPACE133 evidence contract: complete frames only, exact owner/Alt-F4/terminal/root release/retired receipt and page reduction required PASS')


if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--efi',type=Path);p.add_argument('--output',type=Path);p.add_argument('--contract',action='store_true');a=p.parse_args()
    if a.contract:contract()
    else:
        require(a.efi and a.output,'--efi and --output required');main(a.efi.resolve(),a.output.resolve())
