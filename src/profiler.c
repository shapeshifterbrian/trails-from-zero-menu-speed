/*
 * Sampling profiler for investigating which game code runs on a given screen.
 *
 * A background thread suspends the game's main thread about every millisecond,
 * reads RIP/RSP, and records RIP plus every return address found on the stack
 * (values inside the exe's code that follow a CALL instruction). F5/F6/F7 start and
 * stop labelled recordings, written to ZeroMenuSpeed_profile.log.
 *
 * While the main thread is suspended the sampler only reads memory and does
 * arithmetic: no heap, no file I/O, no locks, so it cannot deadlock the game.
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

#define WINAPI __stdcall
#define DLLIMPORT __declspec(dllimport)

DLLIMPORT HANDLE WINAPI CreateThread(void *, SIZE_T, DWORD (WINAPI *)(void *), void *, DWORD, DWORD *);
DLLIMPORT DWORD  WINAPI SuspendThread(HANDLE);
DLLIMPORT DWORD  WINAPI ResumeThread(HANDLE);
DLLIMPORT BOOL   WINAPI GetThreadContext(HANDLE, void *);
DLLIMPORT BOOL   WINAPI DuplicateHandle(HANDLE, HANDLE, HANDLE, HANDLE *, DWORD, BOOL, DWORD);
DLLIMPORT HANDLE WINAPI GetCurrentThread(void);
DLLIMPORT HANDLE WINAPI GetCurrentProcess(void);
DLLIMPORT void   WINAPI Sleep(DWORD);
DLLIMPORT DWORD  WINAPI GetTickCount(void);
DLLIMPORT void * WINAPI VirtualAlloc(void *, SIZE_T, DWORD, DWORD);
DLLIMPORT HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
DLLIMPORT BOOL   WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
DLLIMPORT BOOL   WINAPI CloseHandle(HANDLE);
DLLIMPORT short  WINAPI GetAsyncKeyState(int);

#define THREAD_SUSPEND_RESUME 0x0002
#define THREAD_GET_CONTEXT    0x0008
#define THREAD_QUERY_INFORMATION 0x0040
#define CONTEXT_CONTROL_AMD64 0x00100001
#define MEM_COMMIT  0x1000
#define MEM_RESERVE 0x2000
#define PAGE_READWRITE 0x04
#define FILE_APPEND_DATA 0x0004
#define FILE_SHARE_READ 1
#define OPEN_ALWAYS 4
#define FILE_ATTRIBUTE_NORMAL 0x80
#define VK_F5 0x74
#define VK_F6 0x75
#define VK_F7 0x76

#define RET_BITS 16
#define RIP_BITS 15
#define MAX_STACK_QWORDS 4096

typedef struct { u32 rva; u32 count; } Slot;

static HANDLE g_main;
static u64    g_stack_base;   /* highest address of the main thread's stack */
static u8    *g_img;
static u64    g_text_lo, g_text_hi;
static Slot  *g_ret, *g_rip;
static u8    *g_ctx;          /* CONTEXT, 16-byte aligned */
static char   g_path[640];
static u32    g_samples, g_segment;
static DWORD  g_seg_start;
static int    g_label = -1;   /* -1 = not recording */
static u32    g_paused;       /* samples where the game sat in its inactive-window wait loop */
static char  *g_out;          /* text buffer for one report */

extern void *memset(void *, int, SIZE_T);

static void slot_add(Slot *t, u32 bits, u32 rva) {
    u32 mask = (1u << bits) - 1, h = (rva * 2654435761u) >> (32 - bits);
    u32 n;
    for (n = 0; n <= mask; n++, h = (h + 1) & mask) {
        if (t[h].rva == rva) { t[h].count++; return; }
        if (t[h].rva == 0) { t[h].rva = rva; t[h].count = 1; return; }
    }
}

