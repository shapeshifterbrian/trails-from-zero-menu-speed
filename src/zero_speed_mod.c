/*
 * ZeroSpeedMod - menu animation speed-up and extended turbo range for "The Legend of Heroes: Trails from Zero" (Steam, x64)
 *
 * Loaded as a proxy xinput9_1_0.dll placed next to the game executable.
 * Forwards XInputGetState / XInputSetState to the real system DLL, and on load
 * patches the places where menu/window animation code reads the per-frame
 * delta time (milliseconds, WORD at [frameTimer+0xB0]) so that those reads
 * return delta * Multiplier. Only menu animation code is affected; field,
 * battle actions, events and audio keep their normal speed.
 *
 * Freestanding build (no CRT, no Windows SDK headers).
 */

typedef unsigned char      u8;
typedef unsigned short     u16;
typedef unsigned int       u32;
typedef unsigned long long u64;
typedef int                BOOL;
typedef unsigned long      DWORD;
typedef void              *HANDLE;
typedef void              *HMODULE;
typedef u64                SIZE_T;
typedef long long          INT_PTR;

#ifndef ZMS_TEST
#define WINAPI __stdcall
#define DLLIMPORT __declspec(dllimport)
#define DLLEXPORT __declspec(dllexport)
#else /* host-side unit test build */
#define WINAPI
#define DLLIMPORT
#define DLLEXPORT
#endif

#define DLL_PROCESS_ATTACH 1
#define MEM_COMMIT  0x1000
#define MEM_RESERVE 0x2000
#define PAGE_EXECUTE_READWRITE 0x40
#define GENERIC_WRITE 0x40000000
#define FILE_SHARE_READ 1
#define CREATE_ALWAYS 2
#define FILE_ATTRIBUTE_NORMAL 0x80
#define INVALID_HANDLE_VALUE ((HANDLE)(INT_PTR)-1)

DLLIMPORT HMODULE WINAPI GetModuleHandleA(const char *);
DLLIMPORT HMODULE WINAPI LoadLibraryA(const char *);
DLLIMPORT void *  WINAPI GetProcAddress(HMODULE, const char *);
DLLIMPORT DWORD   WINAPI GetModuleFileNameA(HMODULE, char *, DWORD);
DLLIMPORT DWORD   WINAPI GetSystemDirectoryA(char *, DWORD);
DLLIMPORT DWORD   WINAPI GetPrivateProfileStringA(const char *, const char *, const char *, char *, DWORD, const char *);
DLLIMPORT void *  WINAPI VirtualAlloc(void *, SIZE_T, DWORD, DWORD);
DLLIMPORT BOOL    WINAPI VirtualProtect(void *, SIZE_T, DWORD, DWORD *);
DLLIMPORT BOOL    WINAPI FlushInstructionCache(HANDLE, const void *, SIZE_T);
DLLIMPORT HANDLE  WINAPI GetCurrentProcess(void);
DLLIMPORT BOOL    WINAPI DisableThreadLibraryCalls(HMODULE);
DLLIMPORT HANDLE  WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
DLLIMPORT BOOL    WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
DLLIMPORT BOOL    WINAPI CloseHandle(HANDLE);
DLLIMPORT DWORD   WINAPI GetFileAttributesA(const char *);
DLLIMPORT HANDLE  WINAPI CreateThread(void *, SIZE_T, DWORD (WINAPI *)(void *), void *, DWORD, DWORD *);
DLLIMPORT void    WINAPI Sleep(DWORD);
DLLIMPORT DWORD   WINAPI GetCurrentProcessId(void);
DLLIMPORT short   WINAPI GetAsyncKeyState(int);
DLLIMPORT void *  WINAPI GetForegroundWindow(void);
DLLIMPORT DWORD   WINAPI GetWindowThreadProcessId(void *, DWORD *);

/* ---------- tiny libc replacements ---------- */
#ifndef ZMS_TEST
int _fltused = 0; /* MSVC ABI: required when floating point is used without the CRT */
#endif
void *memset(void *d, int c, SIZE_T n) { u8 *p = d; while (n--) *p++ = (u8)c; return d; }
void *memcpy(void *d, const void *s, SIZE_T n) { u8 *p = d; const u8 *q = s; while (n--) *p++ = *q++; return d; }
static int str_len(const char *s) { int n = 0; while (s[n]) n++; return n; }
static void str_cat(char *d, const char *s) { d += str_len(d); while ((*d++ = *s++)); }
static void str_cpy(char *d, const char *s) { while ((*d++ = *s++)); }

