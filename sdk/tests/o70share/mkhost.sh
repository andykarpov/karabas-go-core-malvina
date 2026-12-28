#!/bin/bash
# О70 o70share: the SMB server's source for the PC (host.cpp).   mkhost.sh <out>
set -e
OUT=$1
HERE=$(cd "$(dirname "$0")" && pwd)
S=$HERE/../../third_party/samba-server-0f9e9f3/elf
L=$S/third_party/libsmb2
INC="-I$HERE/host -I$S/main -I$L/include -I$L/include/smb2 -I$L/lib"
D=$(mktemp -d)
trap 'rm -r -- "${D:?}"' EXIT
SRC=$(sed -n '/^set(LIBSMB2_SOURCES/,/^)/s/^ *\([a-z0-9_-]*\.c\)$/\1/p' "$S/components/libsmb2_esp/CMakeLists.txt")
printf '%s\n' $SRC | xargs -P 3 -I{} gcc -O1 -g -w -DHAVE_CONFIG_H '-D_U_=__attribute__((unused))' $INC -c -o "$D/{}.o" "$L/lib/{}"
g++ -O1 -g -w -fpermissive -DSMB_ELF_MODULE -include "$S/main/smb_module_compat.h" $INC -c -o "$D/host.o" "$HERE/host.cpp"
g++ -O1 -g -w -fpermissive -DSMB_ELF_MODULE -include "$S/main/smb_module_compat.h" $INC -c -o "$D/rpc.o" "$S/main/named_pipe_rpc.cpp"
g++ -o "$OUT" "$D"/*.o -lpthread
