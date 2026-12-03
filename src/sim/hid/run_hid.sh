#!/bin/bash
# mv_hid: boot reports -> key events (Verilator, seconds)
set -e
cd "$(dirname "$0")"
mkdir -p build
verilator --cc --exe --build -j 3 -Wno-fatal -Wno-WIDTH -Wno-UNUSED --top-module mv_hid --Mdir build/hid \
	$PWD/../../rtl/mv_hid.v $PWD/tb_hid.cpp -o tb_hid >build/verilate_hid.log 2>&1 || { tail -30 build/verilate_hid.log; exit 1; }
build/hid/tb_hid
