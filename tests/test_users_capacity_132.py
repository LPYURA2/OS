#!/usr/bin/env python3
"""Negative controls for guest RAM evidence; synthetic receipts, not QEMU."""
import contextlib
import io
from pathlib import Path
import sys
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
from test_users_guest_132 import (PAGE, MIB, root_lifecycle,
                                  verify_memory_budget, verify_region_access)


def region(index, address):
    return f'STYLEOS PM132 REGION LEASE index=0x{index:x} pa=0x{address:x}'.encode()


class CapacityReceiptTests(unittest.TestCase):
    def setUp(self):
        self.out = contextlib.redirect_stdout(io.StringIO())
        self.out.__enter__()
        self.addCleanup(self.out.__exit__, None, None, None)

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
