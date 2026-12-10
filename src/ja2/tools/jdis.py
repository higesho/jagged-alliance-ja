import sys, struct
import os; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from pe import Img
import capstone
im = Img(os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','ja2.exe'))
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)
TB, TS = im.sec('.text')[1], im.sec('.text')[2]
text = bytes(im.img[TB-im.base:TB-im.base+TS])
def xrefs(va):
    pat = struct.pack('<I', va); r=[]; i=0
    while True:
        i = text.find(pat, i)
        if i < 0: break
        r.append(TB+i); i+=1
    return r
def calls_to(va):
    r=[]
    for i in range(len(text)-5):
        if text[i]==0xE8 and (TB+i+5+struct.unpack_from('<i',text,i+1)[0])==va: r.append(TB+i)
    return r
def dis(va, n=40, stop_ret=True):
    out=[]
    code = im.rd(va, n*8)
    for ins in md.disasm(code, va):
        out.append('%08x  %-24s %s %s'%(ins.address, ins.bytes.hex(), ins.mnemonic, ins.op_str))
        n-=1
        if n<=0 or (stop_ret and ins.mnemonic=='ret'): break
    return '\n'.join(out)
def func_start(va):
    # search back for typical prologue after int3/ret padding
    a = va
    while a > TB:
        a -= 1
        b = im.rd(a-1,1)[0]
        if im.rd(a,1)[0] in (0x55,0x83,0x81,0x56,0x53,0x57,0x8b,0x6a,0x51,0x64,0xa1) and b in (0xc3,0xcc,0x90) and im.rd(a-3,1)[0] in (0xc2,0xc3,0xcc,0x90,0x00,0x08,0x04,0x0c,0x10,0x14,0x18,0x1c,0x20,0x24,0x28) :
            return a
    return None
if __name__=='__main__':
    cmd=sys.argv[1]
    if cmd=='x':
        for a in xrefs(int(sys.argv[2],16)): print(hex(a), hex(func_start(a) or 0))
    elif cmd=='c':
        for a in calls_to(int(sys.argv[2],16)): print(hex(a), hex(func_start(a) or 0))
    elif cmd=='d':
        print(dis(int(sys.argv[2],16), int(sys.argv[3]) if len(sys.argv)>3 else 60, len(sys.argv)<=4))
