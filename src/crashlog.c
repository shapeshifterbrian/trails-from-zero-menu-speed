/*
 * Crash logger: a vectored exception handler that appends fatal-looking exceptions
 * (access violation, illegal instruction, stack overflow, ...) to ZeroMenuSpeed_crash.log
 * with the faulting address, its module, registers and the exe return addresses found
 * on the stack. It never handles the exception: the game behaves exactly as before.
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

DLLIMPORT void * WINAPI AddVectoredExceptionHandler(DWORD, long (WINAPI *)(void *));
DLLIMPORT HANDLE WINAPI CreateFileA(const char *, DWORD, DWORD, void *, DWORD, DWORD, HANDLE);
DLLIMPORT BOOL   WINAPI WriteFile(HANDLE, const void *, DWORD, DWORD *, void *);
DLLIMPORT BOOL   WINAPI CloseHandle(HANDLE);
DLLIMPORT BOOL   WINAPI GetModuleHandleExA(DWORD, const char *, HMODULE *);
DLLIMPORT DWORD  WINAPI GetModuleFileNameA(HMODULE, char *, DWORD);
DLLIMPORT HMODULE WINAPI GetModuleHandleA(const char *);
DLLIMPORT void *  WINAPI VirtualAlloc(void *, SIZE_T, DWORD, DWORD);
DLLIMPORT SIZE_T  WINAPI VirtualQuery(const void *, void *, SIZE_T);

#define FILE_APPEND_DATA 0x0004
#define FILE_SHARE_READ 1
#define OPEN_ALWAYS 4
#define FILE_ATTRIBUTE_NORMAL 0x80
#define EXCEPTION_CONTINUE_SEARCH 0
#define MEM_COMMIT 0x1000
#define MEM_RESERVE 0x2000
#define PAGE_READWRITE 4

static char  g_cpath[640];
static char *g_buf;
static int   g_count;
static u8   *g_img;
static u64   g_text_lo, g_text_hi;

static char *ps(char *o, const char *s) { while (*s) *o++ = *s++; return o; }
static char *ph(char *o, u64 v) {
    int i; *o++ = '0'; *o++ = 'x';
    for (i = 0; i < 16; i++) *o++ = "0123456789ABCDEF"[(v >> (60 - 4 * i)) & 15];
    return o;
}

static int readable(const void *p, SIZE_T n) {
    u8 mbi[48]; /* MEMORY_BASIC_INFORMATION (x64) */
    u64 base, size; u32 state, prot;
    if (!VirtualQuery(p, mbi, sizeof mbi)) return 0;
    base = *(u64 *)(mbi + 0); size = *(u64 *)(mbi + 24);
    state = *(u32 *)(mbi + 32); prot = *(u32 *)(mbi + 36);
    if (state != MEM_COMMIT || (prot & 0x101) || !(prot & 0xEE)) return 0; /* NOACCESS/GUARD, no read */
    return (u64)p + n <= base + size;
}

static char *where(char *o, u64 a) {
    HMODULE m = 0;
    char name[300]; int i, last = 0;
    if (a >= (u64)g_img && a < g_text_hi + 0x200000) {
        o = ps(o, " (exe+"); o = ph(o, a - (u64)g_img); return ps(o, ")");
    }
    if (GetModuleHandleExA(0x4 | 0x2, (const char *)a, &m) && m) {
        name[0] = 0; GetModuleFileNameA(m, name, 260);
        for (i = 0; name[i]; i++) if (name[i] == '\\') last = i + 1;
        o = ps(o, " ("); o = ps(o, name + last); o = ps(o, "+"); o = ph(o, a - (u64)m); return ps(o, ")");
    }
    return ps(o, " (no module: Mod stub page or JIT)");
}

