import struct,sys
b=open(sys.argv[1],'rb'); 
def sec(n):
    b.seek(n*2352+24); return b.read(2048)
pvd=sec(16); root=struct.unpack('<I',pvd[158:162])[0]; rl=struct.unpack('<I',pvd[166:170])[0]
d=b''.join(sec(root+i) for i in range((rl+2047)//2048)); o=0
while o<len(d):
    l=d[o]
    if l==0: o=(o//2048+1)*2048; continue
    nm=d[o+33:o+33+d[o+32]].decode('latin1')
    if nm.startswith('SCES_008.91'):
        lba=struct.unpack('<I',d[o+2:o+6])[0]; sz=struct.unpack('<I',d[o+10:o+14])[0]
        out=b''.join(sec(lba+i) for i in range((sz+2047)//2048))[:sz]; open(sys.argv[2],'wb').write(out); print(nm,sz); break
    o+=l
