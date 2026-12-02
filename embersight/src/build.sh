#!/bin/sh
# Builds embersight.dll without the Windows SDK (clang + lld-link, import libs from .def files)
set -e
cd "$(dirname "$0")"
mkdir -p out
printf 'LIBRARY kernel32.dll\nEXPORTS\nLoadLibraryA@4\nGetModuleHandleA@4\nGetProcAddress@8\nGetSystemDirectoryA@8\nGetModuleFileNameA@12\nVirtualProtect@16\nVirtualQuery@12\nGetPrivateProfileIntA@16\nWritePrivateProfileStringA@16\nCreateFileA@28\nWriteFile@20\nCloseHandle@4\nGetFileAttributesA@4\nCreateDirectoryA@8\nGetCurrentProcessId@0\n' > out/kernel32.def
printf 'LIBRARY user32.dll\nEXPORTS\nwsprintfA\nGetAsyncKeyState@4\nGetForegroundWindow@0\nGetWindowThreadProcessId@8\n' > out/user32.def
llvm-dlltool -m i386 -k -d out/kernel32.def -l out/kernel32.lib
llvm-dlltool -m i386 -k -d out/user32.def -l out/user32.lib
# Exports: DirectInput8Create (the EXE imports it by name from "embersight" instead of DINPUT8.dll),
# ES_* interface, DG_Register = ES_Register for panels written for dragon_gfx 1.01
printf 'LIBRARY embersight.dll\nEXPORTS\nDirectInput8Create=_ES_DirectInput8Create@20\nES_Register=_ES_Register@4\nES_GetState=_ES_GetState@4\nES_Render=_ES_Render@16\nDG_Register=_ES_Register@4\nES_DrawPass=_ES_DrawPass@4\nES_KeepHud=_ES_KeepHud@0\nES_Show=_ES_Show@8\n' > out/embersight.def
clang --target=i686-pc-windows-msvc -O2 -ffreestanding -fno-stack-protector -mno-stack-arg-probe -msse2 \
      -Wall -Wno-unused-parameter -c embersight.c -o out/embersight.obj
lld-link /dll /entry:DllMain /nodefaultlib /subsystem:windows /machine:x86 /safeseh:no /dynamicbase /nxcompat \
      /def:out/embersight.def out/embersight.obj out/kernel32.lib out/user32.lib /out:out/embersight.dll
echo OK
