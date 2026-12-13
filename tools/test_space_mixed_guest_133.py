#!/usr/bin/env python3
"""Independent installed .tea plus Explorer, actual UI and cold boot."""
import argparse
import hashlib
from pathlib import Path
import re
import struct
import subprocess
import tempfile
from build_explorer_123 import native_policy, ROOT
from tea_package import pack, inspect
from install_stylefs import helper, install_signed_pool, run_image
from sign_installed_generation import sign
from system_update import raw_public
from test_users_guest_132 import (DISK_BYTES, VIEW, catalog_exit_ready, catalog_wait_until,
    guest, fresh, guest_catalog_install, keys, require, verify, view)
from test_space_lifecycle_guest_133 import (LAUNCH, lines, field_hex, owner, expect, park_after,
    explorer, login, create, select_saved, open_wizard, result_page, save_current, save_close,
    poweroff_desktop, close_evidence, RESOURCES, layout_rows)


def build(out, required_project=False, dependency=None, protected=False):
    out.mkdir(parents=True,exist_ok=False)
    sdk=ROOT/'sdk/native';limits=native_policy();objects=[]
    flags=['gcc','-std=c11','-Oz','-Wall','-Wextra','-Werror','-ffreestanding','-fno-builtin',
           '-fno-pie','-fno-pic','-fno-stack-protector','-fno-asynchronous-unwind-tables',
           '-ffunction-sections','-fdata-sections','-mno-red-zone','-mgeneral-regs-only','-I'+str(sdk/'include')]
    if required_project:flags.append('-DSPACE133_REQUIRED_PROJECT')
    if protected:
        require(required_project and dependency is None,'protected variant requires scoped references')
        flags.append('-DSPACE133_REQUIRED_PROTECTED')
    if dependency is not None:
        require(required_project,'dependency requires portable references')
        raw=dependency.read_bytes()
        record=hashlib.sha256(raw).digest()+struct.pack('<Q',len(raw))
        (out/'space133_dependency.h').write_text('#define SPACE133_DEPENDENCY_BYTES '+','.join(str(x) for x in record)+'\n')
        flags.extend(['-DSPACE133_REQUIRED_DEPENDENCY','-I'+str(out)])
    for i,source in enumerate((ROOT/'tests/guest/space_state_133_client.c',sdk/'x86_64/syscall.c')):
        obj=out/f'{i}.o';subprocess.run([*flags,'-c',source,'-o',obj],check=True);objects.append(obj)
    entry=out/'entry.o';subprocess.run(['gcc','-c',ROOT/'apps/explorer/entry.S','-o',entry],check=True)
    linked=out/'linked.elf'
    subprocess.run(['ld','--gc-sections',f"--defsym=native_code_limit={limits['code']}",
        f"--defsym=native_data_limit={limits['data']}",'-T',ROOT/'apps/explorer/explorer.ld','-o',linked,entry,*objects],check=True)
    for section in ('text','data'):
        subprocess.run(['objcopy','-O','binary','--only-section=.'+section,linked,out/(section+'.bin')],check=True)
    code=(out/'text.bin').read_bytes();data=(out/'data.bin').read_bytes();align=lambda n:(n+4095)&~4095
    require(0<len(code)<=limits['code'] and 0<len(data)<=limits['data'],'fixture extent')
    off=align(4096+len(code));stored=data.rstrip(b'\0');blob=bytearray(off+len(stored));blob[:7]=b'\x7fELF\x02\x01\x01'
    struct.pack_into('<HHIQQQIHHHHHH',blob,16,2,62,1,0x10000000,64,0,0,64,56,2,0,0,0)
    struct.pack_into('<IIQQQQQQ',blob,64,1,5,4096,0x10000000,0,len(code),align(len(code)),4096)
    struct.pack_into('<IIQQQQQQ',blob,120,1,6,off,0x12000000,0,len(stored),align(len(data)),4096)
    blob[4096:4096+len(code)]=code;blob[off:]=stored
    elf=out/'draft.elf';elf.write_bytes(blob);tea=out/('000-0-space.tea' if dependency is not None else '000-space.tea')
    manifest=pack(tea,elf,'local.space133','Space draft fixture','1.0.0','x86_64')
    require(inspect(tea)==manifest and tea.stat().st_size<=limits['package'],'fixture package')
    print('SPACE133 independent state fixture build PASS',len(code),len(data),flush=True)
    return tea


