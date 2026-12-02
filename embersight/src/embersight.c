/* embersight.dll (EmberSight) - shared overlay for mods of "The I of the Dragon", version see ES_VER
 * Interface: embersight.h. Changes: CHANGELOG.md.
 * Loaded by the patched EXE instead of DINPUT8.dll (import name "embersight", the loader adds .dll)
 * and forwards DirectInput8Create to the real dinput8.dll (InstallDir\dinput8.dll if present,
 * otherwise the system one).
 *
 * Drawing: EXE IAT entry Direct3DCreate8 (VA 0x61B334) -> IDirect3D8::CreateDevice(15) ->
 * Device::Present(15). EmberSight draws all panels in its Present hook - unless a host (dragon_gfx)
 * calls ES_Render from its own overlay pass (native resolution, after its UI scaling). Then the own
 * pass is skipped as long as the host keeps calling.
 * Mouse: own DirectInput mouse device; the game mouse is blocked while a panel wants the mouse
 * (DInput device VTable 9/10 GetDeviceState/GetDeviceData).
 * Hub (v0.02): Insert ([Overlay] HubKey) opens EmberSight: dimmed screen, start bar with one button per ESF_HUB
 * panel, the opened panels as windows. While open and in game (v0.03, independent of other mods):
 * - game paused: the main loop gets its time speed at 0x46D90A (call 0x4E6050); that call goes to speed_stub,
 *   which returns 0.0 like the game pause (not in a network game, IsNetGame 0x46A3C0);
 * - HUD hidden: Device DrawPrimitive/Indexed/UP (vtable 70-73) skip 2D (RHW) draws with the game's UI code
 *   (0x4E5000-0x4F7FFF) in the call chain, except unit code 0x47xxxx, plus the target circle (caller 0x459308)
 *   - same rules as dragon_gfx's HUD key.
 * Settings: embersight-mod\embersight.ini ([Overlay] Language, Zoom, Scale, MouseSpeed, HubKey; [Panels]).
 *
 * Built without CRT: clang --target=i686-pc-windows-msvc, lld-link (see build.sh). */
#define ES_VER "0.08"
#define ES_DIR "embersight-mod"

typedef unsigned long DWORD; typedef int BOOL; typedef void *HANDLE, *HMODULE, *HWND;
typedef long HRESULT; typedef unsigned int UINT; typedef unsigned char BYTE; typedef unsigned short WORD;
typedef struct { DWORD a; WORD b, c; BYTE d[8]; } GUID;
#define WINAPI __stdcall
#define IMP __declspec(dllimport)
IMP HMODULE WINAPI LoadLibraryA(const char*);
IMP HMODULE WINAPI GetModuleHandleA(const char*);
IMP void*   WINAPI GetProcAddress(HMODULE, const char*);
IMP UINT    WINAPI GetSystemDirectoryA(char*, UINT);
IMP DWORD   WINAPI GetModuleFileNameA(HMODULE, char*, DWORD);
IMP BOOL    WINAPI VirtualProtect(void*, DWORD, DWORD, DWORD*);
IMP DWORD   WINAPI VirtualQuery(const void*, void*, DWORD);
IMP UINT    WINAPI GetPrivateProfileIntA(const char*, const char*, int, const char*);
IMP BOOL    WINAPI WritePrivateProfileStringA(const char*, const char*, const char*, const char*);
IMP HANDLE  WINAPI CreateFileA(const char*, DWORD, DWORD, void*, DWORD, DWORD, HANDLE);
IMP BOOL    WINAPI WriteFile(HANDLE, const void*, DWORD, DWORD*, void*);
IMP BOOL    WINAPI CloseHandle(HANDLE);
IMP DWORD   WINAPI GetFileAttributesA(const char*);
IMP BOOL    WINAPI CreateDirectoryA(const char*, void*);
IMP int __cdecl wsprintfA(char*, const char*, ...);
IMP short   WINAPI GetAsyncKeyState(int);
IMP HWND    WINAPI GetForegroundWindow(void);
IMP DWORD   WINAPI GetWindowThreadProcessId(HWND, DWORD*);
IMP DWORD   WINAPI GetCurrentProcessId(void);

#include "embersight.h"

