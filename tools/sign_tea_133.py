#!/usr/bin/env python3
"""Sign an ordinary canonical .tea using a caller-owned Ed25519 key.
The resulting envelope proves a signature under its embedded key, not publisher trust.
"""
import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile
from tea_package import inspect
from system_update import raw_public, DER_PREFIX


def sign_tea(source, output, key):
    source, output, key = Path(source), Path(output), Path(key)
    if source.suffix != '.tea' or output.suffix != '.tea':
        raise ValueError('input and output must end in .tea')
    payload = source.read_bytes()
    if not payload.startswith(b'PK\x03\x04'):
        raise ValueError('expected an unsigned canonical ZIP, not an envelope')
    if len(payload) + 104 > 0xffffffff:
        raise ValueError('signed package exceeds v1 length')
    with tempfile.TemporaryDirectory(prefix='tea-sign-') as temp:
        folder = Path(temp); frozen = folder / 'source.tea'
        frozen.write_bytes(payload)
        manifest = inspect(frozen)
        if manifest['architecture'] != 'x86_64':
            raise ValueError('current installed signed loader supports x86_64')
        message, signature = folder / 'message', folder / 'signature'
        message.write_bytes(b'STYLEOS-TEA-SIG1' + hashlib.sha256(payload).digest())
        public = raw_public(key)
        subprocess.run(['openssl', 'pkeyutl', '-sign', '-rawin', '-inkey', str(key), '-in', str(message), '-out', str(signature)], check=True)
        sig = signature.read_bytes()
        if len(sig) != 64:
            raise ValueError('invalid Ed25519 signature length')
        public_der = folder / 'public.der'
        public_der.write_bytes(DER_PREFIX + public)
        subprocess.run(['openssl', 'pkeyutl', '-verify', '-pubin', '-keyform', 'DER', '-inkey', str(public_der), '-rawin', '-in', str(message), '-sigfile', str(signature)], check=True, stdout=subprocess.DEVNULL)
        with output.open('xb') as f:
            f.write(b'STYTSG01' + public + sig + payload)
    return hashlib.sha256(public).hexdigest()


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('source'); p.add_argument('output'); p.add_argument('--key', required=True)
    a = p.parse_args()
    print('Signing key SHA256:', sign_tea(a.source, a.output, a.key))
