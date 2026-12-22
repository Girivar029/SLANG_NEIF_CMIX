#!/usr/bin/env python3
"""Pack the SLANG lanes + identity into one self-contained meta file (SLNM).
Usage: pack_meta.py <mask> <memwrt> <memrep> <memproj> <memgrp> <identity> <out>"""
import struct, sys
if len(sys.argv)!=8:
    sys.exit("usage: pack_meta.py <mask> <memwrt> <memrep> <memproj> <memgrp> <identity> <out>")
paths=sys.argv[1:7]; out=sys.argv[7]
blobs=[open(p,'rb').read() for p in paths]
with open(out,'wb') as f:
    f.write(b'SLNM')
    f.write(struct.pack('<6Q', *[len(b) for b in blobs]))
    for b in blobs: f.write(b)
print("wrote %s (%d bytes)"%(out, 4+48+sum(len(b) for b in blobs)))
