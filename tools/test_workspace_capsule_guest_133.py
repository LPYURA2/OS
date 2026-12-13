#!/usr/bin/env python3
"""Production UI workspace Capsule crossing two independent installed disks.
Only the user-produced capsule crosses installations; no test kernel mode.
"""
import argparse
import hashlib
import re
import struct
import subprocess
import tempfile
import time
from pathlib import Path

from install_stylefs import helper, install_signed_pool, run_image
from sign_installed_generation import sign
from system_update import raw_public
from test_users_guest_132 import (DISK_BYTES, fresh, guest, guest_catalog_install,
    guest_capsule_import, keys, require, verify, catalog_wait_until, catalog_fixture)
from test_space_lifecycle_guest_133 import (LAUNCH, lines, field_hex, owner,
    expect, park_after, explorer, login, create, select_saved, presented, result_page,
    save_close, poweroff_live_desktop, layout_rows)
from test_space_mixed_guest_133 import (build, launch_draft, edit, draft_frame,
    no_retirement, poweroff_mixed, mixed_close_evidence)

PAGE=b'STYLEOS CAPSULE133 EXPORT PAGE token='
COMMIT=b'STYLEOS CAPSULE133 USER EXPORT status='
ACTION=b'STYLEOS SPACE133 CAPSULE ACTION '
PREPARE=b'STYLEOS SPACE133 CAPSULE PREPARE '
PROJECT='000-project.txt'
PAYLOAD=b'Workspace project data, exact cold transfer.\n'
PROTECTED=((1,'prefs',b'Portable preferences: emerald\n'),(2,'active',b'Portable active document\n'))


def workspace_page(d,start,prefix):
    # Fail on an actual backend refusal rather than waiting two minutes
    # for a page that cannot be presented. Retain exact stage evidence.
    def terminal(log):
        for line in log:
            if line.startswith((ACTION,PREPARE)):
                status=re.search(rb' status=(0x[0-9a-f]{16})',line)
                require(status,'malformed workspace operation receipt')
                require(status[1]==field_hex(0),'workspace operation refused: '+line.decode())
        return any(line.startswith(prefix) for line in log)
    try:
        catalog_wait_until(d,start,terminal,'missing '+repr(prefix))
    except RuntimeError:
        print('\n'.join(x.decode(errors='replace') for x in lines(d)[start:] if x.startswith((ACTION,PREPARE,PAGE))),flush=True)
        d.screen('workspace-export-refusal')
        raise
    return next(line for line in lines(d)[start:] if line.startswith(prefix))


def exact_destination(d,start,marker,profile,name=b'workspace.capsule'):
    expected=marker+b' parent='+field_hex(profile)+b' length='+field_hex(len(name))+b' sha512='+hashlib.sha512(name).hexdigest().encode()
    actual=expect(d,start,marker)
    require(actual==expected,'wrong exact capsule destination: '+repr(actual))
    print(actual.decode(),flush=True)