#define VT(o) (*(void ***)(o))
void *memset(void *d, int c, unsigned n) { BYTE *p = d; while (n--) *p++ = (BYTE)c; return d; }
void *memcpy(void *d, const void *s, unsigned n) { BYTE *p = d; const BYTE *q = s; while (n--) *p++ = *q++; return d; }
int _fltused = 0;
static int slen(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void scpy(char *d, const char *s) { while ((*d++ = *s++)); }
static void scat(char *d, const char *s) { scpy(d + slen(d), s); }
static void ncpy(char *d, const char *s, int n) { while (--n > 0 && *s) *d++ = *s++; *d = 0; }
static int ieq(const char *a, const char *b) { for (;; a++, b++) { int x = *a, y = *b; if (x >= 97 && x <= 122) x -= 32; if (y >= 97 && y <= 122) y -= 32; if (x != y) return 0; if (!x) return 1; } }

static HMODULE g_self;
static char g_dir[300], g_ini[300], g_log[300];
static void logw(const char *msg)
{
    HANDLE f = CreateFileA(g_log, 4 /*FILE_APPEND_DATA*/, 3, 0, 4 /*OPEN_ALWAYS*/, 0x80, 0); DWORD w;
    if (f == (HANDLE)-1) return;
    WriteFile(f, msg, slen(msg), &w, 0); WriteFile(f, "\r\n", 2, &w, 0); CloseHandle(f);
}
static void ini_set(const char *sec, const char *key, int v) { char t[16]; wsprintfA(t, "%d", v); WritePrivateProfileStringA(sec, key, t, g_ini); }
static void *hook_slot(void **vt, int idx, void *fn)
{
    void **slot = &vt[idx], *old = *slot; DWORD op;
    if (old == fn) return 0;
    VirtualProtect(slot, 4, 0x04, &op); *slot = fn; VirtualProtect(slot, 4, op, &op);
    return old;
}
static void set_slot(void **slot, void *fn) { DWORD op; VirtualProtect(slot, 4, 0x04, &op); *slot = fn; VirtualProtect(slot, 4, op, &op); }
typedef struct { void *base, *abase; DWORD aprot, size, state, prot, type; } MBI;
static int rd(const void *p, DWORD n)
{
    MBI m;
    if ((DWORD)p < 0x10000 || !VirtualQuery(p, &m, sizeof(m))) return 0;
    if (m.state != 0x1000 || (m.prot & 0x101) || !(m.prot & 0xEE)) return 0;
    return (DWORD)p + n <= (DWORD)m.base + m.size;
}

/* settings (shared by all panels) */
static int g_en, g_zoom = 100, g_zoomreq, g_scale, g_mspeed = 100, g_hubkey = 0x2D, g_opthud = 1, g_optpause = 1, g_mode = 0;   /* v0.04: switches HUD AUS / PAUSE; v0.07: g_mode 1 = hub, 0 = single */

/* ======================================================================= */
/* dinput8 forwarding                                                        */
/* ======================================================================= */
typedef HRESULT (WINAPI *PFN_DI8Create)(HMODULE, DWORD, const GUID*, void**, void*);
static HMODULE g_di8;
static PFN_DI8Create di8_real(void)
{
    static PFN_DI8Create f; char p[300];
    if (f) return f;
    if (!g_di8) {
        scpy(p, g_dir); scat(p, "dinput8.dll");
        if (GetFileAttributesA(p) == (DWORD)-1) { GetSystemDirectoryA(p, 260); scat(p, "\\dinput8.dll"); }
        g_di8 = LoadLibraryA(p);
        { char b[340]; wsprintfA(b, "dinput8: %s -> %s", p, g_di8 ? "ok" : "FEHLER"); logw(b); }
    }
    if (g_di8) f = (PFN_DI8Create)GetProcAddress(g_di8, "DirectInput8Create");
    return f;
}
HRESULT WINAPI ES_DirectInput8Create(HMODULE inst, DWORD ver, const GUID *iid, void **out, void *outer)
{
    PFN_DI8Create f = di8_real();
    if (!f) { if (out) *out = 0; return (HRESULT)0x80004005; }
    return f(inst, ver, iid, out, outer);
}

/* ======================================================================= */
/* Mouse: own DInput device + blocking of the game mouse                     */
/* ======================================================================= */
static const GUID IID_DI8A = {0xBF798030,0x483A,0x4DA2,{0xAA,0x99,0x5D,0x64,0xED,0x36,0x97,0x00}};
static const GUID IID_DI8W = {0xBF798031,0x483A,0x4DA2,{0xAA,0x99,0x5D,0x64,0xED,0x36,0x97,0x00}};
static const GUID GUID_SysMouse = {0x6F1D2B60,0xD5A0,0x11CF,{0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00}};
static const GUID GUID_XAxis = {0xA36D02E0,0xC9F3,0x11CF,{0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00}};
static const GUID GUID_YAxis = {0xA36D02E1,0xC9F3,0x11CF,{0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00}};
static const GUID GUID_ZAxis = {0xA36D02E2,0xC9F3,0x11CF,{0xBF,0xC7,0x44,0x45,0x53,0x54,0x00,0x00}};
typedef struct { const GUID *g; DWORD ofs, type, flags; } DIOBJFMT;
typedef struct { DWORD size, objsize, flags, datasize, nobjs; const DIOBJFMT *objs; } DIDATAFMT;
#define ANYINST 0x00FFFF00
#define OPT     0x80000000
static const DIOBJFMT mouse_objs[] = {
    { &GUID_XAxis, 0, 0x03 | ANYINST, 0 }, { &GUID_YAxis, 4, 0x03 | ANYINST, 0 },
    { &GUID_ZAxis, 8, 0x03 | ANYINST | OPT, 0 },
    { 0, 12, 0x0C | ANYINST, 0 }, { 0, 13, 0x0C | ANYINST, 0 },
    { 0, 14, 0x0C | ANYINST | OPT, 0 }, { 0, 15, 0x0C | ANYINST | OPT, 0 } };
static const DIDATAFMT mouse_fmt = { 24, 16, 2 /*DIDF_RELAXIS*/, 16, 7, mouse_objs };
typedef struct { long x, y, z; BYTE b[4]; } DIMOUSE;
typedef HRESULT (WINAPI *PFN_v)(void*);
typedef HRESULT (WINAPI *PFN_vp)(void*, void*);
typedef HRESULT (WINAPI *PFN_upv)(void*, DWORD, void*);
typedef HRESULT (WINAPI *PFN_DICreateDev)(void*, const GUID*, void**, void*);
typedef HRESULT (WINAPI *PFN_GetState)(void*, DWORD, void*);
typedef HRESULT (WINAPI *PFN_GetData)(void*, DWORD, void*, DWORD*, DWORD);
static struct { void **vt; PFN_vp caps; PFN_GetState st; PFN_GetData dt; } g_divt[2]; static int g_ndivt;
static struct { void *dev; int mouse; } g_devs[16]; static int g_ndevs;
static void *g_mouse; static volatile int g_mousemode;
static int g_cx, g_cy, g_btn, g_prevbtn, g_wheel; static long g_accx, g_accy, g_accz;

static int vt_idx(void *dev) { int i; for (i = 0; i < g_ndivt; i++) if (g_divt[i].vt == VT(dev)) return i; return -1; }
static int is_mouse(void *dev, int vi)
{
    int i; DWORD caps[11];
    for (i = 0; i < g_ndevs; i++) if (g_devs[i].dev == dev) return g_devs[i].mouse;
    memset(caps, 0, sizeof(caps)); caps[0] = 44;
    g_divt[vi].caps(dev, caps);
    i = (caps[2] & 0xFF) == 0x12;   /* DI8DEVTYPE_MOUSE */
    if (g_ndevs < 16) { g_devs[g_ndevs].dev = dev; g_devs[g_ndevs].mouse = i; g_ndevs++; }
    return i;
}
static HRESULT WINAPI hk_GetState(void *dev, DWORD cb, void *data)
{
    int vi = vt_idx(dev); HRESULT hr;
    if (vi < 0) return -1;
    hr = g_divt[vi].st(dev, cb, data);
    if (hr >= 0 && g_mousemode && dev != g_mouse && data && is_mouse(dev, vi)) memset(data, 0, cb);
    return hr;
}
static HRESULT WINAPI hk_GetData(void *dev, DWORD cbo, void *rg, DWORD *inout, DWORD fl)
{
    int vi = vt_idx(dev); HRESULT hr;
    if (vi < 0) return -1;
    hr = g_divt[vi].dt(dev, cbo, rg, inout, fl);
    if (hr >= 0 && g_mousemode && inout && dev != g_mouse && is_mouse(dev, vi)) *inout = 0;
    return hr;
}
static void hook_divt(void *dev)
{
    void **vt = VT(dev); int i; void *a, *b;
    for (i = 0; i < g_ndivt; i++) if (g_divt[i].vt == vt) return;
    if (g_ndivt >= 2) return;
    a = hook_slot(vt, 9, (void *)hk_GetState); b = hook_slot(vt, 10, (void *)hk_GetData);
    if (!a || !b) return;
    g_divt[g_ndivt].vt = vt; g_divt[g_ndivt].caps = (PFN_vp)vt[3];
    g_divt[g_ndivt].st = (PFN_GetState)a; g_divt[g_ndivt].dt = (PFN_GetData)b;
    g_ndivt++;
}
static void init_input(HWND wnd)
{
    PFN_DI8Create create = di8_real(); void *di; int k; char buf[96];
    static int done; if (done) return; done = 1;
    if (!create) { logw("FEHLER: dinput8 nicht verfuegbar, keine Overlay-Maus"); return; }
    for (k = 0; k < 2; k++) {
        void *dev = 0;
        if (create(g_self, 0x0800, k ? &IID_DI8W : &IID_DI8A, &di, 0) < 0) continue;
        if (((PFN_DICreateDev)VT(di)[3])(di, &GUID_SysMouse, &dev, 0) >= 0 && dev) {
            hook_divt(dev);
            if (!k) {
                HRESULT h1 = ((PFN_vp)VT(dev)[11])(dev, (void *)&mouse_fmt);
                HRESULT h2 = ((PFN_upv)VT(dev)[13])(dev, (DWORD)wnd, (void *)(0x2 | 0x8));   /* NONEXCLUSIVE|BACKGROUND */
                wsprintfA(buf, "Overlay-Maus: SetDataFormat=0x%08X Coop=0x%08X", h1, h2); logw(buf);
                if (h1 >= 0) { g_mouse = dev; continue; }
            }
            ((PFN_v)VT(dev)[2])(dev);   /* Release (vtable stays hooked) */
        }
    }
    wsprintfA(buf, "DInput-Hooks: %d VTable(s)", g_ndivt); logw(buf);
}
static int read_mouse(int W, int H)
{
    DIMOUSE ms; int vi;
    g_btn = 0; g_wheel = 0;
    if (!g_mouse || (vi = vt_idx(g_mouse)) < 0) return 0;
    ((PFN_v)VT(g_mouse)[7])(g_mouse);   /* Acquire */
    if (g_divt[vi].st(g_mouse, sizeof(ms), &ms) < 0) return 0;
    g_accx += ms.x * g_mspeed; g_accy += ms.y * g_mspeed; g_accz += ms.z;
    g_cx += g_accx / 100; g_accx %= 100; g_cy += g_accy / 100; g_accy %= 100;
    g_wheel = g_accz / 120; g_accz %= 120;
    if (g_cx < 0) g_cx = 0; if (g_cx > W - 1) g_cx = W - 1;
    if (g_cy < 0) g_cy = 0; if (g_cy > H - 1) g_cy = H - 1;
    g_btn = (ms.b[0] & 0x80) != 0;
    return 1;
}

/* ======================================================================= */
/* Drawing: 5x7 bitmap font as rectangles (same font and colours as the ROAR trainer)  */
/* ======================================================================= */
static const BYTE font_digits[10][7] = {
 {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,2,4,8,31},{31,2,4,2,1,17,14},{2,6,10,18,31,2,2},
 {31,16,30,1,1,17,14},{6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},{14,17,17,15,1,2,12}};
static const BYTE font_alpha[26][7] = {
 {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},{14,17,16,16,16,17,14},{28,18,17,17,17,18,28},
 {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},{14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
 {14,4,4,4,4,4,14},{7,2,2,2,2,18,12},{17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
 {17,27,21,21,17,17,17},{17,17,25,21,19,17,17},{14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
 {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},{15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
 {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},{17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
 {17,17,17,10,4,4,4},{31,1,2,4,8,16,31}};
static const char punct_ch[] = ".:-/%()=<>,+*!?'_";
static const BYTE font_punct[17][7] = {
 {0,0,0,0,0,12,12},{0,12,12,0,12,12,0},{0,0,0,31,0,0,0},{0,1,2,4,8,16,0},{24,25,2,4,8,19,3},
 {2,4,8,8,8,4,2},{8,4,2,2,2,4,8},{0,0,31,0,31,0,0},{2,4,8,16,8,4,2},{8,4,2,1,2,4,8},{0,0,0,0,12,4,8},{0,4,4,31,4,4,0},
 {0,4,21,14,21,4,0},{4,4,4,4,4,0,4},{14,17,1,2,4,0,4},{4,4,8,0,0,0,0},{0,0,0,0,0,0,31}};
static const BYTE *glyph(char c)
{
    int i;
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c >= '0' && c <= '9') return font_digits[c - '0'];
    if (c >= 'A' && c <= 'Z') return font_alpha[c - 'A'];
    for (i = 0; punct_ch[i]; i++) if (punct_ch[i] == c) return font_punct[i];
    return 0;
}

enum { D_Release = 2, D_GetCreationParameters = 9, D_GetBackBuffer = 16, D_BeginScene = 34, D_EndScene = 35,
       D_SetViewport = 40, D_GetViewport = 41, D_SetRenderState = 50, D_GetRenderState = 51, D_GetTexture = 60,
       D_SetTexture = 61, D_GetTSS = 62, D_SetTSS = 63, D_DrawPrimitiveUP = 72, D_SetVertexShader = 76,
       D_GetVertexShader = 77, D_SetPixelShader = 88, D_GetPixelShader = 89, S_GetDesc = 8 };
typedef HRESULT (WINAPI *PFN_u)(void*, DWORD);
typedef HRESULT (WINAPI *PFN_uu)(void*, DWORD, DWORD);
typedef HRESULT (WINAPI *PFN_up)(void*, DWORD, DWORD*);
typedef HRESULT (WINAPI *PFN_uup)(void*, DWORD, DWORD, DWORD*);
typedef HRESULT (WINAPI *PFN_uuu)(void*, DWORD, DWORD, DWORD);
typedef HRESULT (WINAPI *PFN_p)(void*, DWORD*);
typedef HRESULT (WINAPI *PFN_upp)(void*, DWORD, void**);
typedef HRESULT (WINAPI *PFN_uupp)(void*, DWORD, DWORD, void**);
typedef HRESULT (WINAPI *PFN_DPUP)(void*, DWORD, UINT, const void*, UINT);

typedef struct { float x, y, z, rhw; DWORD col; } VTX;
#define MAXV 24000
static VTX g_v[MAXV]; static int g_nv, g_nflush;
static void *g_dev; static int g_s = 1; static float g_k = 1;
static int g_W = 800, g_H = 600, g_uw = 800, g_uh = 600;   /* render size, UI size (render / zoom) */

static const DWORD rs_ids[] = { 7, 8, 14, 15, 19, 20, 22, 27, 28, 29, 52, 136, 137, 168, 171, 151 };
#define NRS (sizeof(rs_ids) / sizeof(rs_ids[0]))
static const DWORD rs_val[NRS] = { 0, 3, 0, 0, 5, 6, 1, 1, 0, 0, 0, 1, 0, 0xF, 1, 0 };
static const DWORD ts_ids[] = { 1, 2, 4, 5 };
static const DWORD ts_val[] = { 2, 0, 2, 0 };
static struct { int on, vpok; DWORD rs[NRS], ts[4], ts1c, ts1a, vs, ps, vpo[6]; void *tex; } g_sc;   /* own scene (no host) */
static int g_inscene;   /* host pass: states are already set */

static void scene_begin(void)
{
    void *dev = g_dev; DWORD vpf[6]; unsigned i;
    if (g_sc.on || g_inscene) return;
    if (((PFN_v)VT(dev)[D_BeginScene])(dev) < 0) return;
    g_sc.on = 1; g_sc.tex = 0; g_sc.ps = 0;
    g_sc.vpok = ((PFN_vp)VT(dev)[D_GetViewport])(dev, g_sc.vpo) >= 0;
    vpf[0] = vpf[1] = 0; vpf[2] = g_W; vpf[3] = g_H; ((float *)vpf)[4] = 0; ((float *)vpf)[5] = 1;
    ((PFN_vp)VT(dev)[D_SetViewport])(dev, vpf);
    for (i = 0; i < NRS; i++) ((PFN_up)VT(dev)[D_GetRenderState])(dev, rs_ids[i], &g_sc.rs[i]);
    for (i = 0; i < 4; i++) ((PFN_uup)VT(dev)[D_GetTSS])(dev, 0, ts_ids[i], &g_sc.ts[i]);
    ((PFN_uup)VT(dev)[D_GetTSS])(dev, 1, 1, &g_sc.ts1c); ((PFN_uup)VT(dev)[D_GetTSS])(dev, 1, 4, &g_sc.ts1a);
    ((PFN_upp)VT(dev)[D_GetTexture])(dev, 0, &g_sc.tex);
    ((PFN_p)VT(dev)[D_GetVertexShader])(dev, &g_sc.vs);
    ((PFN_p)VT(dev)[D_GetPixelShader])(dev, &g_sc.ps);
    for (i = 0; i < NRS; i++) ((PFN_uu)VT(dev)[D_SetRenderState])(dev, rs_ids[i], rs_val[i]);
    for (i = 0; i < 4; i++) ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 0, ts_ids[i], ts_val[i]);
    ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 1, 1, 1); ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 1, 4, 1);
    ((PFN_upv)VT(dev)[D_SetTexture])(dev, 0, 0);
    ((PFN_u)VT(dev)[D_SetPixelShader])(dev, 0);
    ((PFN_u)VT(dev)[D_SetVertexShader])(dev, 0x44 /*XYZRHW|DIFFUSE*/);
}
static void scene_end(void)
{
    void *dev = g_dev; unsigned i;
    if (!g_sc.on) return;
    g_sc.on = 0;
    for (i = 0; i < NRS; i++) ((PFN_uu)VT(dev)[D_SetRenderState])(dev, rs_ids[i], g_sc.rs[i]);
    for (i = 0; i < 4; i++) ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 0, ts_ids[i], g_sc.ts[i]);
    ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 1, 1, g_sc.ts1c); ((PFN_uuu)VT(dev)[D_SetTSS])(dev, 1, 4, g_sc.ts1a);
    ((PFN_upv)VT(dev)[D_SetTexture])(dev, 0, g_sc.tex);
    if (g_sc.tex) ((PFN_v)VT(g_sc.tex)[D_Release])(g_sc.tex);
    ((PFN_u)VT(dev)[D_SetPixelShader])(dev, g_sc.ps);
    ((PFN_u)VT(dev)[D_SetVertexShader])(dev, g_sc.vs);
    if (g_sc.vpok) ((PFN_vp)VT(dev)[D_SetViewport])(dev, g_sc.vpo);
    ((PFN_v)VT(dev)[D_EndScene])(dev);
}
static void flush(void)
{
    if (g_nv) { scene_begin(); if (g_sc.on || g_inscene) ((PFN_DPUP)VT(g_dev)[D_DrawPrimitiveUP])(g_dev, 4 /*TRIANGLELIST*/, g_nv / 3, g_v, sizeof(VTX)); }
    g_nv = 0; g_nflush++;
}
static void quad(float x, float y, float w, float h, DWORD c)   /* render pixels */
{
    VTX *v; int i;
    if (g_nv + 6 > MAXV) flush();
    x -= 0.5f; y -= 0.5f;
    v = &g_v[g_nv]; g_nv += 6;
    v[0].x = x;     v[0].y = y;     v[1].x = x + w; v[1].y = y;     v[2].x = x;     v[2].y = y + h;
    v[3].x = x + w; v[3].y = y;     v[4].x = x + w; v[4].y = y + h; v[5].x = x;     v[5].y = y + h;
    for (i = 0; i < 6; i++) { v[i].z = 0; v[i].rhw = 1; v[i].col = c; }
}
static void urect(int x, int y, int w, int h, DWORD c) { quad(x * g_k, y * g_k, w * g_k, h * g_k, c); }   /* UI space */
static void utext(int x, int y, const char *s, DWORD c)
{
    int sc = g_s;
    for (; *s; s++, x += 6 * sc) {
        const BYTE *g = glyph(*s); int r;
        if (!g) continue;
        for (r = 0; r < 7; r++) {
            int b = 4;
            while (b >= 0) {
                if (g[r] & (1 << b)) { int st = b; while (b >= 0 && (g[r] & (1 << b))) b--;
                    urect(x + (4 - st) * sc, y + r * sc, (st - b) * sc, sc, c); }
                else b--;
            }
        }
    }
}
static int wrap_text(int x, int y, int maxc, int lh, const char *t, DWORD c, int draw)   /* returns lines */
{
    char l[128]; int lines = 0;
    if (maxc > 127) maxc = 127; if (maxc < 4) maxc = 4;
    while (*t) {
        int n = 0, cut = -1;
        while (t[n] && t[n] != '\n' && n < maxc) { if (t[n] == ' ') cut = n; n++; }
        if (t[n] && t[n] != '\n' && cut > 0) n = cut;
        memcpy(l, t, n); l[n] = 0;
        if (draw) utext(x, y + lines * lh, l, c);
        lines++; t += n; if (*t == '\n') t++; while (*t == ' ') t++;
    }
    return lines;
}
static void cursor(void)   /* arrow in render pixels */
{
    int r, s = g_s > 1 ? g_s / 2 + 1 : 1, x = g_cx, y = g_cy;
    for (r = 0; r < 12; r++) { int w = r < 9 ? r + 1 : 12 - r; quad((float)(x - s), (float)(y + r * s - s), (float)((w + 2) * s), (float)(3 * s), 0xFF000000); }
    for (r = 0; r < 12; r++) { int w = r < 9 ? r + 1 : 12 - r; quad((float)x, (float)(y + r * s), (float)(w * s), (float)s, 0xFFFFE060); }
}

