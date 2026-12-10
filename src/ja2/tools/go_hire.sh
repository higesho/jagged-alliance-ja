#!/bin/bash
# テスト用: 新しく始めてバリーを雇い、地図の画面まで進める
W="python tools/win.py"
bash tools/go_laptop.sh
$W move 390 384; $W click 390 384; sleep 3; $W move 373 410; $W click 373 410; sleep 13
$W move 296 193; $W click 296 193; sleep 4; $W move 283 243; $W click 283 243; sleep 6
$W move 330 236; $W click 330 236; sleep 3; $W move 360 256; $W click 360 256; sleep 2
$W move 60 390; $W click 60 390; sleep 5
