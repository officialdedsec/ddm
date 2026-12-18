#!/bin/sh
# Builds ddm-linux-check: the part of DDM that is ported to Linux, so you can run it and see.
#
# This does NOT build DDM. The download engine and the window are not ported yet; build.sh still builds the
# real DDM for Windows and this script does not touch it.
#
#   sudo apt install build-essential zlib1g-dev libmbedtls-dev binutils   # Ubuntu, Kali, Debian, Mint
#   sudo dnf install gcc-c++ zlib-devel mbedtls-devel binutils            # Fedora
#   sh build-linux-check.sh
#   ./out/linux/ddm-linux-check
set -e
cd "$(dirname "$0")"

OUT=out/linux
mkdir -p "$OUT"

echo "checking what this machine has..."
command -v g++ >/dev/null || { echo "g++ is missing: install build-essential (Ubuntu) or gcc-c++ (Fedora)"; exit 1; }
command -v objcopy >/dev/null || { echo "objcopy is missing: install binutils"; exit 1; }
command -v python3 >/dev/null || { echo "python3 is missing"; exit 1; }
printf '#include <zlib.h>\nint main(){return 0;}\n' > "$OUT/.zcheck.c"
g++ -x c "$OUT/.zcheck.c" -o "$OUT/.zcheck" -lz 2>/dev/null || {
  echo "zlib headers are missing: install zlib1g-dev (Ubuntu) or zlib-devel (Fedora)"; exit 1; }
printf '#include <mbedtls/version.h>\n#include <mbedtls/md.h>\nint main(){return 0;}\n' > "$OUT/.mcheck.c"
g++ -x c "$OUT/.mcheck.c" -o "$OUT/.mcheck" -lmbedcrypto 2>/dev/null || {
  echo "Mbed TLS headers are missing: install libmbedtls-dev (Ubuntu) or mbedtls-devel (Fedora)"; exit 1; }
MBEDVER=$(printf '#include <mbedtls/version.h>\n#include <stdio.h>\nint main(){puts(MBEDTLS_VERSION_STRING);return 0;}\n' > "$OUT/.vcheck.c" && g++ -x c "$OUT/.vcheck.c" -o "$OUT/.vcheck" 2>/dev/null && "$OUT/.vcheck")
rm -f "$OUT/.zcheck" "$OUT/.zcheck.c" "$OUT/.mcheck" "$OUT/.mcheck.c" "$OUT/.vcheck" "$OUT/.vcheck.c"
echo "  g++ $(g++ -dumpversion), objcopy, python3, zlib and Mbed TLS ${MBEDVER:-?}: all here"

# The files DDM carries inside itself, packed and turned into something the linker can take.
echo "packing the resources DDM carries..."
python3 tools/make_linux_resources.py

ARCH=$(uname -m)
case "$ARCH" in
  x86_64)  TARGET=elf64-x86-64;        BARCH=i386:x86-64 ;;
  aarch64) TARGET=elf64-littleaarch64; BARCH=aarch64 ;;
  armv7l)  TARGET=elf32-littlearm;     BARCH=arm ;;
  i686|i386) TARGET=elf32-i386;        BARCH=i386 ;;
  *) echo "unknown architecture $ARCH - tell me and I will add it"; exit 1 ;;
esac
( cd "$OUT" && objcopy --input-target binary --output-target "$TARGET" --binary-architecture "$BARCH" \
    --rename-section .data=.rodata,alloc,load,readonly,data,contents \
    ddm-resources.pack ddm-resources.o )

echo "compiling..."
FLAGS="-std=c++17 -O2 -Wall -I src -I src/platform/linux/include"
g++ $FLAGS -o "$OUT/ddm-linux-check" \
    src/platform/linux/check/main.cpp \
    src/platform/linux/winfile.cpp \
    src/platform/linux/winmisc.cpp \
    src/platform/linux/winres.cpp \
    src/platform/linux/winutf8.cpp \
    src/platform/linux/wincrypt.cpp \
    src/platform/linux/winproc.cpp \
    src/platform/linux/winpipe.cpp \
    src/platform/linux/winnet.cpp \
    src/platform/linux/trash.cpp \
    src/common/util.cpp \
    src/core/geoip.cpp \
    src/core/crypto.cpp \
    "$OUT/ddm-resources.o" \
    -lz -lmbedcrypto -lpthread -Wl,-z,noexecstack

echo
echo "built: $OUT/ddm-linux-check"
echo "run it with:  ./$OUT/ddm-linux-check"
echo "or check an address of your own:  ./$OUT/ddm-linux-check 1.1.1.1 2606:4700::1111"