/* ======================================================================= */
/* Panels                                                                    */
/* ======================================================================= */
#define PMAX 16
typedef struct {
    ES_PANEL p;                 /* caller's struct, copied up to its size */
    char id[24];
    int x, y, loaded;           /* position in UI space (-1 = default) */
    int w, h, shown, wantm, solo;     /* size and result of the last frame */
    int drag;                   /* widget drag id (ES_UI.drag) */
    int dx, dy;                 /* drawn position of the last frame */
    int open;                   /* ESF_HUB: window opened in the start bar ([Panels] <id>Open) */
} PE;
static PE g_pe[PMAX];
static volatile int g_np;
static int g_z[PMAX], g_nz;     /* draw order, last = top */
static int g_wantmouse, g_hdrag = -1, g_ddx, g_ddy, g_front = -1, g_over, g_solo;   /* v0.06: g_solo = a solo window is shown */
static int g_hub, g_barh, g_frozen, g_net; static BYTE *g_frzG; static float g_frzOld;   /* v0.02 hub */
#define IS_HUB(e) (((e)->p.flags & ESF_HUB) != 0)
#define IS_WIN(e) (((e)->p.flags & (ESF_HUB | ESF_CHILD)) == ESF_HUB)   /* window with a start bar button */
static char g_tip[600]; static int g_tipx, g_tipy, g_tipw, g_tiph;

/* layout state while a panel callback runs (ES_UI first, so ES_UI* can be cast) */
typedef struct {
    ES_UI ui;
    int idx, has, maxb, maxr, need, hbx, hbclick, rowdraw, footc, px, py, pw;
    char foot[160], tip[600];
} LAY;
static LAY *g_L;

static void track(int x, int y, int w, int h)
{
    LAY *L = g_L;
    if (!L) return;
    if (y + h > L->maxb) L->maxb = y + h;
    if (!L->rowdraw && x + w - L->ui.x > L->maxr) L->maxr = x + w - L->ui.x;
}
static void fitw(LAY *L, int w) { if (w > L->need) L->need = w; }
static int in_area(LAY *L, int x, int y, int w, int h) { return L->has && L->ui.mx >= x && L->ui.mx < x + w && L->ui.my >= y && L->ui.my < y + h; }

