# 試験用 DOSBox の操作。前面のウインドウは使わず、自分で起動した PID ＋タイトルの目印（41237 cycles／JAJP-TEST）で
# ウインドウを特定し、PrintWindow で撮り、PostMessage でキーとマウスを送る。止めるのも PID だけ。
#   python tools/win.py start [jp|none] | shot NAME | key K.. | click X Y [right] | move X Y | title | stop
import sys, os, time, ctypes, ctypes.wintypes as W, subprocess, shutil
from ctypes import windll
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
GAME = os.path.abspath(os.path.join(ROOT, '..'))
PIDF = os.path.join(ROOT, 'test', 'pid.txt')
MARKS = ('41237', 'JAJP-TEST')
GW, GH = 320, 200
u32 = windll.user32; g32 = windll.gdi32
WNDENUMPROC = ctypes.WINFUNCTYPE(W.BOOL, W.HWND, W.LPARAM)
def wtitle(h):
    n = u32.GetWindowTextLengthW(h); b = ctypes.create_unicode_buffer(n + 1); u32.GetWindowTextW(h, b, n + 1); return b.value
def find_window(pid=None):
    if pid is None: pid = int(open(PIDF).read())
    found = []
    def cb(h, l):
        p = W.DWORD(); u32.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and u32.IsWindowVisible(h):
            t = wtitle(h)
            if any(m in t for m in MARKS): found.append((h, t))
        return True
    u32.EnumWindows(WNDENUMPROC(cb), 0)
    if not found: raise SystemExit('DOSBox window of pid %d (mark %s) not found' % (pid, MARKS))
    return found[0]
def client_size(h):
    r = W.RECT(); u32.GetClientRect(h, ctypes.byref(r)); return r.right, r.bottom
def grab():
    from PIL import Image
    h, t = find_window(); w, hh = client_size(h)
    hdc = u32.GetDC(h); mdc = g32.CreateCompatibleDC(hdc); bmp = g32.CreateCompatibleBitmap(hdc, w, hh); g32.SelectObject(mdc, bmp)
    if not u32.PrintWindow(h, mdc, 3): g32.BitBlt(mdc, 0, 0, w, hh, hdc, 0, 0, 0x00CC0020)
    class BIH(ctypes.Structure):
        _fields_ = [('biSize', W.DWORD), ('biWidth', W.LONG), ('biHeight', W.LONG), ('biPlanes', W.WORD), ('biBitCount', W.WORD),
                    ('biCompression', W.DWORD), ('biSizeImage', W.DWORD), ('a', W.LONG), ('b', W.LONG), ('c', W.DWORD), ('d', W.DWORD)]
    bi = BIH(ctypes.sizeof(BIH), w, -hh, 1, 32, 0, 0, 0, 0, 0, 0); buf = ctypes.create_string_buffer(w * hh * 4)
    g32.GetDIBits(mdc, bmp, 0, hh, buf, ctypes.byref(bi), 0); g32.DeleteObject(bmp); g32.DeleteDC(mdc); u32.ReleaseDC(h, hdc)
    return Image.frombuffer('RGBA', (w, hh), buf.raw, 'raw', 'BGRA', 0, 1).convert('RGB'), t
def shot(name, native=False):
    im, t = grab()
    if not native and im.size != (GW, GH): im = im.resize((GW, GH))
    out = os.path.join(ROOT, 'capture', name + '.png'); im.save(out); print(out, im.size, t)
VK = {'enter': (0x0d, 0x1c), 'esc': (0x1b, 0x01), 'space': (0x20, 0x39), 'up': (0x26, 0x48), 'down': (0x28, 0x50),
      'left': (0x25, 0x4b), 'right': (0x27, 0x4d), 'tab': (0x09, 0x0f), 'back': (0x08, 0x0e), 'alt': (0x12, 0x38),
      'ctrl': (0x11, 0x1d), 'shift': (0x10, 0x2a), 'minus': (0xbd, 0x0c), 'plus': (0xbb, 0x0d), 'pgup': (0x21, 0x49), 'pgdn': (0x22, 0x51),
      'home': (0x24, 0x47), 'end': (0x23, 0x4f), 'del': (0x2e, 0x53), 'ins': (0x2d, 0x52), 'comma': (0xbc, 0x33), 'period': (0xbe, 0x34),
      'slash': (0xbf, 0x35)}
for i in range(1, 13): VK['f%d' % i] = (0x6f + i, 0x3a + i if i <= 10 else 0x57 + i - 11)
for r, s0 in zip(['1234567890', 'qwertyuiop', 'asdfghjkl', 'zxcvbnm'], [0x02, 0x10, 0x1e, 0x2c]):
    for k, ch in enumerate(r): VK[ch] = (ord(ch.upper()), s0 + k)
