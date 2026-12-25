#!/bin/sh
# Assembles enginefix.s and prints the patch entries for mods.json ("old" bytes are read from the original EXE).
# Call: PATH="$PATH:/c/Program Files/LLVM/bin" sh enginefix_build.sh <original TheIOfTheDragon.exe>
set -e
EXE=$1; OUT=${2:-$(mktemp -d)}; cd "$(dirname "$0")"
SITES="5D67AA 5D681B 5D682E 5D6856 5D686A 5D68CE 56DFE0 4B5B4F"
clang --target=i386-unknown-none-elf -c enginefix.s -o "$OUT/e.o"
A="--section-start=.cave=0x61A340"; for s in $SITES; do A="$A --section-start=.p$s=0x$s"; done
ld.lld -m elf_i386 -e 0 --no-check-sections $A "$OUT/e.o" -o "$OUT/e.elf"
hex() { od -An -v -t x1 "$@" | tr -d ' \n'; }
for s in cave $(for s in $SITES; do echo "p$s"; done); do
  llvm-objcopy -O binary --only-section=".$s" "$OUT/e.elf" "$OUT/$s.bin"
  [ $s = cave ] && va=61A340 || va=${s#p}
  off=$((0x$va - 0x400000)); n=$(wc -c < "$OUT/$s.bin")
  printf '{ "offset": "0x%X", "old": "%s", "new": "%s" }\n' $off "$(hex -j $off -N $n "$EXE")" "$(hex "$OUT/$s.bin")"
done
