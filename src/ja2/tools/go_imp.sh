#!/bin/bash
# テスト用: 新しく始めて I.M.P の登録画面まで進める
W="python tools/win.py"
bash tools/go_laptop.sh
$W move 60 81; $W click 60 81; sleep 2; $W move 300 178; $W click 300 178; sleep 3
$W move 561 103; $W click 561 103; sleep 1; $W move 598 38; $W click 598 38; sleep 1
$W move 60 113; $W click 60 113; sleep 2; $W move 162 130; $W click 162 130; sleep 4
$W move 420 386; $W click 420 386; sleep 1; $W key x e p 6 2 4; $W key enter; sleep 4
$W move 366 248; $W click 366 248; sleep 3
