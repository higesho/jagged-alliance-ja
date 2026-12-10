# exe の UTF-16 文字列ごとに、それを指す場所（.data の表、.text の命令の即値）を求めて work/refs.json に書く
import sys, os, json, struct
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
from wstr import im, scan
import capstone
md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32); md.detail = True
def text_ref_ok(at, va):
    # at の 4 バイトが命令の即値 va になっている命令があるか
    for k in range(1, 8):
        st = at - k
        code = im.rd(st, 16)
        for ins in md.disasm(code, st):
            if ins.address + ins.size >= at + 4 and ins.address <= at - 1:
                if ins.mnemonic in ('push', 'mov') and any(op.type == capstone.x86.X86_OP_IMM and (op.imm & 0xffffffff) == va for op in ins.operands):
                    return True
            break
    return False
def main():
    S = scan()
    vas = {va for va, s in S}
    refs = {va: [] for va in vas}
    for nm in ('.data', '.rdata'):
        n, b, vs, rs = im.sec(nm)
        raw = bytes(im.img[b-im.base:b-im.base+min(vs, rs)])
        for i in range(0, len(raw) - 3, 4):
            v = struct.unpack_from('<I', raw, i)[0]
            if v in vas: refs[v].append(b + i)
    n, b, vs, rs = im.sec('.text')
    raw = bytes(im.img[b-im.base:b-im.base+min(vs, rs)])
    tcnt = 0
    for i in range(len(raw) - 3):
        v = struct.unpack_from('<I', raw, i)[0]
        if v in vas and text_ref_ok(b + i, v):
            refs[v].append(b + i); tcnt += 1
    out = [dict(va=va, en=s, refs=refs[va]) for va, s in S]
    json.dump(out, open(os.path.join(HERE, '..', 'work', 'refs.json'), 'w', encoding='utf-8'), ensure_ascii=False, indent=0)
    print(len(out), 'strings', sum(1 for x in out if x['refs']), 'with refs', 'text refs', tcnt)
main()