static int is_after_call(const u8 *r) {
    /* r = return address; check the bytes just before it for a CALL encoding */
    if (r[-5] == 0xE8) return 1;                                    /* call rel32 */
    if (r[-6] == 0xFF && (r[-5] & 0x38) == 0x10) return 1;           /* call [rip+d32] / [reg+d32] */
    if (r[-2] == 0xFF && (r[-1] & 0xF8) == 0xD0) return 1;           /* call reg */
    if (r[-3] == 0x41 && r[-2] == 0xFF && (r[-1] & 0xF8) == 0xD0) return 1; /* call r8-r15 */
    if (r[-3] == 0xFF && (r[-2] & 0xF8) == 0x50) return 1;           /* call [reg+d8] */
    if (r[-4] == 0x41 && r[-3] == 0xFF && (r[-2] & 0xF8) == 0x50) return 1;
    if (r[-3] == 0xFF && (r[-2] & 0xF8) == 0x10) return 1;           /* call [reg] (+sib) */
    if (r[-7] == 0x41 && r[-6] == 0xFF && (r[-5] & 0x38) == 0x10) return 1;
    return 0;
}

static void sample(void) {
    u64 rip, rsp, *sp, *end;
    u32 n = 0;
    if (SuspendThread(g_main) == (DWORD)-1) return;
    *(DWORD *)(g_ctx + 0x30) = CONTEXT_CONTROL_AMD64;
    if (GetThreadContext(g_main, g_ctx)) {
        rip = *(u64 *)(g_ctx + 0xF8);
        rsp = *(u64 *)(g_ctx + 0x98);
        if (rip >= g_text_lo && rip < g_text_hi) slot_add(g_rip, RIP_BITS, (u32)(rip - (u64)g_img));
        else slot_add(g_rip, RIP_BITS, 1); /* outside the exe (system DLLs, driver) */
        if (rsp && rsp < g_stack_base && !(rsp & 7)) {
            sp = (u64 *)rsp;
            end = (u64 *)g_stack_base;
            for (; sp < end && n < MAX_STACK_QWORDS; sp++, n++) {
                u64 v = *sp;
                if (v >= g_text_lo + 8 && v < g_text_hi && is_after_call((const u8 *)v)) {
                    u32 rva = (u32)(v - (u64)g_img);
                    if (rva == 0x5AA2B) g_paused++;
                    slot_add(g_ret, RET_BITS, rva);
                }
            }
        }
        g_samples++;
    }
    ResumeThread(g_main);
}

/* ---------- report ---------- */
static char *put_s(char *o, const char *s) { while (*s) *o++ = *s++; return o; }
static char *put_hex(char *o, u32 v) {
    int i; *o++ = '0'; *o++ = 'x';
    for (i = 0; i < 8; i++) *o++ = "0123456789ABCDEF"[(v >> (28 - 4 * i)) & 15];
    return o;
}
static char *put_dec(char *o, u32 v) {
    char b[12]; int i = 11; b[i] = 0;
    do { b[--i] = (char)('0' + v % 10); v /= 10; } while (v);
    return put_s(o, b + i);
}

static char *dump_top(char *o, Slot *t, u32 bits, u32 topn, const char *title) {
    u32 size = 1u << bits, k, i, last = 0xFFFFFFFF, lastrva = 0;
    o = put_s(o, title);
    for (k = 0; k < topn; k++) {
        /* next largest (count, rva) strictly below the previous one */
        u32 bc = 0, br = 0;
        for (i = 0; i < size; i++) {
            u32 c = t[i].count, r = t[i].rva;
            if (!r) continue;
            if (c > last || (c == last && r >= lastrva)) continue;
            if (c > bc || (c == bc && r > br)) { bc = c; br = r; }
        }
        if (!bc) break;
        o = put_s(o, "  "); o = put_hex(o, br); o = put_s(o, " ");
        o = put_dec(o, bc); o = put_s(o, "\r\n");
        last = bc; lastrva = br;
    }
    return o;
}