def export(d,f,profile,package_count=1,protected=False):
    select_saved(d,f,False)
    y=(f.h-54-438)//2+82+18
    x=f.w//2-100
    d.move(x,y)
    before=len(lines(d))
    for down in (True,False):
        d.call('input-send-event',events=[{'type':'btn','data':{'button':'right','down':down}}])
        time.sleep(.1)
    presented(d,before)
    d.screen('space-context')
    d.click(x+30,y+20)
    d.screen('space-capsule-summary')
    # No manual file selection: the independent app declares its required
    # profile document via the public SDK. Verify exact bytes after export.
    # Acknowledge each actual name-editor operation before sending the
    # next key. A dropped event must fail at the editor, not at disk extraction.
    draft=b''
    # Exercise clear, append, erase and retype. Prove every accepted prefix
    # rather than inferring the name from a count of successful commands.
    inputs=[('f2',2,8),('ctrl-a',10,8)]+[(ch,9,8) for ch in 'workx']+[('backspace',11,8)]+[(ch,9,8) for ch in 'space']+[('ret',8,1)]
    for key,action,screen in inputs:
        start=len(lines(d));keys(d,key)
        receipt=workspace_page(d,start,ACTION+b'action='+field_hex(action)+b' screen='+field_hex(screen))
        require(b' status='+field_hex(0)+b' ' in receipt,'name editor rejected input')
        if action==10: draft=b''
        elif action==9: draft+=key.encode('ascii')
        elif action==11: draft=draft[:-1]
        if action in (9,10,11):
            exact_destination(d,start,b'STYLEOS SPACE133 CAPSULE NAME DRAFT',profile,draft)
    require(draft==b'workspace','incorrect test name')
    exact_destination(d,before,b'STYLEOS SPACE133 CAPSULE NAME ACCEPTED',profile)
    start=len(lines(d));keys(d,'ctrl-ret')
    first=workspace_page(d,start,PAGE)
    m=re.fullmatch(re.escape(PAGE)+rb'(0x[0-9a-f]{16}) record=0x0000000000000000 offset=0x0000000000000000',first)
    require(m,'missing first workspace export page')
    token=m[1]
    # destination filename, folder, two windows (root + exact .tea identity),
    # one package, one data file. The order of the two windows is not assumed.
    # Exactly one filename, one destination, two windows, one exact
    # package and one required project file. The package key is 68 bytes.
    # Window order may differ, so verify the offsets per record separately.
    pages=[first]
    detail=b'STYLEOS SPACE133 CAPSULE EXPORT REVIEW token='+token
    count=5+package_count+(2 if protected else 0)
    page_count=7+3*package_count+(6 if protected else 0)
    for page in range(page_count):
        exact=expect(d,before,detail+b' record='+pages[-1].split(b' record=')[1]+b' ')
        require(b' count='+field_hex(count)+b' ' in exact,'wrong inventory: '+repr(exact))
        print('workspace export page',page,exact.decode(),flush=True)
        if page==page_count-1:
            require(exact.endswith(b'last='+field_hex(1)),'expected final review')
            break
        require(exact.endswith(b'last='+field_hex(0)),'review ended before all records')
        start=len(lines(d));keys(d,'ctrl-ret')
        require(not any(l.startswith(COMMIT) for l in lines(d)),'premature approval')
        keys(d,'right')
        next_page=workspace_page(d,start,PAGE+token)
        require(next_page not in pages,'duplicate review page')
        pages.append(next_page)
    observed={}
    for line in pages:
        match=re.fullmatch(re.escape(PAGE+token)+rb' record=(0x[0-9a-f]{16}) offset=(0x[0-9a-f]{16})',line)
        require(match,'malformed exact review receipt')
        record,offset=(int(x,16) for x in match.groups());observed.setdefault(record,[]).append(offset)
    require(set(observed)==set(range(count)) and observed[0]==observed[1]==observed[4+package_count]==[0] and
            all(observed[i]==[0,32,64] for i in range(4,4+package_count)) and
            all(observed[i]==[0,32,64] for i in range(5+package_count,count)) and
            sorted((observed[2],observed[3]))==[[0],[0,32,64]],'wrong exact review pagination')
    d.screen('space-export-final')
    start=len(lines(d));keys(d,'ctrl-ret')
    def committed(log):
        for line in log:
            if line.startswith(COMMIT):
                require(line==COMMIT+field_hex(0),'workspace export commit refused: '+repr(line))
                return True
        return False
    catalog_wait_until(d,start,committed,'missing workspace export commit')
    exact_destination(d,start,b'STYLEOS SPACE133 CAPSULE PUBLISHED',profile)
    published=expect(d,start,b'STYLEOS SPACE133 CAPSULE PUBLISHED ROW ')
    require(all(int(value,16)>0 for value in re.findall(rb'0x[0-9a-f]{16}',published)),'invalid publication receipt')
    print(published.decode(),flush=True)
    d.screen('space-export-success');keys(d,'esc')