/* ---------- logging ---------- */
static HANDLE g_log = INVALID_HANDLE_VALUE;
static void log_s(const char *s) {
    DWORD w;
    if (g_log != INVALID_HANDLE_VALUE) WriteFile(g_log, s, (DWORD)str_len(s), &w, 0);
}
static void log_hex(u64 v) {
    char b[19]; int i;
    b[0] = '0'; b[1] = 'x';
    for (i = 0; i < 16; i++) b[2 + i] = "0123456789ABCDEF"[(v >> (60 - 4 * i)) & 15];
    b[18] = 0;
    log_s(b);
}
static void log_dec(u32 v) {
    char b[12]; int i = 11; b[i] = 0;
    do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    log_s(b + i);
}

/* ---------- config ---------- */
static char g_dir[600];  /* folder of this DLL, with trailing backslash */
static char g_ini[640];

static void init_paths(HMODULE self) {
    int i, last = -1;
    GetModuleFileNameA(self, g_dir, 520);
    for (i = 0; g_dir[i]; i++) if (g_dir[i] == '\\' || g_dir[i] == '/') last = i;
    g_dir[last + 1] = 0;
    /* ZeroSpeedMod.ini; fall back to the pre-rename ZeroMenuSpeed.ini if only that exists */
    str_cpy(g_ini, g_dir);
    str_cat(g_ini, "ZeroSpeedMod.ini");
    if (GetFileAttributesA(g_ini) == (DWORD)0xFFFFFFFF) {
        char old[640];
        str_cpy(old, g_dir);
        str_cat(old, "ZeroMenuSpeed.ini");
        if (GetFileAttributesA(old) != (DWORD)0xFFFFFFFF) str_cpy(g_ini, old);
    }
}

static int ini_int(const char *sec, const char *key, int def) {
    char b[32]; int v = 0, neg = 0, i = 0;
    if (!GetPrivateProfileStringA(sec, key, "", b, sizeof b, g_ini) || !b[0]) return def;
    while (b[i] == ' ') i++;
    if (b[i] == '-') { neg = 1; i++; }
    if (b[i] < '0' || b[i] > '9') return def;
    while (b[i] >= '0' && b[i] <= '9') v = v * 10 + (b[i++] - '0');
    return neg ? -v : v;
}

/* parse "2.5" -> 640 (fixed point, x256) */
static u32 ini_mult256(const char *sec, const char *key, u32 def) {
    char b[32]; u32 ip = 0, frac = 0, scale = 1; int i = 0;
    if (!GetPrivateProfileStringA(sec, key, "", b, sizeof b, g_ini) || !b[0]) return def;
    while (b[i] == ' ') i++;
    if (b[i] < '0' || b[i] > '9') return def;
    while (b[i] >= '0' && b[i] <= '9') ip = ip * 10 + (u32)(b[i++] - '0');
    if (b[i] == '.') {
        i++;
        while (b[i] >= '0' && b[i] <= '9' && scale < 10000) { frac = frac * 10 + (u32)(b[i++] - '0'); scale *= 10; }
    }
    if (ip > 100) ip = 100;
    return ip * 256 + (frac * 256 + scale / 2) / scale;
}

/* ---------- patch sites ----------
 * Each site is a 7-byte "movzx eax, word ptr [reg+0B0h]" reading the frame delta (ms).
 * It is replaced by "call stub ; nop ; nop". The stub re-executes the original
 * instruction, then does eax = (eax * mult256) >> 8 and returns.
 * Flags are clobbered, which was verified safe at every site (the next instructions
 * set flags before reading them).
 */
typedef struct {
    u32 rva;
    u8  orig[7];
    const char *key;    /* ini key in [Targets] */
    const char *desc;
} Site;

static const Site g_sites[] = {
    { 0x284681, {0x0F,0xB7,0x82,0xB0,0x00,0x00,0x00}, "WindowFade",  "window fade in/out (most menu windows)" },
    { 0x1ECA49, {0x0F,0xB7,0x82,0xB0,0x00,0x00,0x00}, "CampTop",     "camp top menu slide-in/out (CCampTopMenu)" },
    { 0x1ED8FA, {0x0F,0xB7,0x81,0xB0,0x00,0x00,0x00}, "CampMenu",    "camp menu item fade (CCampMenu)" },
    { 0x292769, {0x0F,0xB7,0x82,0xB0,0x00,0x00,0x00}, "CampSubAnim", "camp menu sub-animation (eased slide)" },
    { 0x1FBFC5, {0x0F,0xB7,0x82,0xB0,0x00,0x00,0x00}, "SystemMenu",  "system / note / shop top menus" },
    { 0x1E27FF, {0x0F,0xB7,0x82,0xB0,0x00,0x00,0x00}, "ExtraMenu",   "extra / record menus" },
};
#define NSITES (sizeof g_sites / sizeof g_sites[0])