def frame_matches(log,o,colour):
    # The fixture calls sty_window_frame(0,...). The receipt logs the
    # requested window argument, not the resolved window ID. The channel
    # accepts zero only for the unique window of this exact live owner.
    pid,gen,root,window=o
    if window==field_hex(0):return False
    prefix=b'STYLEOS NATIVE FRAME pid='+pid+b' gen='+gen+b' root='+root+b' window='+field_hex(0)+b' va='
    pattern=re.escape(prefix)+rb'0x[0-9a-f]{16} count='+field_hex(1)+b' status='+field_hex(0)+b' first='+field_hex(colour)
    return any(re.fullmatch(pattern,l) for l in log)


def frame_contract():
    o=tuple(field_hex(i) for i in (5,34,0xa4e9000,3))
    pid,gen,root,window=o
    line=b'STYLEOS NATIVE FRAME pid='+pid+b' gen='+gen+b' root='+root+b' window='+field_hex(0)+b' va='+field_hex(0x12000010)+b' count='+field_hex(1)+b' status='+field_hex(0)+b' first='+field_hex(0x2579a1)
    assert frame_matches([line],o,0x2579a1)
    for key,old,new in ((b'pid',pid,field_hex(6)),(b'gen',gen,field_hex(35)),(b'root',root,field_hex(0xa4ea000)),
                        (b'window',field_hex(0),window),(b'count',field_hex(1),field_hex(2)),(b'status',field_hex(0),field_hex(3))):
        assert not frame_matches([line.replace(key+b'='+old,key+b'='+new)],o,0x2579a1)
    assert not frame_matches([line],o,0x5d359a)
    assert not frame_matches([line[:-1]],o,0x2579a1)
    assert not frame_matches([line],(pid,gen,root,field_hex(0)),0x2579a1)
    print('SPACE133 mixed frame evidence: implicit unique window, exact owner, status, count and colour PASS',flush=True)


def draft_frame(d,start,o,colour):
    catalog_wait_until(d,start,lambda log:frame_matches(log,o,colour),'draft did not render expected logical state')


def launch_draft(d,f,ordinal=None):
    start=len(lines(d));d.click(60,f.h-28);expect(d,start,VIEW+b'START');d.click(100,f.h-138)
    expect(d,start,b'STYLEOS START132 APPS');expect(d,start,b'STYLEOS TEA133 CATALOG ENTRY ordinal='+field_hex(0)+b' ')
    if ordinal is None: keys(d,'up','ret')
    elif ordinal==0: keys(d,'up','up','ret')  # last row is Next, previous is package 0
    else:
        require(ordinal==1,'unexpected dependency fixture ordinal')
        keys(d,'up','ret')
        expect(d,start,b'STYLEOS TEA133 CATALOG ENTRY ordinal='+field_hex(1)+b' ')
        keys(d,'ret')  # start132_key selects row zero after Next
    o=owner(expect(d,start,LAUNCH))
    expect(d,start,b'STYLEOS TEA133 PACKAGE OWNER pid='+o[0]+b' gen='+o[1]+b' root='+o[2]);draft_frame(d,start,o,0x2579a1)
    return o


def edit(d,o,key,colour):
    # The independent app was launched last and has standard bounds (100,80).
    # An explicit click restores focus after the system modal is dismissed.
    start=len(lines(d));d.click(150,145);keys(d,key);draft_frame(d,start,o,colour)


def no_retirement(log,selected):
    for pid,gen,root,window in selected:
        require(not any(l.startswith(b'STYLEOS NATIVE TERMINAL pid='+pid+b' gen='+gen+b' root='+root+b' ') or l==b'STYLEOS TEA69 RETIRED pid='+pid+b' window='+window for l in log),'live member retired')