static long WINAPI handler(void *ep) {
    u8 *rec = *(u8 **)ep, *ctx = *((u8 **)ep + 1);
    u32 code = *(u32 *)rec;
    u64 rip, rsp, *sp;
    char *o;
    HANDLE f; DWORD w;
    int i, n;
    static const char *rn[16] = { "rax","rcx","rdx","rbx","rsp","rbp","rsi","rdi","r8","r9","r10","r11","r12","r13","r14","r15" };

    if (code != 0xC0000005 && code != 0xC000001D && code != 0xC00000FD && code != 0xC0000096 &&
        code != 0xC0000094 && code != 0xC0000409 && code != 0xC0000374 && code != 0x80000003)
        return EXCEPTION_CONTINUE_SEARCH;
    if (g_count >= 6 || !g_buf) return EXCEPTION_CONTINUE_SEARCH;
    g_count++;

    rip = *(u64 *)(ctx + 0xF8);
    rsp = *(u64 *)(ctx + 0x98);
    o = g_buf;
    o = ps(o, "=== exception "); o = ph(o, code);
    o = ps(o, "\r\nrip "); o = ph(o, rip); o = where(o, rip);
    if (code == 0xC0000005 && *(u32 *)(rec + 0x18) >= 2) {
        o = ps(o, "\r\naccess "); o = ps(o, *(u64 *)(rec + 0x20) == 0 ? "read " : *(u64 *)(rec + 0x20) == 1 ? "write " : "exec ");
        o = ph(o, *(u64 *)(rec + 0x28));
    }
    o = ps(o, "\r\n");
    for (i = 0; i < 16; i++) {
        o = ps(o, rn[i]); o = ps(o, " "); o = ph(o, *(u64 *)(ctx + 0x78 + 8 * i));
        o = ps(o, (i & 3) == 3 ? "\r\n" : "  ");
    }
    o = ps(o, "-- bytes at rip:");
    if (readable((void *)rip, 16)) for (i = 0; i < 16; i++) { o = ps(o, " "); *o++ = "0123456789ABCDEF"[((u8 *)rip)[i] >> 4]; *o++ = "0123456789ABCDEF"[((u8 *)rip)[i] & 15]; }
    o = ps(o, "\r\n-- return addresses on stack (exe rva)\r\n");
    sp = (u64 *)rsp; n = 0;
    for (i = 0; i < 2048 && n < 40; i++, sp++) {
        if (!readable(sp, 8)) break;
        if (*sp >= g_text_lo && *sp < g_text_hi) {
            o = ps(o, "  ["); o = ph(o, (u64)i * 8); o = ps(o, "] "); o = ph(o, *sp - (u64)g_img); o = ps(o, "\r\n"); n++;
        }
    }
    o = ps(o, "\r\n");
    f = CreateFileA(g_cpath, FILE_APPEND_DATA, FILE_SHARE_READ, 0, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (f != (HANDLE)(long long)-1) { WriteFile(f, g_buf, (DWORD)(o - g_buf), &w, 0); CloseHandle(f); }
    return EXCEPTION_CONTINUE_SEARCH;
}

void zms_crashlog_start(const char *dir) {
    char *p = g_cpath; const char *s = dir;
    u32 pe, i, nsec; u8 *sh;
    g_img = (u8 *)GetModuleHandleA(0);
    pe = *(u32 *)(g_img + 0x3C);
    nsec = *(u16 *)(g_img + pe + 6);
    sh = g_img + pe + 24 + *(u16 *)(g_img + pe + 20);
    for (i = 0; i < nsec; i++, sh += 40)
        if (sh[0] == '.' && sh[1] == 't' && sh[2] == 'e' && sh[3] == 'x' && sh[4] == 't') {
            g_text_lo = (u64)g_img + *(u32 *)(sh + 12);
            g_text_hi = g_text_lo + *(u32 *)(sh + 8);
        }
    while (*s) *p++ = *s++;
    s = "ZeroMenuSpeed_crash.log"; while ((*p++ = *s++));
    g_buf = VirtualAlloc(0, 0x4000, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    AddVectoredExceptionHandler(1, handler);
}
