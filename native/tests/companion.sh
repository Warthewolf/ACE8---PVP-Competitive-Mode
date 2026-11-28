#!/bin/sh
# companion.sh : builds tests/companion_test.exe (the runtime's companion outside the game) and runs its offline checks.
# tests/companion.test.js then runs it against a server on this PC. Needs LLVM like build.sh.
set -e
export MSYS_NO_PATHCONV=1
cd "$(dirname "$0")/.."
OUT=../build/native/test
mkdir -p "$OUT"
[ -n "$LLVM_BIN" ] && PATH="$LLVM_BIN:$PATH"
python -I ../tools/re/fmtcheck.py .
for lib in kernel32 ucrtheap winhttp bcrypt; do
    llvm-dlltool -m i386:x86-64 -d $lib.def -l "$OUT/$lib.lib"
done
clang --target=x86_64-pc-windows-msvc -O1 -ffreestanding -fno-builtin -nostdlibinc \
      -fno-stack-protector -funwind-tables -Wall -Wextra -Werror -Wno-unused-function \
      -c tests/companion_test.c -o "$OUT/companion_test.obj"
lld-link /nodefaultlib /entry:TestMain /subsystem:console /out:"$OUT/companion_test.exe" \
         "$OUT/companion_test.obj" "$OUT/kernel32.lib" "$OUT/ucrtheap.lib" "$OUT/winhttp.lib" "$OUT/bcrypt.lib"
"$OUT/companion_test.exe" unit