static void report(void) {
    HANDLE f;
    DWORD w;
    char *o = g_out;
    DWORD now = GetTickCount();
    static const char *names[3] = { "notebook (F5)", "poker (F6)", "idle field (F7)" };
    o = put_s(o, "=== segment "); o = put_dec(o, g_segment);
    o = put_s(o, "  label "); o = put_s(o, names[g_label]);
    o = put_s(o, "  paused_samples "); o = put_dec(o, g_paused);
    o = put_s(o, "  duration_ms "); o = put_dec(o, now - g_seg_start);
    o = put_s(o, "  samples "); o = put_dec(o, g_samples);
    o = put_s(o, "  (rva relative to image base 0x140000000)\r\n");
    o = dump_top(o, g_ret, RET_BITS, 400, "-- return addresses on stack (rva count)\r\n");
    o = dump_top(o, g_rip, RIP_BITS, 120, "-- instruction pointer (rva count; 0x00000001 = outside exe)\r\n");
    o = put_s(o, "\r\n");
    f = CreateFileA(g_path, FILE_APPEND_DATA, FILE_SHARE_READ, 0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f != (HANDLE)(long long)-1) { WriteFile(f, g_out, (DWORD)(o - g_out), &w, 0); CloseHandle(f); }
}

static void reset(void) {
    memset(g_ret, 0, sizeof(Slot) << RET_BITS);
    memset(g_rip, 0, sizeof(Slot) << RIP_BITS);
    g_samples = 0;
    g_paused = 0;
    g_segment++;
    g_seg_start = GetTickCount();
}

/* F5 / F6 / F7: first press starts a labelled recording, second press of the same key
 * writes it to the log. Pressing another key while recording discards and restarts. */
static DWORD WINAPI sampler(void *arg) {
    static const int keys[3] = { VK_F5, VK_F6, VK_F7 };
    int was_down[3] = { 0, 0, 0 }, k;
    (void)arg;
    Sleep(3000); /* let the game finish starting up */
    for (;;) {
        for (k = 0; k < 3; k++) {
            int down = (GetAsyncKeyState(keys[k]) & 0x8000) != 0;
            if (down && !was_down[k]) {
                if (g_label == k) { report(); g_label = -1; }
                else { reset(); g_label = k; }
            }
            was_down[k] = down;
        }
        if (g_label >= 0) sample();
        Sleep(1);
    }
}

/* Called from DllMain on the main thread. */
void zms_profiler_start(const char *dir) {
    u8 *img = (u8 *)0;
    u32 pe, i, nsec;
    u8 *sh;
    char *p;
    const char *s;

    extern HMODULE WINAPI GetModuleHandleA(const char *);
    img = (u8 *)GetModuleHandleA(0);
    g_img = img;
    pe = *(u32 *)(img + 0x3C);
    nsec = *(u16 *)(img + pe + 6);
    sh = img + pe + 24 + *(u16 *)(img + pe + 20);
    for (i = 0; i < nsec; i++, sh += 40) {
        if (sh[0] == '.' && sh[1] == 't' && sh[2] == 'e' && sh[3] == 'x' && sh[4] == 't') {
            g_text_lo = (u64)img + *(u32 *)(sh + 12);
            g_text_hi = g_text_lo + *(u32 *)(sh + 8);
        }
    }
    if (!g_text_lo) return;

    /* main thread: this function runs on it during DLL load */
    if (!DuplicateHandle(GetCurrentProcess(), GetCurrentThread(), GetCurrentProcess(), &g_main,
                         THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, 0, 0))
        return;
    { u64 v; __asm__ volatile("movq %%gs:0x08, %0" : "=r"(v)); g_stack_base = v; } /* NT_TIB.StackBase */

    g_ret = VirtualAlloc(0, sizeof(Slot) << RET_BITS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    g_rip = VirtualAlloc(0, sizeof(Slot) << RIP_BITS, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    g_ctx = VirtualAlloc(0, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    g_out = VirtualAlloc(0, 0x10000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!g_ret || !g_rip || !g_ctx || !g_out) return;

    p = g_path; s = dir; while (*s) *p++ = *s++;
    s = "ZeroMenuSpeed_profile.log"; while ((*p++ = *s++));

    CreateThread(0, 0, sampler, 0, 0, 0);
}
