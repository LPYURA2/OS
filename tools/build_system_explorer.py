#!/usr/bin/env python3
"""Bundle the independently built system .tea in the signed kernel generation.
No fixture packages and no implicit approval of arbitrary disk packages.
"""
import hashlib
import zipfile
from build_explorer_123 import build as build_explorer

def build(folder):
    target=folder/'system-explorer'
    build_explorer(target)
    tea=target/'Explorer.tea'
    package=tea.read_bytes()
    elf=(target/'Explorer.elf').read_bytes()
    with zipfile.ZipFile(tea) as z:
        manifest=z.read('manifest.json')
    def array(name,data):
        return 'static const uint8_t '+name+'[]={'+','.join(str(v) for v in data)+'};\n'
    (folder/'system_explorer_131.h').write_text(
        '/* System Explorer: immutable package within the signed generation. */\n'+
        array('system_explorer_package',package)+
        array('system_explorer_package_sha',hashlib.sha256(package).digest())+
        array('system_explorer_elf_sha',hashlib.sha256(elf).digest())+
        array('system_explorer_manifest',manifest))
