#!/bin/bash
# テスト用: 新しく始めてノートパソコンの A.I.M. 顔写真まで進める
W="python tools/win.py"
$W stop >/dev/null; $W start; sleep 22
$W move 318 286; $W click 318 286; sleep 1; $W click 318 286; sleep 3
$W move 200 437; $W click 200 437; sleep 2; $W move 281 289; $W click 281 289; sleep 3
for i in 1 2 3 4 5 6; do $W key esc; sleep 2; done; sleep 3
$W key l; sleep 3
$W move 60 113; $W click 60 113; sleep 2; $W move 162 112; $W click 162 112; sleep 3
$W move 278 275; $W click 278 275; sleep 3; $W move 227 255; $W click 227 255; sleep 3
