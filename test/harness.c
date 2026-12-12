/* Host (Linux x86-64) test: map zero.exe sections, run apply_patches(), then execute the stubs. */
#define ZMS_TEST 1
#define memset zms_memset
#define memcpy zms_memcpy
#include "../src/zero_speed_mod.c"
#undef memset
#undef memcpy

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

static u8 *g_image;
void zms_profiler_start(const char *d) { (void)d; }
void zms_crashlog_start(const char *d) { (void)d; }
static const char *g_ini_mult = "2.5";
static int g_disable_campmenu = 0;
static const char *g_maxfactor = 0;

HMODULE GetModuleHandleA(const char *n) { (void)n; return g_image; }
HMODULE LoadLibraryA(const char *n) { (void)n; return 0; }
void *GetProcAddress(HMODULE h, const char *n) { (void)h; (void)n; return 0; }
DWORD GetModuleFileNameA(HMODULE h, char *b, DWORD n) { (void)h; (void)n; strcpy(b, "C:\\Games\\Zero\\xinput9_1_0.dll"); return 1; }
DWORD GetSystemDirectoryA(char *b, DWORD n) { (void)n; strcpy(b, "C:\\Windows\\System32"); return 1; }
DWORD GetPrivateProfileStringA(const char *sec, const char *key, const char *def, char *out, DWORD n, const char *f) {
    (void)f;
    if (!strcmp(sec, "Speed") && !strcmp(key, "Multiplier")) { snprintf(out, n, "%s", g_ini_mult); return strlen(out); }
    if (!strcmp(sec, "Targets") && !strcmp(key, "CampMenu") && g_disable_campmenu) { snprintf(out, n, "0"); return 1; }
    if (!strcmp(sec, "Turbo") && !strcmp(key, "MaxFactor") && g_maxfactor) { snprintf(out, n, "%s", g_maxfactor); return strlen(out); }
    snprintf(out, n, "%s", def); return strlen(out);
}
void *VirtualAlloc(void *a, SIZE_T sz, DWORD t, DWORD p) {
    (void)t; (void)p;
    void *r = mmap(a, sz, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    return r == MAP_FAILED ? 0 : r;
}
BOOL VirtualProtect(void *a, SIZE_T s, DWORD n, DWORD *o) { (void)a; (void)s; (void)n; *o = 0x20; return 1; }
BOOL FlushInstructionCache(HANDLE h, const void *a, SIZE_T s) { (void)h; (void)a; (void)s; return 1; }
HANDLE GetCurrentProcess(void) { return 0; }
BOOL DisableThreadLibraryCalls(HMODULE h) { (void)h; return 1; }
HANDLE CreateFileA(const char *a, DWORD b, DWORD c, void *d, DWORD e, DWORD f, HANDLE g) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g; return (HANDLE)1; }
BOOL WriteFile(HANDLE h, const void *b, DWORD n, DWORD *w, void *o) { (void)h; (void)o; fwrite(b, 1, n, stdout); *w = n; return 1; }
BOOL CloseHandle(HANDLE h) { (void)h; return 1; }
HANDLE CreateThread(void *a, SIZE_T b, DWORD (*c)(void *), void *d, DWORD e, DWORD *f) { (void)a;(void)b;(void)c;(void)d;(void)e;(void)f; return (HANDLE)1; }
void Sleep(DWORD a) { (void)a; }
DWORD GetCurrentProcessId(void) { return 42; }
static int g_have_new = 1, g_have_old = 0;
DWORD GetFileAttributesA(const char *p) {
    if (strstr(p, "ZeroSpeedMod.ini")) return g_have_new ? 0x20 : 0xFFFFFFFF;
    if (strstr(p, "ZeroMenuSpeed.ini")) return g_have_old ? 0x20 : 0xFFFFFFFF;
    return 0xFFFFFFFF;
}
short GetAsyncKeyState(int k) { (void)k; return 0; }
void *GetForegroundWindow(void) { return (void *)1; }
DWORD GetWindowThreadProcessId(void *w, DWORD *pid) { (void)w; *pid = 42; return 1; }

typedef u32 (*stubfn)(u64 rdi, u64 rsi, u64 rdx, u64 rcx);

