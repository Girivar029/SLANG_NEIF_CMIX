#!/usr/bin/env python3
# Full compact -> 50 MB decode-side expansion (validated assembly).
# Inputs are the fixed compact components; this builds and verifies the three
# decode inputs: aligned_mask_runs, aligned_known_clean, slang_memproj.
import struct,sys
def parse_lane(b):
    i=0;o=[]
    while i<len(b):
        l=b[i];i+=1
        if not l:break
        o.append(b[i:i+l]);i+=l
    return o
def parse_runs(b):
    p=0;prev=0;gaps=[];lens=[]
    def rv():
        nonlocal p
        v=0;s=0
        while p<len(b):
            c=b[p];p+=1;v|=(c&0x7f)<<s
            if not(c&0x80):return v
            s+=7
        return None
    while p<len(b):
        g=rv();l=rv()
        if g is None or l is None:break
        gaps.append(g);lens.append(l);prev+=g+l
    return gaps,lens
def putv(o,v):
    while v>=128: o.append((v&0x7f)|0x80); v>>=7
    o.append(v)
mw=parse_lane(open('memwrt_expanded.bin','rb').read())          # per occurrence
mr=parse_lane(open('slang_memrep.bin','rb').read())             # per rep word
mg=open('slang_memgrp.bin','rb').read()                         # per rep word
match=struct.unpack('<%dI'%(len(open('/tmp/opencode/reindex/matched_idx.bin','rb').read())//4),
                    open('/tmp/opencode/reindex/matched_idx.bin','rb').read())
gaps,lens=parse_runs(open('/tmp/opencode/full1g/aligned_mask_runs.bin','rb').read())
# selected rep entries -> known lane
known=bytearray()
for k in match: known+=mr[k]
# memproj
proj=bytearray(); occ=0
for i,r in enumerate(mr):
    c=mg[i] if i<len(mg) else 1
    if c<1:c=1
    for _ in range(c):
        proj.append(mw[occ][0] if mw[occ] else 0)
        proj.append(r[0] if r else 0)
        occ+=1
ex=open('memproj_exceptions.bin','rb').read()
for k in range(len(ex)//5):
    idx=struct.unpack_from('<I',ex,k*5)[0]; v=ex[k*5+4]
    if idx*2+1<len(proj): proj[idx*2+1]=v
# run grouping: select entries and group by run lens
sel=[len(mr[k]) for k in match]
starts=[]; j=0
for L in lens:
    s=0; st=j
    while j<len(sel) and s<L: s+=sel[j]; j+=1
    if s!=L: raise SystemExit('run length mismatch')
    starts.append(st)
runs=bytearray()
for ri,L in enumerate(lens):
    st=starts[ri]; en=starts[ri+1] if ri+1<len(starts) else len(sel)
    putv(runs,gaps[ri]); putv(runs,sum(sel[st:en]))
print('known',len(known),'maskruns',len(runs),'memproj',len(proj))
print('known PASS' if bytes(known)==open('/tmp/opencode/full1g/aligned_known_clean.bin','rb').read() else 'known FAIL')
print('maskruns PASS' if bytes(runs)==open('/tmp/opencode/full1g/aligned_mask_runs.bin','rb').read() else 'maskruns FAIL')
print('memproj PASS' if bytes(proj)==open('slang_memproj.bin','rb').read() else 'memproj FAIL')
