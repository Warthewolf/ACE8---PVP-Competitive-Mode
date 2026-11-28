#!/bin/sh
# run.sh : builds and runs tests/rt_test.c (offline checks of rvng_rt.c; no game, no UE4SS). Needs LLVM like build.sh.
set -e
export MSYS_NO_PATHCONV=1
cd "$(dirname "$0")/.."
OUT=../build/native/test
mkdir -p "$OUT"
[ -n "$LLVM_BIN" ] && PATH="$LLVM_BIN:$PATH"
# every Log format string uses only what vfmt.h supports (%s %d %u %x %p): anything else crashes the game (fmtcheck.py)
python -I ../tools/re/fmtcheck.py .
# every RVNG_* Lua function name fits UE4SS's 15-character small string: a longer one is never registered (0.5.6:
# RVNG_PlaneWeapons, 17, was nil in Lua)
long=$(grep -o '{ "RVNG_[A-Za-z0-9_]*"' rvng_rt.c | sed 's/{ "//; s/"//' | awk 'length($0) > 15')
if [ -n "$long" ]; then echo "Lua function names over 15 characters: $long"; exit 1; fi
for lib in kernel32 ucrtheap winhttp bcrypt; do
    llvm-dlltool -m i386:x86-64 -d $lib.def -l "$OUT/$lib.lib"
done
clang --target=x86_64-pc-windows-msvc -O1 -ffreestanding -fno-builtin -nostdlibinc \
      -fno-stack-protector -funwind-tables -Wall -Wextra -Werror -Wno-unused-function \
      -c tests/rt_test.c -o "$OUT/rt_test.obj"
lld-link /nodefaultlib /entry:TestMain /subsystem:console /out:"$OUT/rt_test.exe" \
         "$OUT/rt_test.obj" "$OUT/kernel32.lib" "$OUT/ucrtheap.lib" "$OUT/winhttp.lib" "$OUT/bcrypt.lib"
"$OUT/rt_test.exe"