static void __stdcall ui_rect(ES_UI *u, int x, int y, int w, int h, unsigned c) { track(x, y, w, h); urect(x, y, w, h, c); }
static void __stdcall ui_text(ES_UI *u, int x, int y, const char *t, unsigned c) { if (!t) return; track(x, y, slen(t) * 6 * g_s, 7 * g_s); utext(x, y, t, c); }
static int  __stdcall ui_hit(ES_UI *u, int x, int y, int w, int h) { return in_area((LAY *)u, x, y, w, h); }
static int  __stdcall ui_button_at(ES_UI *u, int x, int y, int w, int h, const char *t, int en)
{
    LAY *L = (LAY *)u; int s = g_s, over = en && in_area(L, x, y, w, h), max = w / (6 * s); char b[96];
    if (!t) t = "";
    if (max > 0 && max < 95 && slen(t) > max) { memcpy(b, t, max); b[max] = 0; t = b; }
    track(x, y, w, h);
    urect(x, y, w, h, !en ? 0x80303030 : over ? 0xE0806030 : 0xC0403020);
    utext(x + (w - slen(t) * 6 * s) / 2, y + (h - 7 * s) / 2, t, en ? 0xFFFFE0A0 : 0xFF707070);
    return over && L->ui.click;
}
static int  __stdcall ui_toggle_at(ES_UI *u, int x, int y, int w, const char *t, int on)
{
    LAY *L = (LAY *)u; int s = g_s, sw = 22 * s, sh = 9 * s, sx = x + w - sw, over = in_area(L, x, y - s, w, 11 * s);
    if (!t) t = "";
    track(x, y - s, w, 11 * s);
    utext(x, y + s, t, over ? 0xFFFFFFFF : 0xFFD0D0D0);
    urect(sx, y, sw, sh, on ? 0xFF2E8B3A : 0xFF505050);
    urect(on ? sx + sw - sh + s : sx + s, y + s, sh - 2 * s, sh - 2 * s, 0xFFF0F0F0);
    return over && L->ui.click ? !on : on;
}
static int  __stdcall ui_slider_at(ES_UI *u, int id, int tx, int ty, int tw, int n, int cur)
{
    LAY *L = (LAY *)u; int i, kx, s = g_s;
    if (n < 2) n = 2; if (cur < 0) cur = 0; if (cur > n - 1) cur = n - 1; if (tw < 2) tw = 2;
    track(tx - 3 * s, ty - 4 * s, tw + 6 * s, 10 * s);
    urect(tx, ty, tw, 2 * s, 0xFF808080);
    for (i = 0; i < n; i++) urect(tx + tw * i / (n - 1) - s / 2, ty - 2 * s, s, 6 * s, 0xFFA0A0A0);
    if (L->has && id) {
        if (L->ui.btn && !L->ui.drag && L->ui.mx >= tx - 6 * s && L->ui.mx <= tx + tw + 6 * s && L->ui.my >= ty - 8 * s && L->ui.my <= ty + 10 * s) L->ui.drag = id;
        if (L->ui.drag == id && L->ui.btn) {
            int st = ((L->ui.mx - tx) * (n - 1) + tw / 2) / tw;
            if (st < 0) st = 0; if (st > n - 1) st = n - 1;
            cur = st;
        }
    }
    kx = tx + tw * cur / (n - 1);
    urect(kx - 3 * s, ty - 4 * s, 6 * s, 10 * s, id && L->ui.drag == id ? 0xFFFFD060 : 0xFFE0A040);
    return cur;
}
/* rows */
static void __stdcall ui_line(ES_UI *u, const char *t, unsigned c)
{
    LAY *L = (LAY *)u;
    if (!t) return;
    fitw(L, slen(t) * 6 * g_s);
    L->rowdraw = 1; ui_text(u, L->ui.x, L->ui.y, t, c ? c : 0xFFE0C080); L->rowdraw = 0;
    L->ui.y += 10 * g_s;
}
static int __stdcall ui_button(ES_UI *u, const char *t)
{
    LAY *L = (LAY *)u; int s = g_s, w, h = 12 * s, r;
    if (!t) t = "";
    fitw(L, (slen(t) + 4) * 6 * s); w = L->ui.w > (slen(t) + 4) * 6 * s ? L->ui.w : (slen(t) + 4) * 6 * s;
    L->rowdraw = 1; r = ui_button_at(u, L->ui.x, L->ui.y, w, h, t, 1); L->rowdraw = 0;
    L->ui.y += h + 2 * s;
    return r;
}
static int __stdcall ui_toggle(ES_UI *u, const char *t, int on)
{
    LAY *L = (LAY *)u; int s = g_s, need = slen(t ? t : "") * 6 * s + 6 * s + 22 * s, r;
    fitw(L, need);
    L->rowdraw = 1; r = ui_toggle_at(u, L->ui.x, L->ui.y + s, L->ui.w > need ? L->ui.w : need, t, on); L->rowdraw = 0;
    L->ui.y += 13 * s;
    return r;
}
static int __stdcall ui_slider(ES_UI *u, const char *t, int cur, int n)
{
    LAY *L = (LAY *)u; int s = g_s, tw = (L->ui.w > 40 * s ? L->ui.w : 40 * s) - 6 * s, r;
    if (t) { ui_line(u, t, 0xFFFFFFFF); }
    fitw(L, 40 * s);
    L->rowdraw = 1; r = ui_slider_at(u, 0x7F000000 | (L->ui.y & 0xFFFFF), L->ui.x + 3 * s, L->ui.y + 3 * s, tw, n, cur); L->rowdraw = 0;
    L->ui.y += 12 * s;
    return r;
}
static void __stdcall ui_gap(ES_UI *u) { ((LAY *)u)->ui.y += 4 * g_s; }
static void __stdcall ui_section(ES_UI *u, const char *t)
{
    LAY *L = (LAY *)u; int s = g_s, x = L->ui.x, y = L->ui.y, tl;
    if (!t) t = "";
    tl = (slen(t) + 1) * 6 * s; fitw(L, tl + 12 * s);
    L->rowdraw = 1;
    ui_text(u, x, y, t, 0xFFFFB060);
    if (L->ui.w > tl) ui_rect(u, x + tl, y + 3 * s, L->ui.w - tl, s, 0x60FFB060);
    L->rowdraw = 0;
    L->ui.y += 12 * s;
}
static int __stdcall ui_tabs(ES_UI *u, const char *const *nm, const char *const *tips, int n, int cur)
{
    LAY *L = (LAY *)u; int s = g_s, th = 14 * s, gap = 3 * s, cw = L->ui.w, i = 0, minw = 0;
    if (!nm || n <= 0) return cur;
    for (i = 0; i < n; i++) { int tw = (slen(nm[i] ? nm[i] : "") + 2) * 6 * s; if (tw > minw) minw = tw; }
    fitw(L, minw);
    if (cw < minw) cw = minw;
    L->rowdraw = 1;
    for (i = 0; i < n; ) {                      /* greedy rows, extra width spread over the row */
        int j = i, sum = 0, extra, tx = L->ui.x, k;
        while (j < n) { int tw = (slen(nm[j] ? nm[j] : "") + 2) * 6 * s; if (j > i && sum + gap + tw > cw) break; sum += (j > i ? gap : 0) + tw; j++; }
        extra = cw - sum;
        for (k = i; k < j; k++) {
            const char *t = nm[k] ? nm[k] : ""; int tw = (slen(t) + 2) * 6 * s + extra / (j - i), over;
            if (k == j - 1) tw = L->ui.x + cw - tx;
            over = in_area(L, tx, L->ui.y, tw, th);
            ui_rect(u, tx, L->ui.y, tw, th, k == cur ? 0xF0A05A20 : over ? 0xC0604020 : 0xA0302010);
            ui_text(u, tx + (tw - slen(t) * 6 * s) / 2, L->ui.y + (th - 7 * s) / 2, t, k == cur ? 0xFFFFFFFF : 0xFFFFE0A0);
            if (over) { if (tips && tips[k]) ncpy(L->tip, tips[k], sizeof L->tip); if (L->ui.click) cur = k; }
            tx += tw + gap;
        }
        L->ui.y += th + 2 * s; i = j;
    }
    ui_rect(u, L->ui.x, L->ui.y - s, cw, s, 0xFFA05A20);
    L->rowdraw = 0;
    L->ui.y += 5 * s;
    return cur;
}
static int hdr_btn(LAY *L, int w, const char *t, int lit)   /* header button right to left */
{
    int s = g_s, hh = 16 * s, x = L->hbx - w, y = L->py + 2 * s, h = hh - 4 * s, over = in_area(L, x, y, w, h);
    urect(x, y, w, h, lit ? 0xF0A05A20 : over ? 0xE0806030 : 0xC0403020);
    utext(x + (w - slen(t) * 6 * s) / 2, y + (h - 7 * s) / 2, t, lit ? 0xFFFFFFFF : 0xFFFFE0A0);
    L->hbx = x - 2 * s;
    if (over && L->ui.click) { L->hbclick = 1; return 1; }
    return 0;
}
static int __stdcall ui_hbutton(ES_UI *u, const char *t, int lit)
{
    if (!t) t = "";
    return hdr_btn((LAY *)u, (slen(t) + 2) * 6 * g_s, t, lit);
}
static void __stdcall ui_footer(ES_UI *u, const char *t, unsigned c) { LAY *L = (LAY *)u; if (t) { ncpy(L->foot, t, sizeof L->foot); L->footc = c ? c : 0xFF707070; } }
static void __stdcall ui_tooltip(ES_UI *u, const char *t) { LAY *L = (LAY *)u; if (t && t[0]) ncpy(L->tip, t, sizeof L->tip); }