int main(int argc, char **argv) {
    FILE *f = fopen(argv[1], "rb");
    static u8 file[6 << 20];
    size_t n = fread(file, 1, sizeof file, f); fclose(f);
    if (argc > 2) g_ini_mult = argv[2];
    if (argc > 3) g_disable_campmenu = atoi(argv[3]);
    if (argc > 4) g_maxfactor = argv[4];

    /* map image at its preferred base so near-allocation is realistic */
    u32 pe = *(u32 *)(file + 0x3c);
    u16 nsec = *(u16 *)(file + pe + 6), optsz = *(u16 *)(file + pe + 20);
    u32 imgsz = *(u32 *)(file + pe + 24 + 56);
    g_image = mmap((void *)0x140000000ull, imgsz, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (g_image == MAP_FAILED) { perror("mmap"); return 1; }
    u8 *sh = file + pe + 24 + optsz;
    for (int i = 0; i < nsec; i++, sh += 40) {
        u32 va = *(u32 *)(sh + 12), rsz = *(u32 *)(sh + 16), roff = *(u32 *)(sh + 20);
        memcpy(g_image + va, file + roff, rsz);
    }
    (void)n;
    g_log = (HANDLE)1;
    apply_patches();

    /* verify every site and run its stub */
    static u8 fake[0x200];
    int fail = 0;
    u16 tests[] = { 0, 1, 16, 17, 33, 100, 1000 };
    for (u32 k = 0; k < NSITES; k++) {
        u8 *site = g_image + g_sites[k].rva;
        if (site[0] != 0xE8) { printf("%-12s not patched (bytes %02x)\n", g_sites[k].key, site[0]); continue; }
        int32_t rel = *(int32_t *)(site + 1);
        u8 *stub = site + 5 + rel;
        if (site[5] != 0x90 || site[6] != 0x90) { printf("bad nops\n"); fail = 1; }
        printf("%-12s site %p -> stub %p :", g_sites[k].key, (void *)site, (void *)stub);
        for (u32 t = 0; t < sizeof tests / sizeof tests[0]; t++) {
            memset(fake, 0xCC, sizeof fake);         /* garbage around the WORD */
            *(u16 *)(fake + 0xB0) = tests[t];
            u32 r = ((stubfn)stub)(0, 0, (u64)fake, (u64)fake);
            printf(" %u->%u", tests[t], r);
            u32 mult = ini_mult256("Speed", "Multiplier", 640);
            if (r != ((u32)tests[t] * mult) >> 8) { fail = 1; printf("(!)"); }
        }
        printf("\n");
    }
    /* turbo: decode "mov edx,def ; lea r9d,[rdx+imm8]" and report the resulting max */
    int expect = g_maxfactor ? atoi(g_maxfactor) : 16;
    if (expect > 64) expect = 64;
    for (u32 k = 0; k < sizeof g_turbo / sizeof g_turbo[0]; k++) {
        u8 *lea = g_image + g_turbo[k].rva;
        int def = *(int32_t *)(lea - 4);
        int mx = def + (int8_t)lea[3];
        int want = expect <= 6 ? 6 : expect;
        printf("%-18s default %d, max %d (expected %d)%s\n", g_turbo[k].name, def, mx, want, mx == want ? "" : " (!)");
        if (mx != want || lea[0] != 0x44 || lea[1] != 0x8D || lea[2] != 0x4A) fail = 1;
    }
    /* --- modal-loop stubs: check the real patched call sites --- */
    for (u32 k = 0; k < sizeof g_loops / sizeof g_loops[0]; k++) {
        u8 *site = g_image + g_loops[k].rva;
        u8 *to = site + 5 + *(int32_t *)(site + 1);
        int ok = site[0] == 0xE8 && (u64)(to - g_image) != g_loops[k].target && to < g_image;
        printf("%-14s call site -> %p %s\n", g_loops[k].key, (void *)to, ok ? "(stub)" : "(!)");
        if (!ok) fail = 1;
    }
    /* --- run a stub against a fake timer with a test target --- */
    {
        static u8 *fake_game; static u8 timer[0x200];
        fake_game = calloc(1, 0x72CA50);
        *(u64 *)(fake_game + 0x72CA48) = (u64)timer;
        *(u64 *)(g_image + 0x4C3C30) = (u64)fake_game;
        u8 *mem = mmap((void *)0x13F000000ull, 0x1000, PROT_READ|PROT_WRITE|PROT_EXEC, MAP_PRIVATE|MAP_ANONYMOUS|MAP_FIXED_NOREPLACE, -1, 0);
        for (int post = 0; post < 2; post++) {
            float seen = 0;
            *(float *)(timer + 0x28) = 1.0f; *(u16 *)(timer + 0xB0) = 17; *(u16 *)(timer + 0xAE) = 16;
            /* target: copies timer+0x28 into 'seen' and returns 0x1234 */
            u8 *tgt = mem + 0x800;
            u8 code[] = { 0x48,0xB8, 0,0,0,0,0,0,0,0,   /* mov rax, &timer */
                          0x8B,0x48,0x28,               /* mov ecx,[rax+28h] */
                          0x48,0xB8, 0,0,0,0,0,0,0,0,   /* mov rax, &seen */
                          0x89,0x08,                    /* mov [rax],ecx */
                          0xBB,0x99,0x99,0,0,           /* mov ebx,9999h (clobber rbx like a callee might not) */
                          0xB8,0x34,0x12,0,0,           /* mov eax,1234h */
                          0xC3 };
            *(u64 *)(code + 2) = (u64)timer; *(u64 *)(code + 15) = (u64)&seen;
            /* rbx is callee-saved: a real callee restores it, so restore before ret */
            u8 code2[sizeof code + 1];
            memcpy(code2, code, sizeof code);
            code2[25] = 0x90; code2[26] = 0x90; code2[27] = 0x90; code2[28] = 0x90; code2[29] = 0x90;
            memcpy(tgt, code2, sizeof code);
            u8 *end = build_loop_stub(mem, g_image, tgt, f32_bits(2.5f), 640, post);
            u64 r, rbx_after;
            __asm__ volatile("mov $0x5555, %%rbx\n\tcall *%2\n\tmov %%rbx, %1" : "=a"(r), "=r"(rbx_after) : "r"(mem) : "rbx","rcx","rdx","rsi","rdi","r8","r9","r10","r11","xmm0","memory");
            float after = *(float *)(timer + 0x28);
            printf("stub post_ms=%d (%ld bytes): during %.2f, after %.2f, ret %#lx, rbx %#lx, b0 %u, ae %u\n",
                   post, (long)(end - mem), seen, after, (unsigned long)r, (unsigned long)rbx_after,
                   *(u16 *)(timer + 0xB0), *(u16 *)(timer + 0xAE));
            if (seen != 2.5f || after != 1.0f || r != 0x1234 || rbx_after != 0x5555) fail = 1;
            if (post && (*(u16 *)(timer + 0xB0) != 42 || *(u16 *)(timer + 0xAE) != 40)) fail = 1;
            if (!post && (*(u16 *)(timer + 0xB0) != 17)) fail = 1;
            if (post) { FILE *f = fopen("/tmp/loopstub.bin", "wb"); fwrite(mem, 1, end - mem, f); fclose(f); }
        }
    }
    /* --- shop name window fix: sites patched, stub handles null and non-null rcx --- */
    {
        u8 *stub = 0;
        for (u32 k = 0; k < sizeof g_shopname_sites / sizeof g_shopname_sites[0]; k++) {
            u8 *site = g_image + g_shopname_sites[k];
            u8 *to = site + 5 + *(int32_t *)(site + 1);
            if (site[0] != 0xE8 || site[5] != 0x90 || site[7] != 0x90 || (stub && to != stub)) { printf("shop fix site %u bad\n", k); fail = 1; }
            stub = to;
        }
        static float win[0x200 / 4];
        win[0x13C / 4] = 128.0f;
        float a, b; u64 rcx_out;
        __asm__ volatile("xor %%ecx,%%ecx\n\tcall *%3\n\tmovss %%xmm0,%0\n\tmov %%rcx,%2"
                         : "=m"(a), "=m"(b), "=r"(rcx_out) : "r"(stub) : "rcx","xmm0","memory","cc");
        printf("shop fix: null rcx -> alpha %.1f, rcx now %p (dummy)\n", a, (void *)rcx_out);
        if (a != 0.0f || rcx_out == 0) fail = 1;
        __asm__ volatile("mov %2,%%rcx\n\tcall *%1\n\tmovss %%xmm0,%0" : "=m"(a) : "r"(stub), "r"(win) : "rcx","xmm0","memory","cc");
        printf("shop fix: real window -> alpha %.1f\n", a);
        if (a != 128.0f) fail = 1;
    }
    /* --- ini file name: new name preferred, old name as fallback --- */
    {
        struct { int n, o; const char *want; } cases[] = { {1,0,"ZeroSpeedMod.ini"}, {1,1,"ZeroSpeedMod.ini"}, {0,1,"ZeroMenuSpeed.ini"}, {0,0,"ZeroSpeedMod.ini"} };
        for (int k = 0; k < 4; k++) {
            g_have_new = cases[k].n; g_have_old = cases[k].o;
            init_paths(0);
            int ok = strstr(g_ini, cases[k].want) != 0;
            printf("ini: new=%d old=%d -> %s %s\n", cases[k].n, cases[k].o, g_ini, ok ? "" : "(!)");
            if (!ok) fail = 1;
        }
    }
    /* --- turbo overlay hidden: decode the patched jump --- */
    {
        u8 *site = g_image + 0x25EF2F;
        long to = (long)(0x14025EF34 + *(int32_t *)(site + 1));
        printf("overlay: %02x ... jmp -> %#lx (want 0x14025f03b), nop %02x\n", site[0], to, site[5]);
        if (site[0] != 0xE9 || to != 0x14025F03B || site[5] != 0x90) fail = 1;
    }
    /* --- turbo toggle --- */
    {
        printf("parse_vk F6=%#x F12=%#x A=%#x 7=%#x 0x75=%#x bad=%d\n", parse_vk("F6"), parse_vk("f12"), parse_vk("a"), parse_vk("7"), parse_vk("0x75"), parse_vk("Esc"));
        printf("parse_pad BACK+RB=%#x l3+r3=%#x bad=%#x\n", parse_pad("BACK+RB"), parse_pad("l3 + r3"), parse_pad("BACK+ZZ"));
        if (parse_vk("F6") != 0x75 || parse_vk("f12") != 0x7B || parse_pad("BACK+RB") != 0x220 || parse_pad("BACK+ZZ") != 0) fail = 1;
        g_log = (HANDLE)1;
        setup_turbo_toggle(g_image);
        int *field = (int *)(g_image + TURBO_FIELD_RVA), *battle = (int *)(g_image + TURBO_BATTLE_RVA);
        if (g_tt_apply != 1) { printf("default apply not field\n"); fail = 1; }
        *field = 2; *battle = 4;
        tt_cycle(); printf("field-only: field %d battle %d\n", *field, *battle); if (*field != 4 || *battle != 4) fail = 1;
        tt_cycle(); printf("field-only: field %d battle %d\n", *field, *battle); if (*field != 2 || *battle != 4) fail = 1;
        g_tt_apply = 3;            /* both */
        *field = 2; *battle = 4;   /* game defaults */
        tt_cycle(); printf("cycle1 field %d battle %d\n", *field, *battle); if (*field != 4 || *battle != 4) fail = 1;
        tt_cycle(); printf("cycle2 field %d battle %d\n", *field, *battle); if (*field != 2 || *battle != 2) fail = 1;
        *field = 7; tt_cycle(); printf("unlisted 7 -> field %d\n", *field); if (*field != 2) fail = 1;
        /* controller: press BACK, then BACK+RB, hold, release RB, release all */
        u8 st[16]; u16 *btn = (u16 *)(st + 4); int f0;
        if (g_tt_pad != 0x40) { printf("default pad mask not L3\n"); fail = 1; }
        /* single button (L3): press, hold, release */
        *field = 2;
        *btn = 0x40; tt_pad(1, st); int l3a = *field, l3seen = *btn;
        *btn = 0x40; tt_pad(1, st); int l3b = *field;
        *btn = 0x00; tt_pad(1, st);
        *btn = 0x40; tt_pad(1, st); int l3c = *field;
        printf("  L3 press -> field %d (game sees %#x), hold -> %d, press again -> %d\n", l3a, l3seen, l3b, l3c);
        if (l3a != 4 || l3seen != 0 || l3b != 4 || l3c != 2) fail = 1;
        g_tt_pad = 0x220;   /* combination test */
        *field = 2; f0 = *field;
        struct { u16 in; const char *what; } seq[] = { {0x0020,"BACK"}, {0x0220,"BACK+RB"}, {0x0220,"hold"}, {0x1220,"hold+A"}, {0x0020,"release RB"}, {0x0000,"release all"}, {0x0020,"BACK again"} };
        for (unsigned i = 0; i < sizeof seq / sizeof seq[0]; i++) {
            *btn = seq[i].in; tt_pad(0, st);
            printf("  pad %-12s in %#06x -> game sees %#06x, field %d\n", seq[i].what, seq[i].in, *btn, *field);
        }
        if (*field != 4 || f0 != 2) fail = 1;
    }
    FILE *o = fopen("/tmp/stubs.bin", "wb");
    u8 *first = g_image + g_sites[0].rva; u8 *stubs = first + 5 + *(int32_t *)(first + 1);
    fwrite(stubs, 1, 32 * NSITES, o); fclose(o);
    printf(fail ? "RESULT: FAIL\n" : "RESULT: OK\n");
    return fail;
}