def verify_capsule(path,app,saved_layout,dependency=None,protected=False):
    blob=path.read_bytes()
    package=app.read_bytes()
    require(len(blob)>192 and blob[:8]==b'STYCAP04','wrong workspace envelope')
    version,arch,manifest,body=struct.unpack_from('<IIQQ',blob,8)
    require((version,arch,body)==(4,0x8664,len(blob)-192),'wrong envelope size/version')
    require(hashlib.sha512(blob[160:-32]).digest()==blob[32:96],'wrong payload digest')
    with tempfile.TemporaryDirectory() as tmp:
        p=Path(tmp)
        (p/'key.der').write_bytes(bytes.fromhex('302a300506032b6570032100')+blob[-32:])
        (p/'message').write_bytes(blob[:96]);(p/'sig').write_bytes(blob[96:160])
        subprocess.run(['openssl','pkeyutl','-verify','-pubin','-keyform','DER','-inkey',p/'key.der','-rawin','-in',p/'message','-sigfile',p/'sig'],check=True)
    m=blob[160:160+manifest]
    require(m[:8]==b'STYPGM02','wrong group version')
    n,p,d,w=struct.unpack_from('<QQQQ',m,8)
    packages=[package] if dependency is None else [package,dependency.read_bytes()]
    packages.sort(key=lambda raw:hashlib.sha256(raw).digest())
    require((n,p,d,w)==(9,len(packages),3 if protected else 1,2) and m[40:49]==b'workspace','wrong group inventory')
    at=49
    for raw in packages:
        require(m[at:at+32]==hashlib.sha256(raw).digest() and struct.unpack_from('<Q',m,at+32)[0]==len(raw),'wrong installed package')
        at+=40
    app_index=packages.index(package)+1
    files=[(0,0,PROJECT,PAYLOAD)]
    if protected:files.extend((app_index,area,name,raw) for area,name,raw in PROTECTED)
    for owner_id,area,name,raw in files:
        parent,kind,n,sz=struct.unpack_from('<QIIQ',m,at)
        require(parent==0 and kind!=0 and sz==len(raw) and m[at+24:at+88]==hashlib.sha512(raw).digest(),'wrong file record')
        require(struct.unpack_from('<QI',m,at+88)==(owner_id,area) and m[at+100:at+100+n]==name.encode(),'wrong exact scoped path')
        at+=100+n
    window_pages=[]
    seen=set();layout=[]
    for index in range(w):
        kind,flags,x,y,width,height,pkg,schema,sz=struct.unpack_from('<IIiiiiQQQ',m,at)
        state=m[at+48:at+48+sz];at+=48+sz
        require(width>0 and height>0 and kind not in seen,'wrong window inventory')
        seen.add(kind);layout.append((flags,x,y,width,height))
        if kind==1:
            require(pkg==0 and schema==1 and not state,'wrong Explorer root state')
            window_pages.append((index+1,0))
        else:
            if protected:
                expected_state=b'STYREF02'+struct.pack('<I',3)
                for _,area,name,_ in files:
                    raw=name.encode();expected_state+=struct.pack('<IIH',area,len(raw)+2,len(raw))+raw
                expected_state+=struct.pack('<I',2)
            elif dependency is None:
                expected_state=b'STYREF01'+struct.pack('<IIH',1,17,15)+PROJECT.encode()+struct.pack('<I',2)
            else:
                raw=dependency.read_bytes()
                expected_state=b'STYREF03'+struct.pack('<II',1,1)+hashlib.sha256(raw).digest()+struct.pack('<QIIH',len(raw),0,17,15)+PROJECT.encode()+struct.pack('<I',2)
            require(kind==2 and pkg==app_index and schema==((1<<63)|(1<<62)|1) and state==expected_state,'wrong required-file/dependency draft')
            window_pages.extend((index+1,offset) for offset in (0,32,64))
    require(seen=={1,2} and at==len(m),'wrong manifest boundaries')
    require(layout==saved_layout,'export lost latest saved geometry/order/flags')
    require(blob[160+manifest:-32]==b''.join(packages)+b''.join(raw for _,_,_,raw in files),'wrong exact payload bytes')
    print('SPACE133 capsule independent exact package(s), draft, file, manifest and signature PASS',flush=True)
    return tuple(window_pages+[(i,offset) for i in range(3,3+p) for offset in (0,32,64)]+[(3+p+i,0) for i in range(len(files))])


