#!/usr/bin/env bash
# Compila o plugin NFSR (Need for Speed Rivals). Reutiliza o toolchain e o GoldHEN SDK
# do projeto RB4DX-PS5. Uso: build.sh [saida.prx]
set -e
RB4="${NFSR_DEPS:-D:/Cs/Desktop/RB4DX-PS5}"          # pasta que tem deps/oo (OpenOrbis) e deps/GoldHEN_Plugins_SDK
ROOT="$(cd "$(dirname "$0")/.." && pwd -W 2>/dev/null || (cd "$(dirname "$0")/.." && pwd))"
TC="$RB4/deps/oo/OpenOrbis/PS4Toolchain"
SDK="$RB4/deps/GoldHEN_Plugins_SDK"
LLVM="/c/Program Files/LLVM/bin"
CC="$LLVM/clang.exe"; LD="$LLVM/ld.lld.exe"; AR="$LLVM/llvm-ar.exe"
SRC="$ROOT/plugin_consoles"; OUT="${1:-$ROOT/out/NFSR-Plugin.prx}"
BASE="--target=x86_64-pc-freebsd12-elf -fPIC -funwind-tables -c -isysroot $TC -isystem $RB4/deps/oo-src/include -isystem $TC/include"

# SDK estatico (reusa o build do RB4 se existir)
SB="$RB4/build/sdk"; mkdir -p "$SB"
if [ ! -f "$SB/libGoldHEN_Hook.a" ]; then
  for f in "$SDK"/source/*.c; do "$CC" $BASE -DDEBUG=0 -D__USE_KLOG__ -I"$SDK/include" -o "$SB/$(basename "${f%.c}").o" "$f"; done
  "$AR" rcs "$SB/libGoldHEN_Hook.a" "$SB"/*.o
  "$CC" $BASE -I"$SDK/include" -o "$SB/crtprx.o" "$SDK/crt/crtprx.c"
fi
# headers no formato <GoldHEN/Common.h>
mkdir -p "$RB4/build/inc"; rm -rf "$RB4/build/inc/GoldHEN"; cp -r "$SDK/include" "$RB4/build/inc/GoldHEN"

PB="$ROOT/build/plugin"; rm -rf "$PB"; mkdir -p "$PB" "$(dirname "$OUT")"
for f in "$SRC"/source/*.c; do
  "$CC" $BASE -D__USE_KLOG__ -D__FINAL__=1 -I"$RB4/build/inc" -I"$SDK/include" -I"$SRC/include" -O2 -fno-builtin-bcmp -o "$PB/$(basename "${f%.c}").o" "$f"
done
"$LD" "$SB/crtprx.o" "$PB"/*.o -o "$PB/plugin.elf" -m elf_x86_64 -pie --script "$TC/link.x" -e _init --eh-frame-hdr -L"$TC/lib" -L"$SB" -lGoldHEN_Hook -lkernel -lSceLibcInternal -lSceSysmodule
OO_PS4_TOOLCHAIN="$TC" "$TC/bin/windows/create-fself.exe" -in="$PB/plugin.elf" -out="$PB/plugin.oelf" --lib="$OUT" --paid 0x3800000000000011
ls -la "$OUT"
