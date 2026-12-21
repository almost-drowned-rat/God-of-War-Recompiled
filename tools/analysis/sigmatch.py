"""Find GoW II functions in GoW 1 by masked instruction pattern. usage: sigmatch.py <gow2 elf> <gow1 elf> addr..."""
import struct, sys
def load(p):
    d=open(p,'rb').read(); ph=struct.unpack_from('<I',d,0x1c)[0]; n=struct.unpack_from('<H',d,0x2c)[0]
    segs=[struct.unpack_from('<8I',d,ph+i*32) for i in range(n)]
    return d,segs
def words(d,segs,a,cnt):
    for s in segs:
        if s[2]<=a<s[2]+s[4]:
            o=s[1]+a-s[2]; return list(struct.unpack_from('<%dI'%cnt,d,o))
def mask(w):
    op=w>>26
    if op in (2,3): return w&0xFC000000           # j/jal target
    if op in (0x0F,0x09,0x23,0x2B,0x0D,0x37,0x3F,0x21,0x25,0x24,0x20,0x28,0x29,0x31,0x39,0x1E,0x1F,0x0C): return w&0xFFFF0000  # imm
    return w
a,sa=load(sys.argv[1]); b,sb=load(sys.argv[2])
seg=[s for s in sb if s[0]==1 and s[6]&1][0]
text=list(struct.unpack_from('<%dI'%(seg[4]//4),b,seg[1])); base=seg[2]
mt=[mask(w) for w in text]
for x in sys.argv[3:]:
    addr=int(x,16); pat=[mask(w) for w in words(a,sa,addr,12)]
    hits=[base+i*4 for i in range(len(mt)-12) if mt[i:i+12]==pat]
    print(hex(addr),'->',[hex(h) for h in hits][:5])