def assert_package_identity(d,start,o,app):
    raw=app.read_bytes()
    marker=b'STYLEOS TEA133 PACKAGE IDENTITY pid='+o[0]+b' gen='+o[1]+b' root='+o[2]+b' bytes='+field_hex(len(raw))+b' sha256='+hashlib.sha256(raw).hexdigest().encode()
    require(expect(d,start,marker)==marker,'wrong exact running package identity')


def read_restored_protected(d,o):
    # Ordinary SDK calls by the actual restored package. Cancel one request,
    # approve fresh requests for settings and data, verify exact owner receipts
    # and frames produced only after the app compares bytes and untouched tail.
    identity=b' pid='+o[0]+b' gen='+o[1]+b' root='+o[2]
    shown=b'STYLEOS CAPSULE133 REVIEW SHOWN id='
    for key,approve,raw,colour in [('c',False,b'',0x367aa2),
                                  ('c',True,PROTECTED[0][2],0x57b675),
                                  ('v',True,PROTECTED[1][2],0x75b675)]:
        start=len(lines(d));d.click(150,145);keys(d,key)
        line=expect(d,start,shown)
        match=re.fullmatch(re.escape(shown)+rb'([0-9]+) page=0 last=1',line)
        require(match,'protected read review not rendered')
        token=match[1]
        keys(d,'ret')
        require(not any(l.startswith(b'STYLEOS CAPSULE133 DECISION id='+token+b' ') for l in lines(d)[start:]),'plain Enter approved protected read')
        keys(d,'ctrl-ret' if approve else 'esc')
        expect(d,start,b'STYLEOS CAPSULE133 DECISION id='+token+f' approve={int(approve)} status=0'.encode())
        marker=b'STYLEOS CAPSULE133 WIRE TAKE'+identity+b' request='+field_hex(int(token))+b' status='+field_hex(0 if approve else 8)+b' bytes='+field_hex(len(raw))
        require(expect(d,start,marker)==marker,'wrong protected read receipt')
        draft_frame(d,start,o,colour)
    print('SPACE133 restored exact owner SDK settings/data read, refusal and output tail PASS',flush=True)


