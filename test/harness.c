/* Host (Linux x86-64) test: map zero.exe sections, run apply_patches(), then execute the stubs. */
#define ZMS_TEST 1
#define memset zms_memset
#define memcpy zms_memcpy
#include "../src/zero_menu_speed.c"
#undef memset
#undef memcpy

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

static u8 *g_image;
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
    FILE *o = fopen("/tmp/stubs.bin", "wb");
    u8 *first = g_image + g_sites[0].rva; u8 *stubs = first + 5 + *(int32_t *)(first + 1);
    fwrite(stubs, 1, 32 * NSITES, o); fclose(o);
    printf(fail ? "RESULT: FAIL\n" : "RESULT: OK\n");
    return fail;
}
