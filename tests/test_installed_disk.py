"""Exercise on-disk GPT/StyleFS validation, including independent valid replicas."""
import ctypes as C
from pathlib import Path
import struct
import subprocess
import sys
import tempfile
import unittest
import uuid
import zlib

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import install_stylefs as install

Byte = C.c_uint8
U64 = C.c_uint64
Read = C.CFUNCTYPE(C.c_bool, C.c_void_p, U64, C.POINTER(Byte))


class Part(C.Structure):
    _fields_ = [("first", U64), ("sectors", U64), ("id", Byte*16)]


class Disk(C.Structure):
    _fields_ = [("id", Byte*16), ("part", Part*5), ("redundant", C.c_bool)]


class PoolDisk(C.Structure):
    _fields_ = [("id", Byte*16), ("part", Part*3), ("redundant", C.c_bool)]


class SharedDisk(C.Structure):
    _fields_ = [("id", Byte*16), ("part", Part)]


class Geometry(C.Structure):
    _fields_ = [(name, U64) for name in ("start","sectors","dir","inode","data_start")]


class InstalledDisk(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.work = tempfile.TemporaryDirectory()
        path = Path(cls.work.name) / "layout.so"
        subprocess.run(["cc","-std=c11","-Wall","-Wextra","-Werror","-fPIC","-shared",
                        "-I",ROOT/"include",ROOT/"kernel/installed_disk.c","-o",path],check=True)
        cls.lib=C.CDLL(str(path))
        cls.lib.installed_disk_open.argtypes=[Read,C.c_void_p,U64,C.POINTER(Disk)]
        cls.lib.installed_disk_open.restype=C.c_bool
        cls.lib.installed_pool_open.argtypes=[Read,C.c_void_p,U64,C.POINTER(PoolDisk)]
        cls.lib.installed_pool_open.restype=C.c_bool
        cls.lib.installed_shared_open.argtypes=[Read,C.c_void_p,U64,C.POINTER(SharedDisk)]
        cls.lib.installed_shared_open.restype=C.c_bool
        cls.lib.installed_volume_open.argtypes=[Read,C.c_void_p,C.POINTER(Part),C.POINTER(Geometry),C.POINTER(C.c_bool)]
        cls.lib.installed_volume_open.restype=C.c_bool

    @classmethod
    def tearDownClass(cls):
        cls.work.cleanup()

    def setUp(self):
        self.image=tempfile.TemporaryFile()
        self.addCleanup(self.image.close)
        self.size=3<<40  # GPT positions exceed 32 bits; no file payload is implied.
        self.count=self.size//512
        self.parts=install.sizes(self.size,600000,600000)
        self.ids=[uuid.uuid4() for _ in self.parts]
        self.diskid=uuid.uuid4()
        self.image.truncate(self.size)
        self.table()
        self.first,self.length=self.parts[-1]
        self.header=install.geometry_sector(self.length,self.ids[-1])
        self.write(self.first,self.header*2)
        self.reads=[]
        def read(ctx,lba,out):
            self.reads.append(lba)
            if lba>=self.count:
                return False
            data=self.get(lba)
            C.memmove(out,data,512)
            return len(data)==512
        self.read=Read(read)
        self.disk=Disk()
        self.geo=Geometry()
        self.red=C.c_bool()

    def table(self):
        install.partition_table(self.image,self.count,self.diskid,self.parts,self.ids)

    def write(self,lba,data):
        self.image.seek(lba*512)
        self.image.write(data)

    def get(self,lba):
        self.image.seek(lba*512)
        return self.image.read(512)

    def open_disk(self):
        return self.lib.installed_disk_open(self.read,None,self.count,C.byref(self.disk))

    def volume(self):
        return self.lib.installed_volume_open(self.read,None,C.byref(self.disk.part[4]),C.byref(self.geo),C.byref(self.red))

    def test_real_geometry_and_bounded_reads(self):
        self.assertTrue(self.open_disk())
        self.assertTrue(self.disk.redundant)
        self.assertEqual(self.disk.part[4].sectors,self.length)
        self.assertEqual(set(self.reads),set(range(34))|set(range(self.count-33,self.count)))
        self.reads.clear()
        self.assertTrue(self.volume())
        self.assertEqual(self.reads,[self.first,self.first+1])
        self.assertEqual((self.geo.start,self.geo.sectors,self.red.value),(2,self.length-2,True))

    def test_primary_and_backup_separately(self):
        for lba in (1,self.count-1,2,self.count-33):
            with self.subTest(lba=lba):
                old=self.get(lba)
                self.write(lba,bytes(512))
                self.assertTrue(self.open_disk())
                self.assertFalse(self.disk.redundant)
                self.write(lba,old)
        self.write(1,bytes(512))
        self.write(self.count-1,bytes(512))
        self.assertFalse(self.open_disk())

    def test_conflicting_valid_tables(self):
        old=self.get(1)
        self.diskid=uuid.uuid4()
        self.table()
        self.write(1,old)
        self.assertFalse(self.open_disk())

    def test_overlap_duplicate_id_and_moved_reserve(self):
        self.parts[3]=self.parts[2]
        self.table()
        self.assertFalse(self.open_disk())
        self.parts=install.sizes(self.size,600000,600000)
        self.ids[4]=self.ids[2]
        self.table()
        self.assertFalse(self.open_disk())
        self.ids[4]=uuid.uuid4()
        a,b=self.parts[3];self.parts[3]=(a,b-1)
        self.table()
        self.assertFalse(self.open_disk())

    def test_hybrid_mbr_and_media_size(self):
        mbr=bytearray(self.get(0))
        self.assertEqual(struct.unpack_from("<I",mbr,458)[0],0xffffffff)
        mbr[466]=0x83
        self.write(0,mbr)
        self.assertFalse(self.open_disk())
        self.table()
        self.count-=1
        self.assertFalse(self.open_disk())

    def test_lost_one_or_both_geometry_headers(self):
        self.assertTrue(self.open_disk())
        self.write(self.first,bytes(512))
        self.assertTrue(self.volume());self.assertFalse(self.red.value)
        self.write(self.first+1,bytes(512))
        self.assertFalse(self.volume())

    def test_geometry_identity_and_conflict(self):
        self.assertTrue(self.open_disk())
        h=install.geometry_sector(self.length,self.ids[2])
        self.write(self.first,h*2)
        self.assertFalse(self.volume())
        self.write(self.first,self.header)
        h=bytearray(self.header)
        struct.pack_into("<Q",h,40,2)
        struct.pack_into("<I",h,64,0)
        struct.pack_into("<I",h,64,zlib.crc32(h))
        self.write(self.first+1,h)
        self.assertFalse(self.volume())

    def test_regions_cannot_escape(self):
        self.assertTrue(self.open_disk())
        h=bytearray(self.header)
        struct.pack_into("<Q",h,24,2**64-14)
        struct.pack_into("<I",h,64,0)
        struct.pack_into("<I",h,64,zlib.crc32(h))
        self.write(self.first,h*2)
        self.assertFalse(self.volume())

    def test_single_pool_layout(self):
        parts=install.pool_sizes(self.size)
        ids=[uuid.uuid4() for _ in parts]
        install.partition_table(self.image,self.count,self.diskid,parts,ids,pool=True)
        p=PoolDisk()
        def admitted():
            return self.lib.installed_pool_open(self.read,None,self.count,C.byref(p))
        self.assertTrue(admitted())
        self.assertTrue(p.redundant)
        self.assertEqual(p.part[2].first,parts[2][0])
        self.assertEqual(p.part[2].sectors,parts[2][1])
        self.assertEqual(sum(n for _,n in parts),self.count-33-parts[0][0])
        self.assertFalse(self.open_disk())
        self.write(1,bytes(512))
        self.assertTrue(admitted());self.assertFalse(p.redundant)
        install.partition_table(self.image,self.count,self.diskid,parts,ids,pool=True)
        original=self.get(1)
        install.partition_table(self.image,self.count,uuid.uuid4(),parts,ids,pool=True)
        self.write(1,original)
        self.assertFalse(admitted())
        first,count=parts[2]
        install.partition_table(self.image,self.count,self.diskid,parts[:2]+[(first,count-1)],ids,pool=True)
        self.assertFalse(admitted())  # hidden tail reservation forbidden
        install.partition_table(self.image,self.count,self.diskid,parts[:2]+[(first+2048,count-2048)],ids,pool=True)
        self.assertFalse(admitted())  # gap after CONTROL forbidden
        self.table()
        self.assertFalse(admitted())  # old layout cannot silently become the pool
        with self.assertRaises(ValueError):
            install.pool_sizes(512)

    def test_shared_data_exact_geometry_and_no_system_fallback(self):
        parts = install.shared_data_sizes(self.size)
        ident = uuid.uuid4()
        shared = SharedDisk()
        def admitted():
            return self.lib.installed_shared_open(self.read,None,self.count,C.byref(shared))
        self.assertFalse(admitted())  # legacy system partitions
        pool = install.pool_sizes(self.size)
        install.partition_table(self.image,self.count,self.diskid,pool,[uuid.uuid4() for _ in pool],pool=True)
        self.assertFalse(admitted())  # another system's signed-pool layout
        install.partition_table(self.image,self.count,self.diskid,parts,[ident],shared=True)
        self.reads.clear()
        self.assertTrue(admitted())
        self.assertEqual(bytes(shared.id),self.diskid.bytes_le)
        self.assertEqual(bytes(shared.part.id),ident.bytes_le)
        self.assertEqual((shared.part.first,shared.part.sectors),parts[0])
        self.assertEqual(set(self.reads),set(range(34))|set(range(self.count-33,self.count)))
        self.assertFalse(self.open_disk())
        self.assertFalse(self.lib.installed_pool_open(self.read,None,self.count,C.byref(PoolDisk())))
        header = install.geometry_sector(parts[0][1],ident)
        self.write(parts[0][0],header*2)
        self.assertTrue(self.lib.installed_volume_open(self.read,None,C.byref(shared.part),C.byref(self.geo),C.byref(self.red)))
        self.assertTrue(self.red.value)
        original = self.get(1)
        self.write(1,bytes(512)); self.assertFalse(admitted())
        self.write(1,original); self.assertTrue(admitted())
        install.partition_table(self.image,self.count,uuid.uuid4(),parts,[ident],shared=True)
        self.write(1,original); self.assertFalse(admitted())  # conflicting valid replicas
        first,count = parts[0]
        for malformed in ([(first,count-1)],[(first+2048,count-2048)]):
            install.partition_table(self.image,self.count,self.diskid,malformed,[ident],shared=True)
            self.assertFalse(admitted())
        install.partition_table(self.image,self.count,self.diskid,parts,[self.diskid],shared=True)
        self.assertFalse(admitted())  # disk and partition UUID must be distinct

    def test_shared_data_real_sparse_image(self):
        with tempfile.TemporaryDirectory() as root:
            directory=Path(root)
            image=directory/"shared.raw"
            size=1_000_000_000_000
            parts=install.create_shared_data(image,size)
            self.assertEqual(image.stat().st_size,size)
            self.assertEqual(parts,install.shared_data_sizes(size))
            self.assertLess(image.stat().st_blocks*512,64*1024*1024)
            program=install.helper(directory)
            with image.open("rb") as disk:
                install.run_image(program,"verify-shared-data",disk)
                install.run_image(program,"verify-shared-empty",disk)
            with self.assertRaises(FileExistsError):
                install.create_shared_data(image,size)
            with self.assertRaises(ValueError):
                install.shared_data_sizes(512)

    def test_single_pool_real_paged_fixture(self):
        # Sparse regular file, no bootloader or executable installed.
        with tempfile.TemporaryDirectory() as root:
            directory=Path(root)
            program=install.helper(directory)
            total=256*1024*1024//512
            parts=install.pool_sizes(total*512)
            ids=[uuid.uuid4() for _ in parts]
            image=directory/"pool-fixture.raw"
            with image.open("x+b") as disk:
                disk.truncate(total*512)
                install.partition_table(disk,total,uuid.uuid4(),parts,ids,pool=True)
                disk.seek(parts[2][0]*512)
                disk.write(install.geometry_sector(parts[2][1],ids[2])*2)
                disk.flush()
                install.run_image(program,"provision-pool-fixture",disk)
            with image.open("rb") as disk:
                install.run_image(program,"verify-pool-fixture",disk)

    def test_creation_preserves_existing_target(self):
        with tempfile.TemporaryDirectory() as root:
            path=Path(root)/"existing.img"
            path.write_bytes(b"owner file")
            with self.assertRaises(FileExistsError):
                install.install(path,path,self.size,600000)
            self.assertEqual(path.read_bytes(),b"owner file")
        with self.assertRaises(ValueError):
            install.sizes(64<<20,600000,600000)


if __name__=="__main__":
    unittest.main()
