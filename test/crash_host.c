#define __stdcall
#define __declspec(x)
#include "../src/crashlog.c"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static u8 fake_img[0x2000];
void *AddVectoredExceptionHandler(DWORD a, long (*h)(void *)) { (void)a; (void)h; return (void*)1; }
HANDLE CreateFileA(const char *a, DWORD b, DWORD c, void *d, DWORD e, DWORD f, HANDLE g){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g; return (HANDLE)stdout; }
BOOL WriteFile(HANDLE h, const void *b, DWORD n, DWORD *w, void *o){ (void)h;(void)o; fwrite(b,1,n,stdout); *w=n; return 1; }
BOOL CloseHandle(HANDLE h){ (void)h; return 1; }
BOOL GetModuleHandleExA(DWORD f, const char *a, HMODULE *m){ (void)f;(void)a; *m=0; return 0; }
DWORD GetModuleFileNameA(HMODULE m, char *b, DWORD n){ (void)m;(void)n; b[0]=0; return 0; }
HMODULE GetModuleHandleA(const char *a){ (void)a; return fake_img; }
void *VirtualAlloc(void *a, SIZE_T n, DWORD t, DWORD p){ (void)a;(void)t;(void)p; return calloc(1,n); }
SIZE_T VirtualQuery(const void *p, void *mbi, SIZE_T n){ (void)n; u8 *m=mbi; memset(m,0,48);
  *(u64*)(m+0)=((u64)p)&~0xFFFull; *(u64*)(m+24)=0x2000; *(u32*)(m+32)=MEM_COMMIT; *(u32*)(m+36)=4; return 48; }
int dbg(void);
int main(void){
  /* minimal PE header in fake image with a .text section */
  *(u32*)(fake_img+0x3c)=0x80; *(u16*)(fake_img+0x80+6)=1; *(u16*)(fake_img+0x80+20)=0xF0;
  u8 *sh=fake_img+0x80+24+0xF0; memcpy(sh,".text",5); *(u32*)(sh+12)=0x1000; *(u32*)(sh+8)=0x800;
  zms_crashlog_start("C:\\x\\");
  static u64 stack[4096]; stack[3]=(u64)fake_img+0x1234; stack[10]=(u64)fake_img+0x1500;
  static u8 rec[0x98], ctx[0x4d0];
  *(u32*)rec=0xC0000005; *(u32*)(rec+0x18)=2; *(u64*)(rec+0x20)=1; *(u64*)(rec+0x28)=0xdeadbeef;
  *(u64*)(ctx+0xF8)=(u64)fake_img+0x1100; *(u64*)(ctx+0x98)=(u64)stack; *(u64*)(ctx+0x78)=0x11;
  void *ep[2]={rec,ctx};
  printf("readable test=%d\n", dbg());
  handler(ep);
  *(u32*)rec=0xE06D7363; printf("c++ exception ignored: %ld\n", handler(ep));
}
int dbg(void){ u8 x[64]; return readable(x,16); }
