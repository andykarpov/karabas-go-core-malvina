#!/bin/bash
# Н1.2 board: build/o6board/malvina_n1.img = the o6demo image (tests/o6demo/mk_o6_img.sh, its net task runs) +
# /System/Bin/netcheck.mvx. On the board, from the terminal: netcheck <PC address> <echo port> <source port>
# (python3 tests/n1sock/servers.py 0.0.0.0 on the PC prints the ports).
set -e
cd "$(dirname "$0")/../.."
make -s "$(cd .. && pwd)/build/n1sock/netcheck.mvx"
tests/o6demo/mk_o6_img.sh
B=../build
cp "$B/o6board/malvina_o6demo.img" "$B/o6board/malvina_n1.img"
MTOOLS_SKIP_CHECK=1 mcopy -o -i "$B/o6board/malvina_n1.img" "$B/n1sock/netcheck.mvx" ::System/Bin/netcheck.mvx
fsck.fat -n "$B/o6board/malvina_n1.img" > /dev/null
echo "mk_n1_img: $(cd "$B/o6board" && pwd)/malvina_n1.img"