def main(efi,out,with_dependency=False,protected=False):
    out.mkdir(parents=True,exist_ok=False)
    version=subprocess.check_output(['qemu-system-x86_64','--version'],text=True)
    require(re.search(r'\bversion 8\.2\.2\b',version),'QEMU 8.2.2 required')
    (out/'qemu-version.log').write_text(version)
    dependency=out/'000-dependency.tea' if with_dependency else None
    if dependency is not None:catalog_fixture(out,dependency)
    app=build(out/'fixture',required_project=True,dependency=dependency,protected=protected);program=helper(out)
    packages=[app] if dependency is None else [app,dependency]
    def verify_installed(disk,user):
        with disk.open('rb') as f:
            for item in packages:
                name=f'{user[0]:016x}-{user[1]:016x}/{hashlib.sha256(item.read_bytes()).hexdigest()}.tea'
                run_image(program,'check-pool-installed-app',f,public,str(item),str(user[1]),name)
    public=out/'public.bin';pkg=out/'system.supdate'
    with tempfile.TemporaryDirectory(dir=out) as tmp:
        key=Path(tmp)/'key.pem';subprocess.run(['openssl','genpkey','-algorithm','ED25519','-out',key],check=True)
        public.write_bytes(raw_public(key));sign(efi,pkg,13226,key)
    source=out/'source.raw';dest=out/'destination.raw'
    install_signed_pool(pkg,public,source,DISK_BYTES);install_signed_pool(pkg,public,dest,DISK_BYTES)
    require(not source.samefile(dest),'independent installations required')
    with guest(out/'source-fresh',source,True) as d:_,sb=fresh(d,True)
    with guest(out/'destination-fresh',dest,True) as d:_,db=fresh(d,True)
    if dependency is not None:
        with source.open('r+b') as f:run_image(program,'put-pool-profile-fixture',f,public,str(dependency),str(sb[1]),dependency.name)
        with guest(out/'source-dependency-install',source,True) as d:guest_catalog_install(d,sb,True,expected_signed=False)
    with source.open('r+b') as f:run_image(program,'put-pool-profile-fixture',f,public,str(app),str(sb[1]),app.name)
    with guest(out/'source-install',source,True) as d:guest_catalog_install(d,sb,True,expected_signed=False)
    verify_installed(source,sb)
    def protected_fixture(disk,user,put=False,received=False):
        if not protected:return
        name=f'{user[0]:016x}-{user[1]:016x}/{hashlib.sha256(app.read_bytes()).hexdigest()}.tea'
        items=[('settings/prefs',PROTECTED[0][2]),('data/active',PROTECTED[1][2]),('data/unselected',b'Unselected private fixture\n')]
        with disk.open('r+b' if put else 'rb') as f:
            for suffix,raw in items:
                fixture=out/('state-'+suffix.replace('/','-'))
                fixture.write_bytes(raw)
                expected='-' if received and suffix=='data/unselected' else str(fixture)
                run_image(program,'put-pool-protected-space-fixture' if put else 'check-pool-protected-space-fixture',f,public,expected,str(user[1]),name+'/'+suffix)
    protected_fixture(source,sb,put=True)
    protected_fixture(source,sb)
    project=out/PROJECT;project.write_bytes(PAYLOAD)
    # STYREF01 names the profile root, not the Downloads folder used by the
    # ordinary package-install fixture. Verify the precise root path and bytes.
    with source.open('r+b') as f:run_image(program,'put-pool-profile-root-fixture',f,public,str(project),str(sb[1]),PROJECT)
    root_check=out/'source-project-before.txt'
    with source.open('rb') as f:run_image(program,'extract-pool-profile-root-file',f,public,str(root_check),str(sb[1]),PROJECT)
    require(root_check.read_bytes()==PAYLOAD,'source profile root project differs')
    with guest(out/'source-export',source,True) as d:
        f=login(d,sb);one=explorer(d,sb[1]);other=explorer(d,sb[1],True);draft=launch_draft(d,f,None if dependency is None else sorted(packages,key=lambda x:hashlib.sha256(x.read_bytes()).digest()).index(app))
        assert_package_identity(d,0,draft,app)
        edit(d,draft,'a',0x426e31);create(d,f,(one,draft))
        edit(d,draft,'b',0x5d359a);start=len(lines(d))
        save_close(d,f,(one,draft),other,evidence=lambda log,selected,untouched,before:mixed_close_evidence(log,selected,untouched,before,draft))
        saved_layout=layout_rows(lines(d)[start:],b'SAVED',2,(one,draft))
        start=len(lines(d));export(d,f,sb[1],len(packages),protected);no_retirement(lines(d)[start:],(other,))
        poweroff_live_desktop(d,f,(other,))
    verify(program,source,public,pkg)
    source_after=out/'source-project-after.txt'
    with source.open('rb') as f:run_image(program,'extract-pool-profile-root-file',f,public,str(source_after),str(sb[1]),PROJECT)
    require(source_after.read_bytes()==PAYLOAD,'export changed original project')
    capsule=out/'000-0.capsule'
    with source.open('rb') as f:run_image(program,'extract-pool-profile-root-file',f,public,str(capsule),str(sb[1]),'workspace.capsule')
    protected_fixture(source,sb)
    pages=verify_capsule(capsule,app,saved_layout,dependency,protected)
    with dest.open('r+b') as f:
        run_image(program,'absent-pool-profile-root-file',f,public,'-',str(db[1]),PROJECT)
        for item in packages:
            run_image(program,'absent-pool-profile-root-file',f,public,'-',str(db[1]),item.name)
        run_image(program,'put-pool-profile-fixture',f,public,str(capsule),str(db[1]),capsule.name)
    with guest(out/'destination-import',dest,True) as d:
        guest_capsule_import(d,db,True,review_pages=pages)
        if protected:
            log=lines(d)
            prefix=b'STYLEOS SPACE133 IMPORT SCOPE token='
            scope=[re.fullmatch(re.escape(prefix)+rb'(0x[0-9a-f]{16}) record=(0x[0-9a-f]{16}) offset=(0x[0-9a-f]{16}) owner=(0x[0-9a-f]{16}) area=(0x[0-9a-f]{16}) sha256=([0-9a-f]{64})',l) for l in log if l.startswith(prefix)]
            require(len(scope)==3 and all(scope),'wrong rendered data scope inventory')
            require(len({m[1] for m in scope})==1,'mixed import scope tokens')
            digest=hashlib.sha256(app.read_bytes()).hexdigest().encode()
            require([(int(m[2],16),int(m[3],16),int(m[4],16),int(m[5],16),m[6]) for m in scope]==[(4,0,0,0,b'0'*64),(5,0,1,1,digest),(6,0,1,2,digest)],'wrong rendered data owner or area')
            print('SPACE133 actual rendered import scope and exact owner identity PASS',flush=True)
        expect(d,0,b'STYLEOS SPACE133 CAPSULE IMPORT status='+field_hex(0)+b' created='+field_hex(3 if protected else 1)+b' installed='+field_hex(len(packages))+b' published='+field_hex(1))
    verify(program,dest,public,pkg)
    verify_installed(dest,db)
    protected_fixture(dest,db,received=True)
    received=out/'received.txt'
    with dest.open('rb') as f:run_image(program,'extract-pool-profile-root-file',f,public,str(received),str(db[1]),PROJECT)
    require(received.read_bytes()==PAYLOAD,'destination project differs')
    with guest(out/'destination-restore',dest,True) as d:
        f=login(d,db);select_saved(d,f,False);start=len(lines(d));keys(d,'ret')
        expect(d,start,b'STYLEOS SPACE133 RESTORE status='+field_hex(0)+b' windows='+field_hex(2))
        p,_=result_page(d,start);require(p[:3]==(1,1,0),'cold restore failed')
        restored=[owner(l) for l in lines(d)[start:] if l.startswith(LAUNCH)]
        require(len(restored)==2,'wrong restored window count')
        require(layout_rows(lines(d)[start:],b'RESTORED',2,restored)==saved_layout,'destination lost last closed window layout')
        package_windows=[o for o in restored if b'STYLEOS TEA133 PACKAGE OWNER pid='+o[0]+b' gen='+o[1]+b' root='+o[2] in lines(d)[start:]]
        require(len(package_windows)==1,'missing exact installed package owner')
        draft=package_windows[0];one=next(o for o in restored if o!=draft)
        assert_package_identity(d,start,draft,app)
        draft_frame(d,start,draft,0x5d359a)
        marker=b'STYLEOS SYSTEM EXPLORER RECEIPT pid='+one[0]+b' op='+field_hex(14)+b' status='+field_hex(0)+b' directory='
        require(park_after(d,start,one[0],marker)==marker+field_hex(db[1]),'wrong restored destination directory')
        d.screen('destination-restored');keys(d,'esc')
        if protected:read_restored_protected(d,draft)
        poweroff_mixed(d,f,draft)
    verify(program,dest,public,pkg)
    verify_installed(dest,db)
    protected_fixture(dest,db,received=True)
    if protected:print('SPACE133 protected settings/data exact cold transfer; unselected data absent PASS',flush=True)
    print('SPACE133 independent installed workspace capsule: actual export, file-only transfer, import, cold draft restore PASS',flush=True)
    if dependency is not None:
        print('SPACE133 declared dependency without a window: exact source/destination package bytes, two restored windows only PASS',flush=True)


if __name__=='__main__':
    p=argparse.ArgumentParser();p.add_argument('--efi',type=Path,required=True);p.add_argument('--output',type=Path,required=True)
    variants=p.add_mutually_exclusive_group()
    variants.add_argument('--with-dependency',action='store_true')
    variants.add_argument('--with-protected',action='store_true')
    a=p.parse_args();main(a.efi.resolve(),a.output.resolve(),a.with_dependency,a.with_protected)