def rejected_save(d,f,selected):
    select_saved(d,f,True);start=len(lines(d));w=620 if f.w>650 else f.w-24
    d.click((f.w-w)//2+20+(w-48)//4,(f.h-54-438)//2+357)
    expect(d,start,b'STYLEOS SPACE133 CAPTURE RESULT status='+field_hex(8));p,_=result_page(d,start)
    require(p[:3]==(1,1,8),'refusal not presented');log=lines(d)[start:]
    require(not any(l.startswith(b'STYLEOS SPACE133 SAVE CURRENT status='+field_hex(0)) for l in log),'refused save reported success')
    no_retirement(log,selected);keys(d,'esc');select_saved(d,f,True);keys(d,'esc')


def background_save(d,f,selected):
    select_saved(d,f,True);start=len(lines(d));d.click(f.w//2,(f.h-54-438)//2+318)
    expect(d,start,b'STYLEOS SPACE133 BACKGROUND status='+field_hex(0)+b' windows='+field_hex(len(selected)))
    p,_=result_page(d,start);require(p[:3]==(1,1,0),'mixed background failed');keys(d,'esc')
    save_current(d,f,selected,background=True)
    select_saved(d,f,True,True);restore=len(lines(d));keys(d,'ret')
    expect(d,restore,b'STYLEOS SPACE133 FOREGROUND status='+field_hex(0)+b' windows='+field_hex(len(selected)))
    p,_=result_page(d,restore);require(p[:3]==(1,1,0),'mixed foreground failed');keys(d,'esc')
    log=lines(d)[start:];no_retirement(log,selected);require(not any(l.startswith(LAUNCH) for l in log),'background restarted a member')


def image_release(log,o):
    _,gen,root,_=o
    prefix=b'STYLEOS PM132 IMAGE RELEASE root='+root+b' gen='+gen+b' '
    pattern=re.escape(prefix)+rb'pages=(0x[0-9a-f]{16}) before=(0x[0-9a-f]{16}) after=(0x[0-9a-f]{16})'
    hits=[(i,re.fullmatch(pattern,l)) for i,l in enumerate(log) if l.startswith(prefix)]
    if len(hits)!=1 or not hits[0][1]:return None
    i,m=hits[0];pages,before,after=map(lambda x:int(x,16),m.groups())
    pid,gen,root,_=o
    terminal=b'STYLEOS NATIVE TERMINAL pid='+pid+b' gen='+gen+b' root='+root+b' state='+field_hex(4)
    if not pages or before<after or before-after!=pages or terminal not in log[i+1:]:return None
    return i,before,after


def mixed_close_evidence(log,selected,untouched,previous_pages,package):
    # The legacy TEA69/TEA70 reconciliation ledger covers Explorer, not
    # ordinary installed packages. Keep that proof for Explorer, and
    # require the new audited image release for BOTH exact live owners.
    if len(selected)!=2 or package not in selected or selected[0]==selected[1]:return False
    explorer=next(o for o in selected if o!=package)
    if not close_evidence(log,(explorer,),untouched,previous_pages):return False
    if not all(catalog_exit_ready(log,o[0],o[1],o[2],0x3e) for o in selected):return False
    receipts=[image_release(log,o) for o in selected]
    if any(r is None for r in receipts):return False
    first,last=sorted(receipts)
    return first[1]==previous_pages and first[2]==last[1] and last[2]<previous_pages


def mixed_close_contract():
    a=tuple(field_hex(i) for i in (2,22,0xa460000,1))
    b=tuple(field_hex(i) for i in (3,33,0xa4a8000,2))
    def release(o,before,after):
        pid,gen,root,window=o
        return [
            b'STYLEOS TEA70 INPUT-COUNTS pid='+pid+b' gen='+gen+b' kind='+field_hex(1)+b' code='+field_hex(0x3e),
            b'STYLEOS PM132 ROOT RELEASE slot='+field_hex(0)+b' root='+root+b' gen='+field_hex(3)+b' pages='+field_hex(16),
            b'STYLEOS PM132 IMAGE RELEASE root='+root+b' gen='+gen+b' pages='+field_hex(before-after)+b' before='+field_hex(before)+b' after='+field_hex(after),
            b'STYLEOS NATIVE TERMINAL pid='+pid+b' gen='+gen+b' root='+root+b' state='+field_hex(4)]
    def explorer_release(before,after):
        return release(a,before,after)+[b'STYLEOS TEA69 RETIRED pid='+a[0]+b' window='+a[3],
            RESOURCES+b'phase='+field_hex(2)+b' pid='+a[0]+b' pages='+field_hex(after)]
    log=explorer_release(54,18)+release(b,18,0)
    assert mixed_close_evidence(log,(a,b),None,54,b)
    assert mixed_close_evidence(release(b,54,36)+explorer_release(36,0),(a,b),None,54,b)
    for i in range(len(log)):
        assert not mixed_close_evidence(log[:i]+log[i+1:],(a,b),None,54,b)
    assert not mixed_close_evidence(log+[log[-2]],(a,b),None,54,b)
    assert not mixed_close_evidence(log,(a,b),None,55,b)
    for changed in (log[-2].replace(b' gen='+b[1],b' gen='+a[1]),
                    log[-2].replace(b' after='+field_hex(0),b' after='+field_hex(1)),
                    log[-2][:-1]):
        assert not mixed_close_evidence(log[:-2]+[changed,log[-1]],(a,b),None,54,b)
    print('SPACE133 mixed close evidence: exact owners, audited image reductions, legacy Explorer reconciliation, negative cases PASS',flush=True)


def poweroff_mixed(d,f,app):
    start=len(lines(d));d.click(60,f.h-28);expect(d,start,VIEW+b'START')
    power=len(lines(d));keys(d,'up','ret');expect(d,power,b'STYLEOS START132 POWER')
    confirm=len(lines(d));keys(d,'down','ret');expect(d,confirm,VIEW+b'CLOSE_APPS');no_retirement(lines(d)[start:],(app,))
    keys(d,'ret');catalog_wait_until(d,confirm,lambda log:catalog_exit_ready(log,app[0],app[1],app[2],0x3e,require_ack=True),'normal application close missing')
    expect(d,confirm,VIEW+b'POWEROFF');keys(d,'ret')
    require(d.proc.wait(timeout=120)==0 and b'STYLEOS S863 POWEROFF REQUEST Q35' in lines(d)[confirm:],'real mixed guest poweroff missing')


def main(efi,out):
    frame_contract();mixed_close_contract()
    out.mkdir(parents=True,exist_ok=False)
    version=subprocess.check_output(['qemu-system-x86_64','--version'],text=True);require(re.search(r'\bversion 8\.2\.2\b',version),'QEMU 8.2.2 required')
    (out/'qemu-version.log').write_text(version);app=build(out/'fixture');program=helper(out)
    public=out/'public.bin';pkg=out/'system.supdate';disk=out/'installed.raw'
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        key=Path(tmp)/'key.pem';subprocess.run(['openssl','genpkey','-algorithm','ED25519','-out',key],check=True)
        public.write_bytes(raw_public(key));sign(efi,pkg,13226,key)
    install_signed_pool(pkg,public,disk,DISK_BYTES)
    with guest(out/'fresh',disk,True) as d:_,b=fresh(d,True)
    with disk.open('r+b') as f:run_image(program,'put-pool-profile-fixture',f,public,str(app),str(b[1]),app.name)
    with guest(out/'install',disk,True) as d:guest_catalog_install(d,b,True,expected_signed=False)
    verify(program,disk,public,pkg)
    with guest(out/'mixed-live',disk,True) as d:
        f=login(d,b);one=explorer(d,b[1]);other=explorer(d,b[1],True);draft=launch_draft(d,f)
        selected=(one,draft);edit(d,draft,'a',0x426e31);create(d,f,selected)
        edit(d,draft,'b',0x5d359a);edit(d,draft,'d',0x5d359a);rejected_save(d,f,selected)
        edit(d,draft,'r',0x5d359a);save_current(d,f,selected);background_save(d,f,selected)
        saved_at=max(i for i,x in enumerate(lines(d)) if x.startswith(b'STYLEOS SPACE133 SAVED LAYOUT index='+field_hex(0)))
        saved_layout=layout_rows(lines(d)[saved_at:],b'SAVED',2,selected)
        no_retirement(lines(d),(other,));d.screen('mixed-before-poweroff');poweroff_mixed(d,f,draft)
    verify(program,disk,public,pkg)
    with guest(out/'mixed-cold',disk,True) as d:
        f=login(d,b);select_saved(d,f,False);start=len(lines(d));keys(d,'ret')
        expect(d,start,b'STYLEOS SPACE133 RESTORE status='+field_hex(0)+b' windows='+field_hex(2));p,_=result_page(d,start);require(p[:3]==(1,1,0),'mixed cold restore failed')
        restored=[owner(l) for l in lines(d)[start:] if l.startswith(LAUNCH)];require(len(restored)==2,'mixed restore count')
        packages=[o for o in restored if b'STYLEOS TEA133 PACKAGE OWNER pid='+o[0]+b' gen='+o[1]+b' root='+o[2] in lines(d)[start:]]
        require(len(packages)==1,'mixed restore package identity');draft=packages[0];one=next(o for o in restored if o!=draft)
        require(layout_rows(lines(d)[start:],b'RESTORED',2,restored)==saved_layout,'cold restore lost saved window geometry/order/flags')
        draft_frame(d,start,draft,0x5d359a)
        marker=b'STYLEOS SYSTEM EXPLORER RECEIPT pid='+one[0]+b' op='+field_hex(14)+b' status='+field_hex(0)+b' directory='
        require(park_after(d,start,one[0],marker)==marker+field_hex(b[1]),'Explorer restored wrong directory')
        d.screen('mixed-restored');keys(d,'esc')
        save_close(d,f,restored,evidence=lambda log,selected,untouched,before:mixed_close_evidence(log,selected,untouched,before,draft))
        poweroff_desktop(d)
    verify(program,disk,public,pkg)
    print('SPACE133 mixed installed independent application + Explorer, changed unsaved state, refusal, background save, poweroff, cold restore and retirement PASS',flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--efi',type=Path);p.add_argument('--output',type=Path,required=True);p.add_argument('--build-only',action='store_true');a=p.parse_args()
    if a.build_only:build(a.output.resolve())
    else:require(a.efi,'--efi required');main(a.efi.resolve(),a.output.resolve())
