# Engine Fixes - patch code of the mod patcher entry "enginefix" (no DLL, bytes go into mods.json).
# Section .cave is placed at VA 0x61A340 (file offset 0x21A340), unused zero bytes at the end of .text.
# Section names .pXXXXXX = patch site at that VA. Build: enginefix_build.sh
    .intel_syntax noprefix

    .set APP,              0x65AF70     # App* (global)
    .set GetTime,          0x467FD0     # double __thiscall App::GetTime: seconds since frame start
    .set GetModuleHandleA, 0x61B148     # import table entry
    .set BUDGET,           0x6292D0     # double 0.03, read only by Shadow_Recalc (0x56DFE0)

    .section .cave,"ax"
# ---------- 1. D3DX: use the already loaded user32/advapi32 instead of searching the disk ----------
# Not found (should not happen): original LoadLibraryA path.
c_user32:                               # edi = D3DX object
    push 0x962000                       # "user32"
    call dword ptr ds:[GetModuleHandleA]
    test eax, eax
    jne 1f
    .byte 0xE9; .long 0x5D6807 - (. + 4)
1:  mov [edi + 4], eax
    .byte 0xE9; .long 0x5D67AC - (. + 4)

c_advapi32:                             # ebp = D3DX object
    push 0x9620A0                       # "advapi32"
    call dword ptr ds:[GetModuleHandleA]
    test eax, eax
    jne 1f
    .byte 0xE9; .long 0x5D68A9 - (. + 4)
1:  mov [ebp + 8], eax
    .byte 0xE9; .long 0x5D686C - (. + 4)

# ---------- 2. Shadow recalculation: budget = max(16 ms, now + 4 ms) since frame start instead of 30 ms ----------
c_shadow:                               # ecx = this
    push ecx
    mov ecx, dword ptr ds:[APP]
    .byte 0xE8; .long GetTime - (. + 4)
    fadd dword ptr ds:[c_min]
    fld dword ptr ds:[c_target]
    fcomi st(0), st(1)
    fcmovb st(0), st(1)
    fstp qword ptr ds:[BUDGET]
    fstp st(0)
    pop ecx
    push ebp                            # replaced prologue
    mov ebp, esp
    and esp, -8
    .byte 0xE9; .long 0x56DFE6 - (. + 4)

# ---------- 3. Save thumbnail / screenshot: back buffer cannot be locked (forced antialiasing) ----------
c_shot:                                 # eax = result of LockRect, esi = renderer
    test eax, eax
    js 1f
    mov edx, [esp + 0x10]               # replaced code: pBits, Pitch
    mov eax, [esp + 0x0C]
    test edx, edx
    je 1f
    .byte 0xE9; .long 0x4B5B57 - (. + 4)
1:  mov ecx, dword ptr ds:[APP]
    mov byte ptr [ecx + 0x11145], 0     # drop the screenshot request
    cmp byte ptr [ecx + 0x124], 0       # save thumbnail requested?
    je 2f
    mov byte ptr [ecx + 0x124], 0
    mov byte ptr [ecx + 0x125], 1       # done, black 128x128 thumbnail (same as the game does with MultiSampling)
    push edi
    lea edi, [ecx + 0x128]
    mov ecx, 0x4000
    xor eax, eax
    rep stosd
    pop edi
2:  .byte 0xE9; .long 0x4B5B6E - (. + 4)    # release the surface, no UnlockRect

    .balign 4
c_target: .float 0.016
c_min:    .float 0.004

# ---------- patch sites ----------
    .section .p5D67AA,"ax"              # je 0x5D6807 -> je 0x5D681B (padding)
    .byte 0x74, 0x5D681B - 0x5D67AC
    .section .p5D681B,"ax"
    .byte 0xE9; .long c_user32 - (. + 4)
    .section .p5D682E,"ax"              # je 0x5D683E -> jmp 0x5D6837 (no FreeLibrary)
    .byte 0xEB, 0x5D6837 - 0x5D6830
    .section .p5D6856,"ax"
    .byte 0xE9; .long c_advapi32 - (. + 4)
    .section .p5D686A,"ax"              # je 0x5D68A9 -> je 0x5D6856 (padding)
    .byte 0x74, (0x5D6856 - 0x5D686C) & 0xFF
    .section .p5D68CE,"ax"              # je 0x5D68DE -> jmp 0x5D68D7 (no FreeLibrary)
    .byte 0xEB, 0x5D68D7 - 0x5D68D0
    .section .p56DFE0,"ax"
    .byte 0xE9; .long c_shadow - (. + 4)
    nop
    .section .p4B5B4F,"ax"
    .byte 0xE9; .long c_shot - (. + 4)
    nop
    nop
    nop