static int ui_mx, ui_my, ui_click;
static void draw_panel(int idx, int capture, int hover)
{
    PE *e = &g_pe[idx]; LAY L; int s = g_s, pad = 4 * s, hh = 16 * s, minh, pw, ph, x, y, r, start, fl0, wfix, cb, i;
    char ver[24] = ""; const char *title;
    if (!e->p.draw) return;
    if (!e->loaded) { char k[40]; wsprintfA(k, "%sX", e->id); e->x = (int)GetPrivateProfileIntA("Panels", k, -1, g_ini);
                      wsprintfA(k, "%sY", e->id); e->y = (int)GetPrivateProfileIntA("Panels", k, -1, g_ini);
                      wsprintfA(k, "%sOpen", e->id); e->open = GetPrivateProfileIntA("Panels", k, 0, g_ini) != 0; e->loaded = 1; }
    title = e->p.title ? e->p.title : "";
    if (e->p.version && e->p.version[0]) { ver[0] = 'V'; ncpy(ver + 1, e->p.version, 16); }
    wfix = e->p.width > 0 ? e->p.width * 6 * s : 0;
    minh = e->p.height > 0 ? e->p.height * 10 * s : 10 * s;
    pw = e->w > 0 ? e->w : (wfix ? wfix : 30 * 6 * s) + 2 * pad;
    ph = e->h > 0 ? e->h : hh + 2 * pad + minh;
    if (g_hdrag == idx && g_btn) { e->x = ui_mx - g_ddx; e->y = ui_my - g_ddy; }
    x = e->x < 0 ? 4 * s + e->p.ax * (g_uw - pw - 8 * s) / 1000 : e->x;
    y = e->y < 0 ? 4 * s + e->p.ay * (g_uh - ph - 8 * s) / 1000 : e->y;
    if (x > g_uw - pw) x = g_uw - pw; if (x < 0) x = 0;
    if (y > g_uh - ph) y = g_uh - ph; if (y < 0) y = 0;
    if (g_hub && IS_HUB(e) && y < g_barh + 2 * s) y = g_barh + 2 * s;   /* hub windows below the start bar */
    if (g_hdrag == idx) { e->x = x; e->y = y; }
    e->dx = x; e->dy = y;

    memset(&L, 0, sizeof L);
    L.idx = idx; L.px = x; L.py = y; L.pw = pw;
    L.has = g_mousemode && (capture == idx || (capture < 0 && hover == idx));
    L.ui.size = sizeof(ES_UI); L.ui.api = ES_API; L.ui.en = g_en; L.ui.mouse = g_mousemode;
    L.ui.line = ui_line; L.ui.button = ui_button; L.ui.toggle = ui_toggle; L.ui.slider = ui_slider; L.ui.gap = ui_gap;
    L.ui.rect = ui_rect; L.ui.text = ui_text; L.ui.hit = ui_hit; L.ui.button_at = ui_button_at; L.ui.toggle_at = ui_toggle_at;
    L.ui.slider_at = ui_slider_at; L.ui.section = ui_section; L.ui.tabs = ui_tabs; L.ui.hbutton = ui_hbutton;
    L.ui.footer = ui_footer; L.ui.tooltip = ui_tooltip;
    L.ui.s = s; L.ui.x = x + pad; L.ui.w = pw - 2 * pad; L.ui.top = y + hh + pad; L.ui.y = L.ui.top;
    L.ui.mx = L.has ? ui_mx : -32768; L.ui.my = L.has ? ui_my : -32768;
    L.ui.btn = L.has && g_btn && g_hdrag < 0; L.ui.click = L.has && ui_click && g_hdrag < 0 && !e->drag; L.ui.wheel = L.has ? g_wheel : 0;
    L.ui.drag = e->drag;
    L.hbx = x + pw - pad; L.maxb = L.ui.top;

    if (g_nv > MAXV - MAXV / 3) flush();
    start = g_nv; fl0 = g_nflush;
    urect(x, y, pw, ph, 0xC0000000);
    urect(x, y, pw, hh, g_hdrag == idx ? 0xD0602020 : 0xC0301818);
    utext(x + pad, y + (hh - 7 * s) / 2, title, 0xFFFF7040);
    if (ver[0]) utext(x + pad + (slen(title) + 1) * 6 * s, y + (hh - 7 * s) / 2, ver, 0xFF909090);
    /* own header buttons (right to left): X, ZOOM - nn% +, DE/EN */
    if (IS_WIN(e)) { if (hdr_btn(&L, 14 * s, "X", 0)) { char k[40]; e->open = 0; wsprintfA(k, "%sOpen", e->id); ini_set("Panels", k, 0); } }   /* v0.02: X closes the hub window */
    else if ((e->p.flags & ESF_CLOSE) && (e->wantm || IS_HUB(e)) && g_mousemode) { if (hdr_btn(&L, 14 * s, "X", 0)) L.ui.close = 1; }
    if ((e->p.flags & ESF_ZOOM) && !IS_HUB(e)) {
        char z[8]; int bw = 3 * 6 * s;
        if (hdr_btn(&L, bw, "+", 0) && g_zoom < 200) g_zoomreq = g_zoom + 10;
        wsprintfA(z, "%d%%", g_zoom); utext(L.hbx - 4 * 6 * s + (4 * 6 * s - slen(z) * 6 * s) / 2, y + (hh - 7 * s) / 2, z, 0xFFC0C0C0); L.hbx -= 4 * 6 * s + 2 * s;
        if (hdr_btn(&L, bw, "-", 0) && g_zoom > 40) g_zoomreq = g_zoom - 10;
        utext(L.hbx - 4 * 6 * s, y + (hh - 7 * s) / 2, "ZOOM", 0xFF909090); L.hbx -= 4 * 6 * s + 4 * s;
    }
    if ((e->p.flags & ESF_LANG) && !IS_HUB(e)) { if (hdr_btn(&L, 4 * 6 * s, g_en ? "EN" : "DE", 0)) { g_en = !g_en; L.ui.en = g_en; ini_set("Overlay", "Language", g_en); } }

    g_L = &L;
    r = e->p.draw(&L.ui, e->p.user);
    g_L = 0;
    if (!(r & ESP_SHOW)) {
        if (fl0 == g_nflush) g_nv = start;
        e->shown = 0; e->wantm = 0; e->solo = 0; e->drag = 0; if (g_hdrag == idx) g_hdrag = -1;
        return;
    }
    e->shown = 1; e->wantm = (r & ESP_MOUSE) != 0; e->solo = (r & ESP_SOLO) != 0;
    /* size for the next frame */
    cb = L.maxb > L.ui.y ? L.maxb : L.ui.y;
    if (cb < L.ui.top + minh) cb = L.ui.top + minh;
    if (L.foot[0]) {
        urect(x + pad, cb + 2 * s, pw - 2 * pad, s, 0x40FFFFFF);
        utext(x + pad, cb + 6 * s, L.foot, L.footc);
        if (slen(L.foot) * 6 * s > L.need) L.need = slen(L.foot) * 6 * s;
        cb += 14 * s;
    }
    e->h = cb + pad - y;
    i = (slen(title) + 1 + slen(ver) + 3) * 6 * s + (x + pw - pad - L.hbx);   /* header needs */
    {   int cw = wfix ? wfix : (L.need > L.maxr ? L.need : L.maxr);
        if (cw < i) cw = i;
        e->w = cw + 2 * pad; }
    /* header drag */
    if (L.has && ui_click && !L.hbclick && !L.ui.drag && g_hdrag < 0 && ui_mx >= x && ui_mx < L.hbx && ui_my >= y && ui_my < y + hh)
        { g_hdrag = idx; g_ddx = ui_mx - x; g_ddy = ui_my - y; }
    e->drag = g_btn ? L.ui.drag : 0;
    if (L.has && ui_click) g_front = idx;
    if (L.tip[0] && L.has) { scpy(g_tip, L.tip); g_tipx = x; g_tipy = y; g_tipw = pw; g_tiph = e->h; }
}

static void tooltip_draw(void)
{
    int s = g_s, pad = 4 * s, maxc = (g_tipw - 2 * pad) / (6 * s), tl = 9 * s, n, th, ty;
    if (!g_tip[0]) return;
    if (maxc < 20) maxc = 20;
    n = wrap_text(0, 0, maxc, tl, g_tip, 0, 0);
    th = n * tl + 2 * pad; ty = g_tipy + g_tiph + 2 * s;
    if (ty + th > g_uh) ty = g_tipy - th - 2 * s; if (ty < 0) ty = 0;
    urect(g_tipx, ty, g_tipw, th, 0xE8101820);
    urect(g_tipx, ty, 2 * s, th, 0xFFE0A040);
    wrap_text(g_tipx + pad, ty + pad, maxc, tl, g_tip, 0xFFF0F0F0, 1);
    g_tip[0] = 0;
}

