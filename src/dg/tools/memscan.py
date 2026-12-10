# DOSBox.exe の中の値を外から探す（試験用）。マウスを動かしながら、位置に合わせて変わる float / int を探す
#   python tools/memscan.py mouse
import sys, os, time, struct, ctypes, ctypes.wintypes as W
sys.path.insert(0, os.path.dirname(__file__))
import win
k32 = ctypes.windll.kernel32
PROCESS_VM_READ = 0x10; PROCESS_QUERY_INFORMATION = 0x400

def open_proc():
    pid = int(open(win.PIDF).read())
    return k32.OpenProcess(PROCESS_VM_READ | PROCESS_QUERY_INFORMATION, False, pid)

def read(h, addr, n):
    buf = ctypes.create_string_buffer(n); got = ctypes.c_size_t()
    if not k32.ReadProcessMemory(h, ctypes.c_void_p(addr), buf, n, ctypes.byref(got)): return None
    return buf.raw[:got.value]

def image(h, lo=0x400000, hi=0x2600000):
    return read(h, lo, hi - lo)

def snap(h):
    out = bytearray(); a = 0x400000
    while a < 0x2600000:
        b = read(h, a, 0x10000)
        out += b if b else b'\0' * 0x10000
        a += 0x10000
    return bytes(out)

if __name__ == '__main__':
    h = open_proc()
    pts = [(40, 30), (200, 150), (100, 60), (300, 180), (160, 100)]
    snaps = []
    for x, y in pts:
        win.move(x, y); time.sleep(0.6)
        snaps.append(snap(h))
    n = len(snaps[0]) // 4
    import array
    fl = [array.array('f', s[:n * 4]) for s in snaps]
    it = [array.array('i', s[:n * 4]) for s in snaps]
    for name, arrs in (('float', fl), ('int', it)):
        for comp in (0, 1):
            vals = [p[comp] for p in pts]
            hits = []
            for i in range(n):
                v = [a[i] for a in arrs]
                ok = True; ratio = None
                for j in range(len(pts)):
                    if vals[j] == 0 or v[j] == 0: ok = False; break
                    r = v[j] / vals[j]
                    if ratio is None: ratio = r
                    elif abs(r - ratio) > 0.02 * abs(ratio): ok = False; break
                if ok and 0.4 < abs(ratio) < 4.5: hits.append((0x400000 + i * 4, ratio, v))
            print(name, 'xy'[comp], len(hits))
            for a, r, v in hits[:20]: print('  %08x ratio %.3f %s' % (a, r, [round(q, 2) if isinstance(q, float) else q for q in v]))
