#!/usr/bin/env python3
# expand (gap,len) varint runs to a byte mask
import sys
b=open(sys.argv[1],'rb').read(); out=bytearray(); p=0; prev=0
def rv():
    global p
    v=0;s=0
    while p<len(b):
        c=b[p];p+=1;v|=(c&0x7f)<<s
        if not c&0x80:return v
        s+=7
    return None
while p<len(b):
    g=rv();l=rv()
    if g is None or l is None:break
    st=prev+g; out+=b'\0'*(st-len(out)); out+=b'\1'*l; prev=st+l
open(sys.argv[2],'wb').write(out)
print('mask bytes',len(out),'ones',out.count(1))