/* --- hub (v0.02) --------------------------------------------------------- */
static BYTE *game_G(void)   /* [[App 0x65AF70]+0x5C]: game speed at +0x45D8 (0 = frozen like the game pause) */
{
    BYTE *app, *G;
    if (!rd((void *)0x65AF70, 4) || !(app = *(BYTE **)0x65AF70) || !rd(app + 0x5C, 4) || !(G = *(BYTE **)(app + 0x5C)) || !rd(G + 0x45D8, 4)) return 0;
    return G;
}
static int is_net(void)
{
    BYTE *app;
    if (!rd((void *)0x65AF70, 4) || !(app = *(BYTE **)0x65AF70) || !rd(app, 0xB0)) return 0;
    return ((char (__thiscall *)(void*))0x46A3C0)(app) != 0;   /* IsNetGame */
}
static int in_game(void)   /* player controller [[[App+0x44]+0x28]+0x88] exists */
{
    BYTE *app, *a, *b;
    return rd((void *)0x65AF70, 4) && (app = *(BYTE **)0x65AF70) && rd(app + 0x44, 4) && (a = *(BYTE **)(app + 0x44))
        && rd(a + 0x28, 4) && (b = *(BYTE **)(a + 0x28)) && rd(b + 0x88, 4) && *(void **)(b + 0x88) != 0;
}
/* v0.03: pause through the time speed call of the main loop (no write to the game's speed value) */
int es_pause_flag;   /* read by speed_stub (global symbol for the asm) */
__attribute__((naked)) static void speed_stub(void)
{
    __asm__("cmpl $0, _es_pause_flag\n\t"
            "jne 1f\n\t"
            "movl $0x4E6050, %eax\n\t"
            "jmp *%eax\n"
            "1:\n\t"
            "fldz\n\t"
            "ret");
}
static int g_speedhook;
static void patch_speed(void)
{
    BYTE *p = (BYTE *)0x46D90A; DWORD op; static const BYTE orig[5] = { 0xE8, 0x41, 0x87, 0x07, 0x00 }; int i;
    if (!rd(p, 5)) return;
    for (i = 0; i < 5; i++) if (p[i] != orig[i]) { logw("Pause: 0x46D90A unerwartete Bytes - keine Pause"); return; }
    VirtualProtect(p, 5, 0x40, &op);
    *(DWORD *)(p + 1) = (DWORD)speed_stub - (DWORD)(p + 5);
    VirtualProtect(p, 5, op, &op);
    g_speedhook = 1; logw("Pause-Hook 0x46D90A aktiv");
}
static void freeze(int on) { (void)g_frzG; (void)g_frzOld; (void)game_G; g_frozen = on && g_speedhook; es_pause_flag = g_frozen; }

/* v0.03: HUD hiding (rules of dragon_gfx's HUD key) */
static volatile int g_hidehud, g_in_es, g_pass, g_keephud;   /* v0.05: g_pass = host draws its own overlay (ES_DrawPass), g_keephud = HUD shown (ES_KeepHud) */
#define EXE_LO 0x401000
#define EXE_HI 0x61B000
static int is_retaddr(DWORD v)   /* value looks like a return address after a call in the EXE */
{
    const BYTE *p = (const BYTE *)v;
    if (v < EXE_LO + 8 || v >= EXE_HI) return 0;
    if (p[-5] == 0xE8) { DWORD t = v + *(const DWORD *)(p - 4); return t >= EXE_LO && t < EXE_HI; }
    if (p[-6] == 0xFF && (p[-5] & 0x38) == 0x10) return 1;
    if (p[-3] == 0xFF && (p[-2] & 0x38) == 0x10 && (p[-2] & 0xC0) == 0x40) return 1;
    if (p[-2] == 0xFF && (p[-1] & 0x38) == 0x10 && (p[-1] & 0xC0) != 0x40) return 1;
    if (p[-7] == 0xFF && (p[-6] & 0x38) == 0x10) return 1;
    return 0;
}
static __attribute__((noinline)) int hud_skip(void *dev)
{
    volatile DWORD mark = 0; DWORD *sp = (DWORD *)&mark, *end = sp + 1024, first = 0, f = 0; int k = 0, ui = 0;
    if (!g_hidehud || g_in_es || g_pass) return 0;
    for (; sp < end && k < 6; sp++) if (is_retaddr(*sp)) { if (!first) first = *sp; if (*sp >= 0x4E5000 && *sp < 0x4F8000) ui = 1; k++; }
    if (first == 0x459308) { BYTE *o; if (rd((void *)0x65AF34, 4) && (o = *(BYTE **)0x65AF34) && rd(o + 0xE2, 1) && o[0xE2]) return 1; }   /* target circle */
    if (!ui || (first >= 0x470000 && first < 0x480000)) return 0;   /* unit code (animals) stays */
    if (((PFN_p)VT(dev)[D_GetVertexShader])(dev, &f) < 0) return 0;
    return (f & 0x00E) == 0x004 && f < 0x10000;   /* XYZRHW */
}
typedef HRESULT (WINAPI *PFN_DP)(void*, DWORD, UINT, UINT);
typedef HRESULT (WINAPI *PFN_DIP)(void*, DWORD, UINT, UINT, UINT, UINT);
typedef HRESULT (WINAPI *PFN_DIPUP)(void*, DWORD, UINT, UINT, UINT, const void*, DWORD, const void*, UINT);
static PFN_DP o_DP; static PFN_DIP o_DIP; static PFN_DPUP o_DPUP; static PFN_DIPUP o_DIPUP;
static HRESULT WINAPI hk_DP(void *d, DWORD pt, UINT sv, UINT pc) { return hud_skip(d) ? 0 : o_DP(d, pt, sv, pc); }
static HRESULT WINAPI hk_DIP(void *d, DWORD pt, UINT mi, UINT nv, UINT si, UINT pc) { return hud_skip(d) ? 0 : o_DIP(d, pt, mi, nv, si, pc); }
static HRESULT WINAPI hk_DPUP(void *d, DWORD pt, UINT pc, const void *v, UINT st) { return hud_skip(d) ? 0 : o_DPUP(d, pt, pc, v, st); }
static HRESULT WINAPI hk_DIPUP(void *d, DWORD pt, UINT mi, UINT nv, UINT pc, const void *ix, DWORD fmt, const void *v, UINT st)
{ return hud_skip(d) ? 0 : o_DIPUP(d, pt, mi, nv, pc, ix, fmt, v, st); }
static void hook_draws(void **vt)
{
    void *o;
    if ((o = hook_slot(vt, 70, (void *)hk_DP)))    o_DP = (PFN_DP)o;
    if ((o = hook_slot(vt, 71, (void *)hk_DIP)))   o_DIP = (PFN_DIP)o;
    if ((o = hook_slot(vt, 72, (void *)hk_DPUP)))  o_DPUP = (PFN_DPUP)o;
    if ((o = hook_slot(vt, 73, (void *)hk_DIPUP))) o_DIPUP = (PFN_DIPUP)o;
    if (o_DP && o_DIP && o_DPUP && o_DIPUP) logw("Draw-Hooks aktiv (HUD aus bei offener Zentrale)");
}

static void hub_keys(void)
{
    static int down; DWORD pid = 0; int d;
    GetWindowThreadProcessId(GetForegroundWindow(), &pid);
    d = pid == GetCurrentProcessId() && (GetAsyncKeyState(g_hubkey) & 0x8000) != 0;
    if (d && !down) { g_hub = !g_hub; logw(g_hub ? "Hub offen" : "Hub zu"); }
    down = d;
}
static int bar_btn(int x, int w, const char *t, int lit, int has)
{
    int s = g_s, y = 2 * s, h = g_barh - 4 * s, over = has && ui_mx >= x && ui_mx < x + w && ui_my >= y && ui_my < y + h;
    urect(x, y, w, h, lit ? 0xF0A05A20 : over ? 0xE0806030 : 0xC0403020);
    utext(x + (w - slen(t) * 6 * s) / 2, y + (h - 7 * s) / 2, t, lit ? 0xFFFFFFFF : 0xFFFFE0A0);
    return over && ui_click;
}
/* start bar: EMBERSIGHT, one button per hub window, status; right: DE/EN, ZOOM, X */
static void hub_bar(int has)
{
    int s = g_s, pad = 4 * s, x, xr, k, ty = (g_barh - 7 * s) / 2; char z[8];
    urect(0, 0, g_uw, g_barh, 0xE0180C0C);
    urect(0, g_barh - s, g_uw, s, 0xFFA05A20);
    x = pad; utext(x, ty, "EMBERSIGHT", 0xFFFF7040); x += 11 * 6 * s;
    utext(x, ty, "V" ES_VER, 0xFF909090); x += 6 * 6 * s;
    for (k = 0; k < g_np; k++) {
        PE *e = &g_pe[k]; const char *t; int w;
        if (!e->p.draw || !IS_WIN(e)) continue;
        t = e->p.title && e->p.title[0] ? e->p.title : e->id; w = (slen(t) + 2) * 6 * s;
        if (bar_btn(x, w, t, e->open, has)) {
            char kk[40]; e->open = !e->open; wsprintfA(kk, "%sOpen", e->id); ini_set("Panels", kk, e->open);
            if (e->open) g_front = k;
        }
        x += w + 3 * s;
    }
    xr = g_uw - pad - 14 * s;
    if (bar_btn(xr, 14 * s, "X", 0, has)) g_hub = 0;
    xr -= 6 * s + 3 * 6 * s; if (bar_btn(xr, 3 * 6 * s, "+", 0, has) && g_zoom < 200) g_zoomreq = g_zoom + 10;
    wsprintfA(z, "%d%%", g_zoom); xr -= 2 * s + 4 * 6 * s; utext(xr + (4 * 6 * s - slen(z) * 6 * s) / 2, ty, z, 0xFFC0C0C0);
    xr -= 2 * s + 3 * 6 * s; if (bar_btn(xr, 3 * 6 * s, "-", 0, has) && g_zoom > 40) g_zoomreq = g_zoom - 10;
    xr -= 2 * s + 4 * 6 * s; utext(xr, ty, "ZOOM", 0xFF909090);
    xr -= 6 * s + 4 * 6 * s; if (bar_btn(xr, 4 * 6 * s, g_en ? "EN" : "DE", 0, has)) { g_en = !g_en; ini_set("Overlay", "Language", g_en); }
    {   /* v0.04: switches (lit = on) */
        const char *tp = "PAUSE", *th = g_en ? "HUD OFF" : "HUD AUS";
        xr -= 6 * s + (slen(tp) + 2) * 6 * s; if (bar_btn(xr, (slen(tp) + 2) * 6 * s, tp, g_optpause, has)) { g_optpause = !g_optpause; ini_set("Overlay", "Pause", g_optpause); }
        xr -= 3 * s + (slen(th) + 2) * 6 * s; if (bar_btn(xr, (slen(th) + 2) * 6 * s, th, g_opthud, has)) { g_opthud = !g_opthud; ini_set("Overlay", "HideHud", g_opthud); } }
    {   const char *st = g_frozen ? (g_en ? "GAME PAUSED" : "SPIEL PAUSIERT") : g_net ? (g_en ? "NETWORK GAME: RUNNING" : "NETZSPIEL: LAEUFT WEITER") : "";
        int sx = xr - 6 * s - slen(st) * 6 * s;
        if (st[0] && sx > x) utext(sx, ty, st, g_frozen ? 0xFFFFD060 : 0xFF909090); }
}