static u8 *alloc_near(u8 *base) {
    u64 a;
    /* try below the image first, then above, in 64 KB steps, within ~1.5 GB */
    for (a = ((u64)base - 0x10000) & ~0xFFFFull; a > (u64)base - 0x60000000ull; a -= 0x10000) {
        u8 *p = VirtualAlloc((void *)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (p) return p;
    }
    for (a = ((u64)base + 0x01000000) & ~0xFFFFull; a < (u64)base + 0x60000000ull; a += 0x10000) {
        u8 *p = VirtualAlloc((void *)a, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (p) return p;
    }
    return 0;
}

static int bytes_eq(const u8 *a, const u8 *b, int n) { while (n--) if (*a++ != *b++) return 0; return 1; }

/* ---------- turbo (high speed mode) range ----------
 * The game's settings define turboFactorBattle (default 4) and turboFactorField (default 2)
 * as integer range options 2..6, built during static initialisation of the exe:
 *     mov edx, <default> ; lea r9d,[rdx+imm8] (max) ; lea r8d,... (min) ; call RangeSetting ctor
 * Rewriting imm8 raises the maximum the in-game settings screen offers. The values are
 * consumed as plain multipliers (battle: frame delta x factor, field: update steps x factor).
 * This runs in DllMain, i.e. before the exe's CRT runs those static initialisers.
 */
typedef struct {
    u32 rva;          /* address of the 4-byte "lea r9d,[rdx+imm8]" */
    u8  ctx[9];       /* expected bytes: mov edx,imm32 (5) + lea r9d,[rdx+imm8] (4) */
    u32 def;          /* default value loaded into edx */
    const char *name;
} TurboSite;

static const TurboSite g_turbo[] = {
    { 0x118366, {0xBA,0x04,0x00,0x00,0x00, 0x44,0x8D,0x4A,0x02}, 4, "turboFactorBattle" },
    { 0x118390, {0xBA,0x02,0x00,0x00,0x00, 0x44,0x8D,0x4A,0x04}, 2, "turboFactorField"  },
};

static u32 apply_turbo_patches(u8 *base) {
    int maxf = ini_int("Turbo", "MaxFactor", 16);
    u32 k, n = 0;
    log_s("turbo max factor: "); log_dec((u32)(maxf < 0 ? 0 : maxf)); log_s("\r\n");
    if (maxf <= 6) { log_s("turbo: MaxFactor <= 6, game default range kept\r\n"); return 0; }
    if (maxf > 64) maxf = 64;
    for (k = 0; k < sizeof g_turbo / sizeof g_turbo[0]; k++) {
        const TurboSite *t = &g_turbo[k];
        u8 *lea = base + t->rva;
        u8 *ctx = lea - 5;
        DWORD old;
        log_s(t->name); log_s(" @"); log_hex((u64)lea); log_s(": ");
        if (!bytes_eq(ctx, t->ctx, 9)) { log_s("SKIPPED - bytes differ (different game version?)\r\n"); continue; }
        if (!VirtualProtect(lea, 4, PAGE_EXECUTE_READWRITE, &old)) { log_s("SKIPPED - VirtualProtect failed\r\n"); continue; }
        lea[3] = (u8)(maxf - (int)t->def);
        VirtualProtect(lea, 4, old, &old);
        FlushInstructionCache(GetCurrentProcess(), lea, 4);
        log_s("range 2..6 -> 2.."); log_dec((u32)maxf); log_s("\r\n");
        n++;
    }
    return n;
}

/* ---------- modal-loop speed (casino poker, notebook) ----------
 * Poker and the notebook run their own per-frame loops. Each frame they call a
 * routine that recomputes the frame timer's time step:
 *     timer+0x24 (float ms) = frame ms * timer+0x28 (time-scale, normally 1.0)
 * and the loops' logic advances with timer+0x24. We replace the call in each loop
 * with a stub that multiplies timer+0x28 by K for the duration of the call and then
 * restores it, so only that loop's time step is K times larger. For the notebook
 * the stub also scales the integer ms (timer+0xB0, +0xAE) used by its windows.
 * timer = *(*(u64*)0x1404C3C30 + 0x72CA48).
 */
#define GAME_GLOBAL_RVA 0x4C3C30u
#define TIMER_OFFSET    0x72CA48u

typedef struct {
    u32 rva;          /* the 5-byte "call rel32" to replace */
    u32 target;       /* rva it must currently call */
    int post_ms;      /* also scale timer+0xB0/+0xAE after the call */
    const char *key;  /* ini key in [MiniGame] */
    u32 def256;       /* default multiplier x256 */
    const char *desc;
} LoopSite;

static const LoopSite g_loops[] = {
    { 0x2E594E, 0x2CF1C0, 0, "PokerSpeed",    768, "casino minigame loop (poker): time step" },
    { 0x2A5455, 0x2776A0, 1, "NotebookSpeed", 640, "notebook loop: time step + ms" },
};

static u8 *emit_u32(u8 *s, u32 v) { s[0] = (u8)v; s[1] = (u8)(v >> 8); s[2] = (u8)(v >> 16); s[3] = (u8)(v >> 24); return s + 4; }
static u8 *emit(u8 *s, const u8 *b, int n) { while (n--) *s++ = *b++; return s; }
static u32 rel32(u8 *from_next, u8 *to) { return (u32)(INT_PTR)(to - from_next); }

/* Build the scaled-call stub at s; returns end. kf = multiplier as float bits. */
static u8 *build_loop_stub(u8 *s, u8 *base, u8 *target, u32 kf, u32 k256, int post_ms) {
    static const u8 a0[] = { 0x53, 0x48,0x83,0xEC,0x30 };                    /* push rbx ; sub rsp,30h */
    static const u8 a2[] = { 0x48,0x8B,0x98, 0x48,0xCA,0x72,0x00,             /* mov rbx,[rax+72CA48h] */
                             0xF3,0x0F,0x11,0x44,0x24,0x24,                   /* movss [rsp+24h],xmm0 */
                             0x8B,0x43,0x28,                                  /* mov eax,[rbx+28h] */
                             0x89,0x44,0x24,0x20,                             /* mov [rsp+20h],eax */
                             0xF3,0x0F,0x10,0x43,0x28 };                      /* movss xmm0,[rbx+28h] */
    static const u8 a4[] = { 0xF3,0x0F,0x11,0x43,0x28,                        /* movss [rbx+28h],xmm0 */
                             0xF3,0x0F,0x10,0x44,0x24,0x24 };                 /* movss xmm0,[rsp+24h] */
    static const u8 a6[] = { 0x8B,0x4C,0x24,0x20, 0x89,0x4B,0x28 };          /* mov ecx,[rsp+20h] ; mov [rbx+28h],ecx */
    static const u8 tail[] = { 0x48,0x83,0xC4,0x30, 0x5B, 0xC3 };            /* add rsp,30h ; pop rbx ; ret */
    u8 *kpos;
    int f;

    s = emit(s, a0, sizeof a0);
    s[0] = 0x48; s[1] = 0x8B; s[2] = 0x05;                                     /* mov rax,[rip+rel] (game global) */
    emit_u32(s + 3, rel32(s + 7, base + GAME_GLOBAL_RVA)); s += 7;
    s = emit(s, a2, sizeof a2);
    s[0] = 0xF3; s[1] = 0x0F; s[2] = 0x59; s[3] = 0x05;                        /* mulss xmm0,[rip+K] (patched below) */
    kpos = s; s += 8;
    s = emit(s, a4, sizeof a4);
    s[0] = 0xE8; emit_u32(s + 1, rel32(s + 5, target)); s += 5;                 /* call target */
    s = emit(s, a6, sizeof a6);
    if (post_ms) {
        for (f = 0; f < 2; f++) {
            u8 off = f ? 0xAE : 0xB0;
            u8 ld[] = { 0x0F,0xB7,0x8B, off,0x00,0x00,0x00 };                  /* movzx ecx,word [rbx+off] */
            u8 st[] = { 0x66,0x89,0x8B, off,0x00,0x00,0x00 };                  /* mov [rbx+off],cx */
            s = emit(s, ld, 7);
            s[0] = 0x69; s[1] = 0xC9; emit_u32(s + 2, k256); s += 6;            /* imul ecx,ecx,k256 */
            s[0] = 0xC1; s[1] = 0xE9; s[2] = 0x08; s += 3;                      /* shr ecx,8 */
            s = emit(s, st, 7);
        }
    }
    s = emit(s, tail, sizeof tail);
    /* constant K, then fix up the mulss displacement */
    while (((INT_PTR)s) & 3) *s++ = 0xCC;
    emit_u32(kpos + 4, rel32(kpos + 8, s));
    s = emit_u32(s, kf);
    return s;
}

static u32 f32_bits(float f) { union { float f; u32 u; } c; c.f = f; return c.u; }

static u32 apply_loop_patches(u8 *base) {
    u8 *page = 0, *s = 0;
    u32 k, n = 0;
    for (k = 0; k < sizeof g_loops / sizeof g_loops[0]; k++) {
        const LoopSite *l = &g_loops[k];
        u8 *site = base + l->rva;
        u32 m = ini_mult256("MiniGame", l->key, l->def256);
        DWORD old;
        u8 *stub;
        log_s(l->key); log_s(" @"); log_hex((u64)site); log_s(": ");
        if (m <= 256) { log_s("off (multiplier <= 1)\r\n"); continue; }
        if (m > 2560) m = 2560;
        if (site[0] != 0xE8 || (u32)((site + 5 + *(int *)(site + 1)) - base) != l->target) {
            log_s("SKIPPED - bytes differ (different game version?)\r\n"); continue;
        }
        if (!page) {
            page = alloc_near(base);
            if (!page) { log_s("ERROR: could not allocate stub memory\r\n"); return n; }
            s = page;
        }
        stub = s;
        s = build_loop_stub(s, base, base + l->target, f32_bits((float)m / 256.0f), m, l->post_ms);
        s = (u8 *)(((INT_PTR)s + 15) & ~(INT_PTR)15);
        if (!VirtualProtect(site, 5, PAGE_EXECUTE_READWRITE, &old)) { log_s("SKIPPED - VirtualProtect failed\r\n"); continue; }
        emit_u32(site + 1, rel32(site + 5, stub));
        VirtualProtect(site, 5, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 5);
        log_s("x256="); log_dec(m); log_s(" patched ("); log_s(l->desc); log_s(")\r\n");
        n++;
    }
    if (page) FlushInstructionCache(GetCurrentProcess(), page, 0x1000);
    return n;
}

/* ---------- fix: shop name window reading a closed window ----------
 * CShopNameWindow's draw routine (0x1402CC300) reads the opacity (+0x13C) of a
 * neighbouring shop window to match it. In several states it does so without checking
 * that the window still exists (other states do check). When that window has already
 * closed (more likely with faster fades), the pointer is null and the game crashes
 * (exchange shop, orbment modification shop). Each unchecked
 *     movss xmm0, dword ptr [rcx+13Ch]     (F3 0F 10 81 3C 01 00 00)
 * becomes "call stub; nop x3". The stub substitutes a zero-filled dummy window when
 * rcx is null (opacity 0: the name is simply not drawn for that frame).
 */
static const u32 g_shopname_sites[] = {
    0x2CCDEC, 0x2CCE49, 0x2CCE94, 0x2CCF03, 0x2CCF68, 0x2CCFE4, 0x2CD041, 0x2CD0A6, 0x2CD113,
};

static u8 *build_null_alpha_stub(u8 *s, u8 *dummy) {
    static const u8 load[] = { 0xF3,0x0F,0x10,0x81,0x3C,0x01,0x00,0x00, 0xC3 }; /* movss xmm0,[rcx+13Ch] ; ret */
    s[0] = 0x48; s[1] = 0x85; s[2] = 0xC9;                 /* test rcx,rcx */
    s[3] = 0x75; s[4] = 0x07;                              /* jnz +7 */
    s[5] = 0x48; s[6] = 0x8D; s[7] = 0x0D;                 /* lea rcx,[rip+dummy] */
    emit_u32(s + 8, rel32(s + 12, dummy));
    return emit(s + 12, load, sizeof load);
}

static u32 apply_fix_patches(u8 *base) {
    static const u8 orig[8] = { 0xF3,0x0F,0x10,0x81,0x3C,0x01,0x00,0x00 };
    u8 *page, *stub;
    u32 k, n = 0;
    if (!ini_int("Fix", "ShopNameWindow", 1)) { log_s("ShopNameWindow fix: off (ini)\r\n"); return 0; }
    for (k = 0; k < sizeof g_shopname_sites / sizeof g_shopname_sites[0]; k++)
        if (!bytes_eq(base + g_shopname_sites[k], orig, 8)) {
            log_s("ShopNameWindow fix: SKIPPED - bytes differ (different game version?)\r\n");
            return 0;
        }
    page = alloc_near(base);
    if (!page) { log_s("ShopNameWindow fix: ERROR - could not allocate stub memory\r\n"); return 0; }
    /* page layout: stub at +0, zero-filled dummy window at +0x400 (VirtualAlloc memory is zeroed) */
    stub = page;
    build_null_alpha_stub(stub, page + 0x400);
    FlushInstructionCache(GetCurrentProcess(), page, 0x1000);
    for (k = 0; k < sizeof g_shopname_sites / sizeof g_shopname_sites[0]; k++) {
        u8 *site = base + g_shopname_sites[k];
        DWORD old;
        if (!VirtualProtect(site, 8, PAGE_EXECUTE_READWRITE, &old)) continue;
        site[0] = 0xE8; emit_u32(site + 1, rel32(site + 5, stub));
        site[5] = 0x90; site[6] = 0x90; site[7] = 0x90;
        VirtualProtect(site, 8, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 8);
        n++;
    }
    log_s("ShopNameWindow fix: "); log_dec(n); log_s(" read(s) null-checked\r\n");
    return n;
}

/* ---------- hide the turbo (high speed mode) overlay ----------
 * The overlay object at game+0x260 keeps a fade level at +0x168 (0..10, rising while
 * turbo is on). Its draw routine skips drawing when the level is <= 0:
 *     0x14025EF2F  jle 0x14025F03B   (0F 8E 06 01 00 00)
 * Making that jump unconditional (E9 07 01 00 00 90) skips the two draw calls; the
 * skipped block only prepares arguments for them, so no game state is affected.
 */
static u32 apply_overlay_patch(u8 *base) {
    static const u8 orig[6] = { 0x0F,0x8E,0x06,0x01,0x00,0x00 };
    static const u8 repl[6] = { 0xE9,0x07,0x01,0x00,0x00,0x90 };
    u8 *site = base + 0x25EF2F;
    DWORD old;
    if (!ini_int("Display", "HideTurboOverlay", 1)) { log_s("turbo overlay: shown (ini)\r\n"); return 0; }
    if (!bytes_eq(site, orig, 6)) { log_s("turbo overlay: SKIPPED - bytes differ (different game version?)\r\n"); return 0; }
    if (!VirtualProtect(site, 6, PAGE_EXECUTE_READWRITE, &old)) { log_s("turbo overlay: SKIPPED - VirtualProtect failed\r\n"); return 0; }
    memcpy(site, repl, 6);
    VirtualProtect(site, 6, old, &old);
    FlushInstructionCache(GetCurrentProcess(), site, 6);
    log_s("turbo overlay: hidden\r\n");
    return 1;
}

/* ---------- menu animation speed ---------- */
static u32 apply_menu_patches(u8 *base) {
    u8 *stubs, *s;
    u32 mult, k, patched = 0;

    mult = ini_mult256("Speed", "Multiplier", 640); /* default 2.5x */
    if (mult < 64) mult = 64;        /* min 0.25x */
    if (mult > 2560) mult = 2560;    /* max 10x */
    log_s("menu multiplier x256: "); log_dec(mult); log_s("\r\n");

    stubs = alloc_near(base);
    if (!stubs) { log_s("ERROR: could not allocate stub memory near the image\r\n"); return 0; }
    log_s("stub page: "); log_hex((u64)stubs); log_s("\r\n");
    s = stubs;
    for (k = 0; k < NSITES; k++) {
        const Site *st = &g_sites[k];
        u8 *site = base + st->rva;
        DWORD old;
        INT_PTR rel;

        log_s(st->key); log_s(" @"); log_hex((u64)site); log_s(": ");
        if (!ini_int("Targets", st->key, 1)) { log_s("off (ini)\r\n"); continue; }
        if (!bytes_eq(site, st->orig, 7)) { log_s("SKIPPED - bytes differ (different game version?)\r\n"); continue; }

        /* stub: <orig 7 bytes> ; imul eax,eax,mult (69 C0 imm32) ; shr eax,8 (C1 E8 08) ; ret */
        memcpy(s, st->orig, 7);
        s[7] = 0x69; s[8] = 0xC0;
        s[9] = (u8)mult; s[10] = (u8)(mult >> 8); s[11] = (u8)(mult >> 16); s[12] = (u8)(mult >> 24);
        s[13] = 0xC1; s[14] = 0xE8; s[15] = 0x08;
        s[16] = 0xC3;

        rel = (INT_PTR)(s - (site + 5));
        if (rel > 0x7FFFFFFFll || rel < -0x80000000ll) { log_s("SKIPPED - stub out of range\r\n"); continue; }

        if (!VirtualProtect(site, 7, PAGE_EXECUTE_READWRITE, &old)) { log_s("SKIPPED - VirtualProtect failed\r\n"); continue; }
        site[0] = 0xE8;
        site[1] = (u8)rel; site[2] = (u8)(rel >> 8); site[3] = (u8)(rel >> 16); site[4] = (u8)(rel >> 24);
        site[5] = 0x90; site[6] = 0x90;
        VirtualProtect(site, 7, old, &old);
        FlushInstructionCache(GetCurrentProcess(), site, 7);

        log_s("patched ("); log_s(st->desc); log_s(")\r\n");
        patched++;
        s += 32;
    }
    FlushInstructionCache(GetCurrentProcess(), stubs, 0x1000);
    return patched;
}

static void apply_patches(void) {
    u8 *base = (u8 *)GetModuleHandleA(0);
    u32 menu, turbo, loops, fixes;

    log_s("ZeroSpeedMod v1.3.2\r\nini: "); log_s(g_ini);
    log_s("\r\nimage base: "); log_hex((u64)base); log_s("\r\n");

    if (!ini_int("General", "Enabled", 1)) { log_s("disabled in ini, nothing patched\r\n"); return; }

    menu = apply_menu_patches(base);
    turbo = apply_turbo_patches(base);
    loops = apply_loop_patches(base);
    fixes = apply_fix_patches(base);
    fixes += apply_overlay_patch(base);
    log_s("done: "); log_dec(menu); log_s(" menu site(s), "); log_dec(turbo); log_s(" turbo setting(s), ");
    log_dec(loops); log_s(" minigame loop(s), "); log_dec(fixes); log_s(" fix(es) patched\r\n");
}

/* ---------- turbo factor hotkey ----------
 * The game reads the turbo factors every frame straight from its settings objects:
 *     field  : int at 0x1404DBF94 (turboFactorField  setting + 0x64)
 *     battle : int at 0x1404DBF0C (turboFactorBattle setting + 0x64)
 * A key (game window in front) or a controller button (default L3) cycles them through
 * the list in [TurboToggle] Factors. Nothing is shown or played. Values are clamped to
 * 2..64: battle code computes factor/2 and divides by it, so 1 would crash.
 */
#define TURBO_FIELD_RVA  0x4DBF94u
#define TURBO_BATTLE_RVA 0x4DBF0Cu

static int  g_tt_factors[8];
static int  g_tt_count;
static int  g_tt_apply;          /* 1 field, 2 battle, 3 both */
static int  g_tt_vk;
static u16  g_tt_pad;            /* XInput button mask, 0 = off */
static u16  g_tt_pad_held[4];    /* per controller: combo currently held (buttons masked) */
static u8  *g_tt_base;

static int str_ieq(const char *a, const char *b) {
    for (;; a++, b++) {
        char x = *a, y = *b;
        if (x >= 'a' && x <= 'z') x -= 32;
        if (y >= 'a' && y <= 'z') y -= 32;
        if (x != y) return 0;
        if (!x) return 1;
    }
}

/* "F6", "F12", "A", "7", "0x75" -> virtual-key code; 0 if unknown */
static int parse_vk(const char *s) {
    int v = 0, i;
    while (*s == ' ') s++;
    if (!*s) return 0;
    if (s[0] == '0' && (s[1] == 'x' || s[1] == 'X')) {
        for (i = 2; s[i]; i++) {
            char c = s[i];
            int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
            if (d < 0) break;
            v = v * 16 + d;
        }
        return v > 0 && v < 256 ? v : 0;
    }
    if ((s[0] == 'F' || s[0] == 'f') && s[1] >= '1' && s[1] <= '9') {
        v = s[1] - '0';
        if (s[2] >= '0' && s[2] <= '9') v = v * 10 + (s[2] - '0');
        return v >= 1 && v <= 24 ? 0x6F + v : 0;
    }
    if (!s[1] || s[1] == ' ') {
        char c = s[0];
        if (c >= 'a' && c <= 'z') c -= 32;
        if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) return c;
    }
    return 0;
}

/* "BACK+RB" -> XInput button mask; 0 if empty or unknown */
static u16 parse_pad(const char *s) {
    static const char *names[] = { "UP","DOWN","LEFT","RIGHT","START","BACK","L3","R3","LB","RB","","","A","B","X","Y" };
    char tok[16];
    u16 mask = 0;
    int i, n;
    while (*s) {
        while (*s == ' ' || *s == '+') s++;
        n = 0;
        while (*s && *s != '+' && *s != ' ' && n < 15) tok[n++] = *s++;
        tok[n] = 0;
        if (!n) break;
        for (i = 0; i < 16; i++) if (names[i][0] && str_ieq(tok, names[i])) break;
        if (i == 16) return 0;
        mask |= (u16)(1u << i);
    }
    return mask;
}

static void tt_cycle(void) {
    int *field = (int *)(g_tt_base + TURBO_FIELD_RVA);
    int *battle = (int *)(g_tt_base + TURBO_BATTLE_RVA);
    int cur = (g_tt_apply & 1) ? *field : *battle;
    int i, next;
    for (i = 0; i < g_tt_count; i++) if (g_tt_factors[i] == cur) break;
    next = g_tt_factors[i < g_tt_count ? (i + 1) % g_tt_count : 0];
    if (g_tt_apply & 1) *(volatile int *)field = next;
    if (g_tt_apply & 2) *(volatile int *)battle = next;
}

static int game_in_front(void) {
    DWORD pid = 0;
    void *w = GetForegroundWindow();
    if (!w) return 0;
    GetWindowThreadProcessId(w, &pid);
    return pid == GetCurrentProcessId();
}

static DWORD WINAPI tt_key_thread(void *arg) {
    int was = 0;
    (void)arg;
    for (;;) {
        int down = (GetAsyncKeyState(g_tt_vk) & 0x8000) != 0;
        if (down && !was && game_in_front()) tt_cycle();
        was = down;
        Sleep(15);
    }
}

/* Called with every successful XInputGetState result. state+4 = wButtons. */
static void tt_pad(DWORD idx, u8 *state) {
    u16 *buttons = (u16 *)(state + 4);
    if (!g_tt_pad || idx > 3) return;
    if ((*buttons & g_tt_pad) == g_tt_pad) {
        if (!g_tt_pad_held[idx]) { g_tt_pad_held[idx] = 1; tt_cycle(); }
    } else if (!(*buttons & g_tt_pad)) {
        g_tt_pad_held[idx] = 0;
    }
    /* while the combination is held (until all its buttons are released), hide those
     * buttons from the game so the combination does not also trigger game actions */
    if (g_tt_pad_held[idx]) *buttons &= (u16)~g_tt_pad;
}

static void setup_turbo_toggle(u8 *base) {
    char b[96];
    int i, v;
    const char *p;
    g_tt_base = base;
    if (!ini_int("TurboToggle", "Enabled", 1)) { log_s("turbo toggle: off (ini)\r\n"); return; }
    /* the two reads must exist as expected, or this is another game version */
    if (!(base[0x2713F0] == 0x0F && base[0x2713F1] == 0xAF && base[0x2713F2] == 0x1D &&
          *(int *)(base + 0x2713F3) == (int)(TURBO_FIELD_RVA - 0x2713F7) &&
          base[0x157B9C] == 0x8B && base[0x157B9D] == 0x05 &&
          *(int *)(base + 0x157B9E) == (int)(TURBO_BATTLE_RVA - 0x157BA2))) {
        log_s("turbo toggle: SKIPPED - bytes differ (different game version?)\r\n");
        return;
    }
    if (!GetPrivateProfileStringA("TurboToggle", "Factors", "2,4", b, sizeof b, g_ini)) str_cpy(b, "2,4");
    g_tt_count = 0;
    for (p = b; *p && g_tt_count < 8;) {
        while (*p && (*p < '0' || *p > '9')) p++;
        if (!*p) break;
        v = 0;
        while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
        if (v < 2) v = 2;
        if (v > 64) v = 64;
        g_tt_factors[g_tt_count++] = v;
    }
    if (g_tt_count < 2) { g_tt_factors[0] = 2; g_tt_factors[1] = 4; g_tt_count = 2; }

    GetPrivateProfileStringA("TurboToggle", "Apply", "field", b, sizeof b, g_ini);
    g_tt_apply = str_ieq(b, "field") ? 1 : str_ieq(b, "battle") ? 2 : 3;

    GetPrivateProfileStringA("TurboToggle", "Key", "F6", b, sizeof b, g_ini);
    g_tt_vk = parse_vk(b);
    GetPrivateProfileStringA("TurboToggle", "PadButtons", "L3", b, sizeof b, g_ini);
    g_tt_pad = parse_pad(b);

    log_s("turbo toggle: factors");
    for (i = 0; i < g_tt_count; i++) { log_s(i ? "," : " "); log_dec((u32)g_tt_factors[i]); }
    log_s(g_tt_apply == 1 ? ", field" : g_tt_apply == 2 ? ", battle" : ", field+battle");
    log_s(", key vk "); log_dec((u32)g_tt_vk);
    log_s(", pad mask "); log_dec(g_tt_pad); log_s("\r\n");
    if (g_tt_vk) CreateThread(0, 0, tt_key_thread, 0, 0, 0);
}

/* ---------- XInput forwarding ---------- */
typedef DWORD (WINAPI *PFN_GetState)(DWORD, void *);
typedef DWORD (WINAPI *PFN_SetState)(DWORD, void *);
static PFN_GetState g_getState;
static PFN_SetState g_setState;
static int g_loaded;

static void load_real(void) {
    char path[600];
    HMODULE h;
    if (g_loaded) return;
    g_loaded = 1;
    GetSystemDirectoryA(path, 520);
    str_cat(path, "\\xinput9_1_0.dll");
    h = LoadLibraryA(path);
    if (h) {
        g_getState = (PFN_GetState)GetProcAddress(h, "XInputGetState");
        g_setState = (PFN_SetState)GetProcAddress(h, "XInputSetState");
    }
}

#define ERROR_DEVICE_NOT_CONNECTED 1167

DLLEXPORT DWORD WINAPI XInputGetState(DWORD idx, void *state) {
    DWORD r;
    load_real();
    r = g_getState ? g_getState(idx, state) : ERROR_DEVICE_NOT_CONNECTED;
    if (r == 0 && state && g_tt_base) tt_pad(idx, (u8 *)state);
    return r;
}

DLLEXPORT DWORD WINAPI XInputSetState(DWORD idx, void *vib) {
    load_real();
    return g_setState ? g_setState(idx, vib) : ERROR_DEVICE_NOT_CONNECTED;
}

/* ---------- entry ---------- */
BOOL WINAPI DllMain(HMODULE self, DWORD reason, void *reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        char logpath[640];
        DisableThreadLibraryCalls(self);
        init_paths(self);
        str_cpy(logpath, g_dir);
        str_cat(logpath, "ZeroSpeedMod.log");
        g_log = CreateFileA(logpath, GENERIC_WRITE, FILE_SHARE_READ, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
        apply_patches();
        if (ini_int("General", "Enabled", 1)) setup_turbo_toggle((u8 *)GetModuleHandleA(0));
        if (ini_int("Debug", "CrashLog", 1)) {
            extern void zms_crashlog_start(const char *dir);
            zms_crashlog_start(g_dir);
            log_s("crash log: on (ZeroSpeedMod_crash.log)\r\n");
        }
        if (ini_int("Debug", "Profile", 0)) {
            extern void zms_profiler_start(const char *dir);
            zms_profiler_start(g_dir);
            log_s("profiler: on (F5 notebook / F6 poker / F7 idle: press once to start, again to write)\r\n");
        }
        if (g_log != INVALID_HANDLE_VALUE) { CloseHandle(g_log); g_log = INVALID_HANDLE_VALUE; }
    }
    return 1;
}
