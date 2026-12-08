#!/usr/bin/env sh
# Cross-builds xinput9_1_0.dll with clang + lld-link (no Windows SDK or CRT needed).
# Requires: clang, lld-link, llvm-dlltool
set -e
cd "$(dirname "$0")"
mkdir -p build
llvm-dlltool -m i386:x86-64 -d src/kernel32.def -l build/kernel32.lib
llvm-dlltool -m i386:x86-64 -d src/user32.def -l build/user32.lib
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector \
      -mno-stack-arg-probe -Wall -Wextra -c src/zero_menu_speed.c -o build/zms.obj
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector \
      -mno-stack-arg-probe -Wall -Wextra -c src/profiler.c -o build/prof.obj
clang --target=x86_64-pc-windows-msvc -O2 -ffreestanding -fno-builtin -fno-stack-protector \
      -mno-stack-arg-probe -Wall -Wextra -c src/crashlog.c -o build/crash.obj
lld-link /dll /nodefaultlib /entry:DllMain /machine:x64 /subsystem:windows /opt:ref \
         /def:src/exports.def /out:build/xinput9_1_0.dll build/zms.obj build/prof.obj build/crash.obj build/kernel32.lib build/user32.lib
echo "built build/xinput9_1_0.dll"