/* one overlay pass: all panels, tooltip, cursor */

static void es_frame(void *dev, int W, int H)
{
    int i, k, n, capture = -1, hover = -1, want = 0;
    static int prevmode;
    g_dev = dev; g_W = W; g_H = H; g_in_es = 1;
    if (g_zoomreq) { g_zoom = g_zoomreq; g_zoomreq = 0; ini_set("Overlay", "Zoom", g_zoom); }
    g_s = g_scale > 0 ? g_scale : (H + 240) / 480; if (g_s < 1) g_s = 1;
    g_k = g_zoom / 100.0f; g_uw = (int)(W / g_k); g_uh = (int)(H / g_k);
    n = g_np;
    g_barh = 18 * g_s;
    if (g_mode) hub_keys(); else g_hub = 0;   /* v0.07: single mode: no hub */
    if (g_hub) { int ig = in_game(); g_net = is_net(); freeze(!g_net && ig && g_optpause); g_hidehud = ig && o_DP && g_opthud && !g_keephud; } else { freeze(0); g_net = 0; g_hidehud = 0; g_solo = 0; }
    if (g_keephud > 0) g_keephud--;
    for (i = 0; i < n; i++) { for (k = 0; k < g_nz && g_z[k] != i; k++) {} if (k == g_nz && g_nz < PMAX) g_z[g_nz++] = i; }

    /* mouse (mode decided by the panels of the last frame) */
    if (g_hub) g_wantmouse = 1;
    g_mousemode = g_wantmouse && g_mouse;
    if (g_wantmouse && !g_mouse) {   /* first use: create the device */
        DWORD cp[4] = { 0, 0, 0, 0 };
        if (((PFN_vp)VT(dev)[D_GetCreationParameters])(dev, cp) >= 0) init_input((HWND)cp[2]);
        g_mousemode = g_mouse != 0;
    }
    if (g_mousemode && !prevmode) { g_cx = W / 2; g_cy = H / 2; g_accx = g_accy = g_accz = 0; read_mouse(W, H); g_cx = W / 2; g_cy = H / 2; g_prevbtn = g_btn; }
    prevmode = g_mousemode;
    if (g_mousemode) read_mouse(W, H); else { g_btn = 0; g_wheel = 0; }
    ui_mx = (int)(g_cx / g_k); ui_my = (int)(g_cy / g_k);
    ui_click = g_mousemode && g_btn && !g_prevbtn; g_prevbtn = g_btn;
    if (g_hdrag >= 0 && !g_btn) {   /* header drag released: store position */
        PE *e = &g_pe[g_hdrag]; char kk[40];
        wsprintfA(kk, "%sX", e->id); ini_set("Panels", kk, e->x);
        wsprintfA(kk, "%sY", e->id); ini_set("Panels", kk, e->y);
        g_hdrag = -1;
    }
    /* mouse focus: a panel with an active drag keeps it, otherwise the top panel under the cursor */
    if (g_hdrag >= 0) capture = g_hdrag;
    for (k = 0; k < g_nz && capture < 0; k++) if (g_pe[g_z[k]].drag && g_btn) capture = g_z[k];
    for (k = g_nz - 1; k >= 0 && !(g_hub && !g_solo && ui_my < g_barh); k--) { PE *e = &g_pe[g_z[k]];
        if (g_hub ? !IS_HUB(e) : (g_mode && IS_HUB(e))) continue;   /* hub open: only its windows get the mouse; single mode: all */
        if (e->shown && e->p.draw && e->w > 0 && ui_mx >= e->dx && ui_mx < e->dx + e->w && ui_my >= e->dy && ui_my < e->dy + e->h) { hover = g_z[k]; break; } }
    g_over = hover >= 0;
    g_front = -1; g_tip[0] = 0;
    for (k = 0; k < g_nz; k++) { PE *e = &g_pe[g_z[k]];   /* widgets (not hub) */
        if (IS_HUB(e)) { e->shown = 0; continue; }
        draw_panel(g_z[k], capture, hover); if (e->shown && e->wantm) want = 1; }
    if (g_hub) {
        int solo = -1;   /* v0.06: a window that returned ESP_SOLO last frame is drawn alone */
        for (k = 0; k < g_nz; k++) { PE *e = &g_pe[g_z[k]]; if (IS_HUB(e) && e->shown && e->solo && (!IS_WIN(e) || e->open)) solo = g_z[k]; }
        g_solo = solo >= 0;
        if (solo < 0) {
            urect(0, 0, g_uw + 1, g_uh + 1, 0x90000000);   /* dimmed, transparent */
            hub_bar(g_mousemode && capture < 0 && ui_my < g_barh);
        }
        for (k = 0; k < g_nz; k++) { PE *e = &g_pe[g_z[k]];
            if (!IS_HUB(e)) continue;
            if ((IS_WIN(e) && !e->open) || (solo >= 0 && g_z[k] != solo)) { e->shown = 0; e->drag = 0; continue; }
            draw_panel(g_z[k], capture, hover); }
        want = 1;
    } else if (!g_mode) {   /* v0.07 single mode: open windows (children: callback decides) without hub */
        for (k = 0; k < g_nz; k++) { PE *e = &g_pe[g_z[k]];
            if (!IS_HUB(e)) continue;
            if (IS_WIN(e) && !e->open) { e->shown = 0; e->drag = 0; continue; }
            draw_panel(g_z[k], capture, hover); if (e->shown) want = 1; }
    }
    if (g_front >= 0 && g_nz > 1 && g_z[g_nz - 1] != g_front) {   /* clicked panel to the front */
        for (k = 0; k < g_nz && g_z[k] != g_front; k++);
        for (; k < g_nz - 1; k++) g_z[k] = g_z[k + 1];
        g_z[g_nz - 1] = g_front;
    }
    tooltip_draw();
    if (g_mousemode) cursor();
    flush(); scene_end(); g_in_es = 0;
    g_wantmouse = want;
    if (!want) g_mousemode = 0;
}

/* ======================================================================= */
/* Exports                                                                   */
/* ======================================================================= */
int __stdcall ES_Register(const ES_PANEL *p)
{
    int i, n, sz;
    if (!p || p->size < (int)(4 * sizeof(void *)) + 4 || !p->id || !p->id[0]) return 0;
    sz = p->size < (int)sizeof(ES_PANEL) ? p->size : (int)sizeof(ES_PANEL);
    for (i = 0; i < g_np; i++) if (ieq(g_pe[i].id, p->id)) break;
    if (i == g_np && i >= PMAX) return 0;
    {   ES_PANEL t; memset(&t, 0, sizeof t); memcpy(&t, p, sz);
        if (!t.draw) return 0;
        if (sz < (int)sizeof(ES_PANEL)) { t.flags = ESF_CLOSE; t.ax = 500; t.ay = 0; }   /* DG_PANEL (dragon_gfx 1.01): X, top centre */
        if (t.ax < 0 || t.ax > 1000) t.ax = 0; if (t.ay < 0 || t.ay > 1000) t.ay = 0;
        g_pe[i].p.draw = 0;        /* not drawn while being replaced */
        ncpy(g_pe[i].id, p->id, sizeof g_pe[i].id);
        t.id = g_pe[i].id; t.size = sizeof t;
        { void *d = (void *)t.draw; t.draw = 0; g_pe[i].p = t; g_pe[i].p.draw = (int (__stdcall *)(ES_UI*, void*))d; } }
    n = g_np; if (i == n) g_np = n + 1;
    { char m[80]; wsprintfA(m, "Panel angemeldet: %.30s (Struktur %d Bytes)", p->id, p->size); logw(m); }
    return ES_API;
}
int __stdcall ES_GetState(ES_STATE *st)
{
    ES_STATE t;
    if (!st || st->size < 8) return ES_API;
    memset(&t, 0, sizeof t);
    t.size = st->size < (int)sizeof t ? st->size : (int)sizeof t;
    t.api = ES_API; t.en = g_en; t.mouse = g_mousemode; t.mx = g_cx; t.my = g_cy; t.btn = g_mousemode && g_btn;
    t.rw = g_W; t.rh = g_H; t.mousedev = g_mouse; t.over = g_mousemode && (g_over || g_hub);
    t.hub = g_hub; t.hudoff = g_hidehud; t.frozen = g_frozen; t.hubmode = g_mode;
    memcpy(st, &t, t.size);
    return ES_API;
}
static volatile DWORD g_frame, g_hostframe;
static int bb_size(void *dev, int *w, int *h)
{
    void *bb = 0; DWORD d[8];
    if (((PFN_uupp)VT(dev)[D_GetBackBuffer])(dev, 0, 0, &bb) < 0 || !bb) return 0;
    memset(d, 0, sizeof d);
    ((PFN_vp)VT(bb)[S_GetDesc])(bb, d);
    ((PFN_v)VT(bb)[D_Release])(bb);
    if (d[6] < 64 || d[7] < 64) return 0;
    *w = (int)d[6]; *h = (int)d[7];
    return 1;
}
void __stdcall ES_Render(void *dev, int w, int h, int flags)
{
    static int first = 1;
    g_hostframe = g_frame | 0x80000000;
    if (!dev || (flags & ESR_SKIP)) return;
    if (first) { first = 0; logw("Host zeichnet das Overlay (ES_Render)"); }
    if ((w < 64 || h < 64) && !bb_size(dev, &w, &h)) return;
    g_inscene = (flags & ESR_INSCENE) != 0;
    es_frame(dev, w, h);
    g_inscene = 0;
}
/* v0.05: a host draws its own displays (on = 1 .. 0): never hidden as HUD */
void __stdcall ES_DrawPass(int on) { g_pass = on != 0; }
/* v0.05: keep the game HUD visible while the hub is open (call every frame, e.g. while a minimap setting is shown) */
void __stdcall ES_KeepHud(void) { g_keephud = 2; }
/* v0.07: open/close/toggle a hub window (single mode: the mods call it with their own keys) */
int __stdcall ES_Show(const char *id, int show)
{
    int i; char k[40];
    if (!id) return -1;
    for (i = 0; i < g_np; i++) if (ieq(g_pe[i].id, id)) break;
    if (i >= g_np) return -1;
    if (!g_pe[i].loaded) { wsprintfA(k, "%sOpen", g_pe[i].id); g_pe[i].open = GetPrivateProfileIntA("Panels", k, 0, g_ini) != 0; }
    g_pe[i].open = show < 0 ? !g_pe[i].open : show != 0;
    wsprintfA(k, "%sOpen", g_pe[i].id); ini_set("Panels", k, g_pe[i].open);
    if (g_pe[i].open) g_front = i;
    return g_pe[i].open;
}

