# 拡大後の画面に、東雲に替わっていない目印（生の目印）が残っていないかを続けて撮って数える
#   python tools/rawcount.py [回数] [間隔秒]
import sys, os, time
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import numpy as np, win, hicheck

def keys():
    ks = set()
    for c in hicheck.codes():
        k = 0
        for r in range(6): k |= (c[r] & 63) << (6 * r)
        ks.add(k)
    return np.array(sorted(ks), np.int64)

def count_raw(im, kl, k=2):
    a = np.asarray(im.convert('RGB')).astype(np.int64)
    a = a[::k, ::k]
    v = (a[:, :, 0] << 16) | (a[:, :, 1] << 8) | a[:, :, 2]
    H, W = v.shape; n = 0; where = []
    cols, cnt = np.unique(v, return_counts=True)
    for c in cols[cnt >= 16]:
        B = (v == c).astype(np.int64)
        K = np.zeros((H - 5, W - 5), np.int64)
        for r in range(6):
            for i in range(6): K |= B[r:H - 5 + r, i:W - 5 + i] << (6 * r + i)
        ys, xs = np.nonzero(np.isin(K, kl))
        n += len(ys); where += list(zip(xs.tolist(), ys.tolist()))[:3]
    return n, where

if __name__ == '__main__':
    N = int(sys.argv[1]) if len(sys.argv) > 1 else 30
    dt = float(sys.argv[2]) if len(sys.argv) > 2 else 0.03
    kl = keys(); bad = 0
    for i in range(N):
        im, t = win.grab()
        n, w = count_raw(im, kl, max(1, im.width // 320))
        if n:
            bad += 1; im.save(os.path.join(os.path.dirname(HERE), 'capture', 'raw_%02d.png' % i))
            print(i, 'raw markers', n, w)
        time.sleep(dt)
    print('frames with raw markers: %d / %d' % (bad, N))