EXT = ('up', 'down', 'left', 'right', 'pgup', 'pgdn', 'home', 'end', 'del', 'ins')
def post_key(h, name, hold=0.06):
    mods = []
    while '+' in name and len(name) > 1:
        m, name = name.split('+', 1); mods.append(m)
    for m in mods:
        vk, sc = VK[m]; u32.PostMessageW(h, 0x0100 if m != 'alt' else 0x0104, vk, 1 | (sc << 16)); time.sleep(0.03)
    vk, sc = VK[name]; ext = 1 << 24 if name in EXT else 0
    dn, up = (0x0104, 0x0105) if 'alt' in mods else (0x0100, 0x0101)
    u32.PostMessageW(h, dn, vk, 1 | (sc << 16) | ext | ((1 << 29) if 'alt' in mods else 0)); time.sleep(hold)
    u32.PostMessageW(h, up, vk, 1 | (sc << 16) | ext | (3 << 30) | ((1 << 29) if 'alt' in mods else 0)); time.sleep(0.03)
    for m in reversed(mods):
        vk, sc = VK[m]; u32.PostMessageW(h, 0x0101 if m != 'alt' else 0x0105, vk, 1 | (sc << 16) | (3 << 30)); time.sleep(0.03)
    time.sleep(0.08)
def key(names):
    h, t = find_window()
    for n in names:
        if n.startswith('text:'):
            for ch in n[5:]: post_key(h, 'space' if ch == ' ' else ch.lower())
        elif n.startswith('wait:'): time.sleep(float(n[5:]))
        else: post_key(h, n.lower())
def lp_of(h, x, y):
    w, hh = client_size(h); return (int(y * hh / GH) << 16) | int(x * w / GW)
def move(x, y, cal=False):
    h, t = find_window()
    if cal:
        for j in range(0, 41):
            u32.PostMessageW(h, 0x0200, 0, lp_of(h, 319 - 319 * j // 40, 199 - 199 * j // 40)); time.sleep(0.012)
        cx, cy = 0, 0
    else:
        try: cx, cy = map(int, open(PIDF + '.pos').read().split())
        except Exception: cx, cy = 160, 100
    n = max(1, int(max(abs(x - cx), abs(y - cy)) / 8))
    for k in range(1, n + 1):
        u32.PostMessageW(h, 0x0200, 0, lp_of(h, cx + (x - cx) * k // n, cy + (y - cy) * k // n)); time.sleep(0.015)
    open(PIDF + '.pos', 'w').write('%d %d' % (x, y))
    time.sleep(0.1)
    return h
def click(x, y, right=False):
    h = move(x, y); lp = lp_of(h, x, y)
    down, up, mk = (0x0204, 0x0205, 2) if right else (0x0201, 0x0202, 1)
    u32.PostMessageW(h, down, mk, lp); time.sleep(0.12); u32.PostMessageW(h, up, 0, lp); time.sleep(0.15)
def drag(x1, y1, x2, y2):
    h = move(x1, y1)
    u32.PostMessageW(h, 0x0201, 1, lp_of(h, x1, y1)); time.sleep(0.3)
    for j in range(1, 21):
        x = x1 + (x2 - x1) * j // 20; y = y1 + (y2 - y1) * j // 20
        move(x, y); time.sleep(0.03)
    time.sleep(0.3); u32.PostMessageW(h, 0x0202, 0, lp_of(h, x2, y2)); time.sleep(0.15)
def start(variant):
    dst = os.path.join(GAME, 'DOSBOX', 'winmm.dll')
    if os.path.exists(dst): os.remove(dst)
    if variant == 'jp': shutil.copy(os.path.join(ROOT, 'build', 'test', 'winmm.dll'), dst)
    elif variant == 'rel': shutil.copy(os.path.join(ROOT, 'build', 'winmm.dll'), dst)
    dbx = os.path.join(GAME, 'DOSBOX')
    env = dict(os.environ); env.setdefault('SDL_VIDEODRIVER', 'windib')     # キーを PostMessage で送れるように（directx は DirectInput で読む）
    p = subprocess.Popen([os.path.join(dbx, 'DOSBox.exe'), '-conf', os.path.join(ROOT, 'test', os.environ.get('JACONF', 'test.conf')), '-noconsole'], cwd=dbx, env=env)
    open(PIDF, 'w').write(str(p.pid))
    for i in range(60):
        time.sleep(0.25)
        try:
            h, t = find_window(p.pid)
            u32.SetWindowPos(h, 1, 1250, 450, 0, 0, 0x15)     # 前面に出さず（SWP_NOACTIVATE）右下へ
            print('pid', p.pid, t); return
        except SystemExit: pass
    print('pid', p.pid, 'window not found yet')
def stop():
    try: subprocess.call(['taskkill', '/PID', open(PIDF).read().strip(), '/F'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    except Exception as e: print(e)
    dst = os.path.join(GAME, 'DOSBOX', 'winmm.dll')
    time.sleep(0.7)
    if os.path.exists(dst): os.remove(dst)
if __name__ == '__main__':
    c = sys.argv[1]
    if c == 'start': start(sys.argv[2] if len(sys.argv) > 2 else 'none')
    elif c == 'shot': shot(sys.argv[2], 'native' in sys.argv[3:])
    elif c == 'key': key(sys.argv[2:])
    elif c == 'click': click(int(sys.argv[2]), int(sys.argv[3]), 'right' in sys.argv[4:])
    elif c == 'move': move(int(sys.argv[2]), int(sys.argv[3]), 'cal' in sys.argv[4:])
    elif c == 'drag': drag(*map(int, sys.argv[2:6]))
    elif c == 'title': print(find_window())
    elif c == 'stop': stop()