/* ======================================================================= */
/* D3D chain                                                                 */
/* ======================================================================= */
typedef HRESULT (WINAPI *PFN_Present)(void*, const void*, const void*, HWND, const void*);
typedef HRESULT (WINAPI *PFN_CreateDevice)(void*, UINT, DWORD, HWND, DWORD, void*, void**);
typedef void *(WINAPI *PFN_Create8)(UINT);
static PFN_Present o_Present; static void **g_devvt;
static PFN_CreateDevice o_CreateDevice; static void **g_d3dvt;
static PFN_Create8 o_Create8;

static HRESULT WINAPI hk_Present(void *dev, const void *a, const void *b, HWND w, const void *r)
{
    static int first = 1; int bw, bh;
    if (first) { first = 0; logw("Present-Hook aktiv"); }
    g_frame++;
    /* a host (dragon_gfx) draws the overlay in its own pass: skip while it keeps calling ES_Render */
    if (!(g_hostframe && (g_frame & 0x7FFFFFFF) - (g_hostframe & 0x7FFFFFFF) <= 2) && g_np && bb_size(dev, &bw, &bh))
        es_frame(dev, bw, bh);
    return o_Present(dev, a, b, w, r);
}
static HRESULT WINAPI hk_CreateDevice(void *d3d, UINT ad, DWORD type, HWND wnd, DWORD flags, void *pp, void **out)
{
    HRESULT hr; char buf[64];
    /* remove our own Present hook first so that a predecessor does not chain onto us */
    if (g_devvt && g_devvt[15] == (void *)hk_Present && o_Present) set_slot(&g_devvt[15], (void *)o_Present);
    hr = o_CreateDevice(d3d, ad, type, wnd, flags, pp, out);
    if (hr >= 0 && out && *out) {
        void *old;
        g_devvt = VT(*out);
        if ((old = hook_slot(g_devvt, 15, (void *)hk_Present))) o_Present = (PFN_Present)old;
        if (!o_DP) hook_draws(g_devvt);   /* v0.03 */
    }
    wsprintfA(buf, "CreateDevice hr=0x%08X", hr); logw(buf);
    return hr;
}
static void *WINAPI my_Create8(UINT sdk)
{
    void *d3d, *old;
    if (g_d3dvt && g_d3dvt[15] == (void *)hk_CreateDevice && o_CreateDevice) set_slot(&g_d3dvt[15], (void *)o_CreateDevice);
    d3d = o_Create8(sdk);
    if (d3d) {
        g_d3dvt = VT(d3d);
        if ((old = hook_slot(g_d3dvt, 15, (void *)hk_CreateDevice))) { o_CreateDevice = (PFN_CreateDevice)old; logw("CreateDevice-Hook aktiv"); }
    }
    return d3d;
}
#define IAT_D3DCREATE8 0x61B334
static void hook_iat(void)
{
    void **slot = (void **)IAT_D3DCREATE8; char buf[96];
    if ((DWORD)GetModuleHandleA(0) != 0x400000 || !rd(slot, 4)) { logw("FEHLER: EXE/IAT nicht erkannt, kein eigener Present-Hook"); return; }
    wsprintfA(buf, "IAT Direct3DCreate8 = 0x%08X", (DWORD)*slot); logw(buf);
    if ((DWORD)*slot < 0x00300000) { logw("FEHLER: IAT noch nicht aufgeloest"); return; }
    o_Create8 = (PFN_Create8)*slot;
    set_slot(slot, (void *)my_Create8);
}

static void init_paths(void)
{
    int i;
    GetModuleFileNameA(g_self, g_dir, 260);
    for (i = slen(g_dir); i > 0 && g_dir[i - 1] != 0x5C; i--) ;
    g_dir[i] = 0;
    scpy(g_ini, g_dir); scat(g_ini, ES_DIR);
    CreateDirectoryA(g_ini, 0);
    scpy(g_log, g_ini); scat(g_log, "\\embersight.log");
    scat(g_ini, "\\embersight.ini");
    { HANDLE f = CreateFileA(g_log, 0x40000000, 1, 0, 2 /*CREATE_ALWAYS*/, 0x80, 0); if (f != (HANDLE)-1) CloseHandle(f); }
    if (GetFileAttributesA(g_ini) == (DWORD)-1) {
        WritePrivateProfileStringA("Overlay", "; Language", "0 = German, 1 = English (all panels)", g_ini);
        ini_set("Overlay", "Language", 0);
        WritePrivateProfileStringA("Overlay", "; Zoom", "percent 40..200 (all panels)", g_ini);
        ini_set("Overlay", "Zoom", 100);
        WritePrivateProfileStringA("Overlay", "; Scale", "pixel size of the font, 0 = automatic from the screen height", g_ini);
        ini_set("Overlay", "Scale", 0);
        WritePrivateProfileStringA("Overlay", "; MouseSpeed", "overlay cursor speed in percent", g_ini);
        ini_set("Overlay", "MouseSpeed", 100);
    }
    g_en = GetPrivateProfileIntA("Overlay", "Language", 0, g_ini) != 0;
    g_zoom = (int)GetPrivateProfileIntA("Overlay", "Zoom", 100, g_ini); if (g_zoom < 40 || g_zoom > 200) g_zoom = 100;
    g_scale = (int)GetPrivateProfileIntA("Overlay", "Scale", 0, g_ini); if (g_scale < 0 || g_scale > 8) g_scale = 0;
    if (GetPrivateProfileIntA("Overlay", "HubKey", -1, g_ini) == (UINT)-1) {
        WritePrivateProfileStringA("Overlay", "; HubKey", "virtual key that opens EmberSight, 45 = Insert", g_ini); ini_set("Overlay", "HubKey", 0x2D); }
    g_hubkey = (int)GetPrivateProfileIntA("Overlay", "HubKey", 0x2D, g_ini); if (g_hubkey <= 0 || g_hubkey > 0xFE) g_hubkey = 0x2D;
    g_mspeed = (int)GetPrivateProfileIntA("Overlay", "MouseSpeed", 100, g_ini);
    g_opthud = GetPrivateProfileIntA("Overlay", "HideHud", 1, g_ini) != 0;     /* v0.04 */
    g_optpause = GetPrivateProfileIntA("Overlay", "Pause", 1, g_ini) != 0;
    if (GetPrivateProfileIntA("Overlay", "Mode", -1, g_ini) == (UINT)-1) {   /* v0.07 */
        WritePrivateProfileStringA("Overlay", "; Mode", "1 = hub (Insert opens EmberSight with start bar, pause, HUD off), 0 = single (each mod opens its menu with its own key)", g_ini);
        ini_set("Overlay", "Mode", 0); }   /* v0.08: hub off by default */
    g_mode = GetPrivateProfileIntA("Overlay", "Mode", 0, g_ini) != 0; if (g_mspeed < 10 || g_mspeed > 1000) g_mspeed = 100;
}

BOOL WINAPI DllMain(HMODULE h, DWORD reason, void *r)
{
    (void)r;
    if (reason == 1) {
        char b[96];
        g_self = h; init_paths();
        wsprintfA(b, "EmberSight v%s geladen (Sprache %s, Zoom %d%%)", ES_VER, g_en ? "EN" : "DE", g_zoom); logw(b);
        hook_iat();
        patch_speed();   /* v0.03 */
    }
    return 1;
}
