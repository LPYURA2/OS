#!/usr/bin/env python3
"""Negative controls for guest RAM evidence; synthetic receipts, not QEMU."""
import contextlib
import io
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from test_users_guest_132 import (PAGE, MIB, root_lifecycle,
                                  verify_memory_budget, verify_region_access, verify_regions,
                                  single_volume_capacity, pool_sizes, TB_BYTES, verify_claim_accounting, verify_cpu_roster, verify_ap_start, verify_ap_native_returns, verify_native_waves, verify_thread_waves)


def region(index, address):
    return f'STYLEOS PM132 REGION LEASE index=0x{index:x} pa=0x{address:x}'.encode()


class CapacityReceiptTests(unittest.TestCase):
    def setUp(self):
        self.out = contextlib.redirect_stdout(io.StringIO())
        self.out.__enter__()
        self.addCleanup(self.out.__exit__, None, None, None)

    def test_thread_wave_overlap(self):
        header=b"STYLEOS PM132 THREAD WAVE pid=0x12 dispatch=0x40 count=0x2"
        a=b"STYLEOS PM132 THREAD RETURN lane=0x0 tid=0x0 vector=0x50 begin=0x10 end=0x30"
        b=b"STYLEOS PM132 THREAD RETURN lane=0x1 tid=0x1 vector=0x50 begin=0x20 end=0x40"
        verify_thread_waves([header,a,b],2)
        for rows in ([header,a], [header,a,a], [header,a,b.replace(b"tid=0x1",b"tid=0x0")], [header,a,b.replace(b"lane=0x1",b"lane=0x0")], [header,a,b.replace(b"begin=0x20",b"begin=0x30")]):
            with self.assertRaises(RuntimeError):verify_thread_waves(rows,2)

    def test_native_wave_overlap(self):
        header=b"STYLEOS PM132 NATIVE WAVE count=0x8 first=0x1"
        rows=[f"STYLEOS PM132 WAVE RETURN lane=0x{i:x} pid=0x{i+1:x} dispatch=0x{i+1:x} vector=0x50 begin=0x{100+i:x} end=0x{200+i:x}".encode() for i in range(8)]
        verify_native_waves([header,*rows],8)
        for bad in ([header,*rows[:-1]], [header,*rows[:7],rows[0]], [header,*[r.replace(b"end=0xc8",b"end=0x65") for r in rows]], [header,*rows[:7],rows[7].replace(b"pid=0x8",b"pid=0x1")]):
            with self.assertRaises(RuntimeError):verify_native_waves(bad,8)

    def test_budget(self):
        for size in (4096, 6144, 16384, 65536):
            spans = [(MIB, (size - 256) * MIB // PAGE)]
            verify_memory_budget(spans, 0, size)
            with self.assertRaises(RuntimeError):
                verify_memory_budget(spans, 1, size)
        with self.assertRaises(RuntimeError):
            verify_memory_budget([(MIB, 4096 * MIB // PAGE)], 0, 65536)
        with self.assertRaises(RuntimeError):
            verify_memory_budget([(MIB, 4097 * MIB // PAGE)], 0, 4096)
        with self.assertRaises(RuntimeError):
            verify_memory_budget([(MIB, 3000 * MIB // PAGE)], 0, 4096)

    def test_region_access(self):
        spans = [(0x100000, 32), (0x900000000, 32)]
        verify_region_access([region(1, spans[1][0]), region(0, spans[0][0])], spans)
        for lines in ([region(0, spans[0][0])],
                      [region(0, spans[0][0]), region(0, spans[1][0])],
                      [region(0, spans[0][0]), region(1, spans[0][0]+PAGE)],
                      [region(0, spans[0][0]), region(1, spans[1][0]+1)],
                      [region(0, spans[0][0]), region(1, spans[1][0]+32*PAGE)]):
            with self.assertRaises(RuntimeError):
                verify_region_access(lines, spans)

    def test_inventory_and_access_receipts_can_coexist(self):
        spans = [(0x100000, 32), (0x900000000, 32)]
        rows = [b'STYLEOS PM132 REGIONS count=0x2 unmapped-pages=0x0',
                b'STYLEOS PM132 REGION pa=0x100000 pages=0x20',
                b'STYLEOS PM132 REGION pa=0x900000000 pages=0x20',
                b'STYLEOS NATIVE RUNTIME READY slots=0x0 pages=0x40 root=0x121000',
                b'STYLEOS PM132 BOOT TABLES apic=0x120000 apic-pages=0x1 desktop=0x121000 desktop-pages=0x1 pool-end=0x120000',
                b'STYLEOS S842 READY low-table=0x120000 low-used=0x1 end=1',
                b'STYLEOS S850 ROOT detached=0x121000 source=0x120000 used=0x1 end=1',
                region(0, spans[0][0]), region(1, spans[1][0])]
        self.assertEqual(verify_regions(rows, True), spans)
        verify_region_access(rows, spans)
        with self.assertRaises(RuntimeError):
            verify_regions(rows + [b'STYLEOS PM132 REGION malformed'], True)

    def test_single_volume_capacity(self):
        pid=b"0x0000000000000002"
        n=pool_sizes(TB_BYTES)[2][1]*512
        cat=b"STYLEOS S87 CATALOG pid="+pid+b" count=0x0000000000000001"
        def row(values):
            return b"STYLEOS S87 VOLUME pid="+pid+b" "+b" ".join(
                f"{k}=0x{v:016x}".encode() for k,v in zip(
                    ("slot","count","writable","volume","visible","free","largest"),values))
        valid=[0,1,1,n-1024,n,n-8192,n-16384]
        self.assertEqual(single_volume_capacity([cat,row(valid)],pid,TB_BYTES),valid[5])
        for i,v in ((0,1),(1,2),(2,0),(3,n),(4,n-512),(5,n),(6,n),(5,n-8191)):
            bad=valid.copy();bad[i]=v
            with self.assertRaises(RuntimeError):single_volume_capacity([cat,row(bad)],pid,TB_BYTES)
        for lines in ([cat],[row(valid)],[cat.replace(b"0001",b"0002"),row(valid)],[cat,row(valid)+b"extra"]):
            with self.assertRaises(RuntimeError):single_volume_capacity(lines,pid,TB_BYTES)

    def test_ap_native_returns(self):
        def row(lane,pid,dispatch,vector,delta=0):
            base=0x400000003000+lane*9*PAGE
            addr=base+(0 if vector in (128,0x50) else 3*PAGE)+PAGE-16-176+delta
            return f"STYLEOS PM132 AP NATIVE RETURN lane=0x{lane:x} pid=0x{pid:x} dispatch=0x{dispatch:x} vector=0x{vector:x} frame=0x{addr:x}".encode()
        rows=[row(i,9,i+1,128) for i in range(1,8)]
        verify_ap_native_returns(rows,8)
        for bad in (rows[:-1], [rows[0],*rows], [row(1,9,2,128,8),*rows[1:]], [row(1,0,2,128),*rows[1:]], [row(1,9,3,128),*rows[1:]]):
            with self.assertRaises(RuntimeError):verify_ap_native_returns(bad,8)
    def test_installed_ap_receipts(self):
        fw=b"STYLEOS HW132 CPU "+b" ".join(f"{k}=0x{v:016x}".encode() for k,v in (
            ("mp-status",0),("madt-known",1),("madt-ids",1),("live-bsp",1),
            ("enabled",2),("healthy-enabled",2),("madt-enabled",2),("bsp-id",0)))+b" smp=disabled"
        roster=b"STYLEOS PM132 CPU ROSTER count=0x2 bsp=0x0"
        active=b"STYLEOS S851 ACTIVE root=0x1000 gdt=0x2000"
        ap=b"STYLEOS PM132 AP PARKED lane=0x1 id=0x7 root=0x1000"
        done=b"STYLEOS PM132 AP STARTED count=0x2 dispatch=disabled"
        rows=[fw,roster,active,ap,done]
        verify_ap_start(rows,2)
        for bad in (rows[:-1],rows[:3]+[done],rows[:3]+[ap.replace(b"id=0x7",b"id=0x0"),done],rows[:3]+[ap.replace(b"root=0x1000",b"root=0x2000"),done],rows+[ap]):
            with self.assertRaises(RuntimeError):verify_ap_start(bad,2)

    def test_owned_cpu_roster(self):
        fw=b"STYLEOS HW132 CPU "+b" ".join(f"{k}=0x{v:016x}".encode() for k,v in (
            ("mp-status",0),("madt-known",1),("madt-ids",1),("live-bsp",1),
            ("enabled",8),("healthy-enabled",8),("madt-enabled",8),("bsp-id",17)))+b" smp=disabled"
        receipt=b"STYLEOS PM132 CPU ROSTER count=0x8 bsp=0x11"
        self.assertEqual(verify_cpu_roster([fw,receipt]),8)
        for rows in ([fw], [receipt], [fw,receipt,receipt], [fw,receipt.replace(b"0x8",b"0x9")],
                     [fw,receipt.replace(b"0x11",b"0x10")], [fw.replace(b"madt-ids=0x0000000000000001",b"madt-ids=0x0000000000000002"),receipt]):
            with self.assertRaises(RuntimeError):verify_cpu_roster(rows)

    def test_claim_accounting(self):
        start=0x200000;pages=32768;tables=30;auth=16384
        control=1;ledger=(pages-control-tables+256)//257;managed=pages-control-ledger-auth-tables
        extra=0x100000000;epages=16384;el=(epages+256)//257;em=epages-el
        spans=[(start+(control+ledger+auth)*PAGE,managed),(extra+el*PAGE,em)]
        def row(values):
            return b"STYLEOS PM132 CLAIM "+b" ".join(f"{k}=0x{v:x}".encode() for k,v in zip(
                ("pa","pages","control","ledger","auth","tables","managed","unmapped"),values))
        a=[start,pages,control,ledger,auth,tables,managed,0];b=[extra,epages,0,el,0,0,em,0]
        apic=start+(pages-tables)*PAGE
        verify_claim_accounting([row(a),row(b)],spans,0,apic,tables,4096)
        for index,value in ((0,start+PAGE),(1,pages+512),(2,control+1),(3,ledger+1),(4,0),(5,tables-1),(6,managed-1),(7,1)):
            bad=a.copy();bad[index]=value
            with self.assertRaises(RuntimeError):verify_claim_accounting([row(bad),row(b)],spans,0,apic,tables,4096)
        with self.assertRaises(RuntimeError):verify_claim_accounting([row(a),row(b),row(b)],spans,0,apic,tables,4096)
        with self.assertRaises(RuntimeError):verify_claim_accounting([row(a)],spans,0,apic,tables,4096)
        with self.assertRaises(RuntimeError):verify_claim_accounting([row(a),row(b)],spans,0,apic,tables,64)
        lost=[extra,epages,0,0,0,0,0,epages]
        verify_claim_accounting([row(a),row(lost)],spans[:1],epages,apic,tables,4096)
        with self.assertRaises(RuntimeError):verify_claim_accounting([row(a),row(lost)],spans[:1],0,apic,tables,4096)

    def test_root_above_32(self):
        root = 0x900000000
        lease = f'slot=0x0 root=0x{root:x} gen=0x1 pages=0x2f'.encode()
        lines = [b'STYLEOS PM132 ROOT ACQUIRE '+lease,
                 b'STYLEOS PM132 ROOT-RECEIPTS capacity=0x1',
                 f'STYLEOS TEA69 LAUNCHED pid=0x1 gen=0x1 root=0x{root:x}'.encode(),
                 b'STYLEOS PM132 ROOT RELEASE '+lease,
                 b'STYLEOS PM132 ROOT-RECEIPTS capacity=0x0']
        self.assertEqual(root_lifecycle(lines, 1, [(root, 48)]), (1, 1))
        with self.assertRaises(RuntimeError):
            root_lifecycle(lines, 1, [(root, 46)])
        with self.assertRaises(RuntimeError):
            root_lifecycle(lines[:-2], 1, [(root, 48)])
        with self.assertRaises(RuntimeError):
            root_lifecycle(lines, 1, [(root+PAGE, 48)])


if __name__ == '__main__':
    unittest.main()
