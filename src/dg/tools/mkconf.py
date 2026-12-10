# 試験用の DOSBox 設定 test/test.conf を GOG の dosboxja.conf から作る
#  ウインドウ表示、cycles=fixed 41237（タイトルの目印）、セーブは _jp\test\saves に重ねる
import os, sys
ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), '..'))
src = open(os.path.join(ROOT, '..', 'dosboxjadg.conf'), encoding='latin1').read()
rep = {'fullscreen=true': 'fullscreen=false', 'output=overlay': 'output=surface', 'autolock=true': 'autolock=false',
       'cycles=max': 'cycles=fixed 41237'}
for a, b in rep.items():
    assert a in src, a
    src = src.replace(a, b)
prog = sys.argv[1] if len(sys.argv) > 1 else 'dg.exe'
auto = '\n'.join([
    '[autoexec]',
    '@ECHO OFF',
    'mount C ".."',
    'mount C "..\\_jp\\test\\saves" -t overlay',
    'imgmount d "..\\jadg.gog" -t iso -fs iso',
    'c:',
    prog,
    'exit',
    ''])
open(os.path.join(ROOT, 'test', 'test.conf'), 'w', encoding='latin1', newline='\r\n').write(src.rstrip() + '\n\n' + auto)
print('ok')
