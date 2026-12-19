#!/bin/bash
# gen.c built on the PC -> build/img.bin: part 3's pictures and tables for tests/shots.sh 3 | 4
set -e
cd "$(dirname "$0")/.."
mkdir -p build/host
cp gen.c build/host/gen.c                       # "demo.h" beside it is the PC's
cp tests/host/demo.h part3.h build/host/
gcc -O2 -Wall -Wextra -o build/host/genhost build/host/gen.c art/tunnel.c tests/genhost.c
build/host/genhost > build/img.bin
