#define __stdcall
#define __declspec(x)
#define memset memset_
#include "../src/profiler.c"
#undef memset
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
void *memset_(void *d,int c,SIZE_T n){ return memset(d,c,n); }
void *VirtualAlloc(void *a, SIZE_T n, DWORD t, DWORD p){ (void)a;(void)t;(void)p; return calloc(1,n); }
HANDLE CreateFileA(const char *a, DWORD b, DWORD c, void *d, DWORD e, DWORD f, HANDLE g){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g; return (HANDLE)stdout; }
BOOL WriteFile(HANDLE h, const void *b, DWORD n, DWORD *w, void *o){ (void)h;(void)o; fwrite(b,1,n,stdout); *w=n; return 1; }
BOOL CloseHandle(HANDLE h){ (void)h; return 1; }
DWORD GetTickCount(void){ return 1234; }
int main(void){
  g_ret=VirtualAlloc(0,sizeof(Slot)<<RET_BITS,0,0); g_rip=VirtualAlloc(0,sizeof(Slot)<<RIP_BITS,0,0); g_out=VirtualAlloc(0,0x10000,0,0);
  srand(1);
  for(int i=0;i<50000;i++) slot_add(g_ret,RET_BITS,0x1000+(rand()%300)*0x10);
  for(int i=0;i<900;i++) slot_add(g_ret,RET_BITS,0x29b0b0);
  for(int i=0;i<300;i++) slot_add(g_rip,RIP_BITS,0x284681);
  slot_add(g_rip,RIP_BITS,1);
  g_samples=1000; g_segment=1; g_label=1; g_paused=7;
  report();
  unsigned char code[16]={0x90,0x90,0xE8,1,2,3,4, 0xFF,0x50,0x18, 0x41,0xFF,0xD0, 0x90};
  printf("after rel32:%d  after [rax+18]:%d  after call r8:%d  nop:%d\n",
     is_after_call(code+7), is_after_call(code+10), is_after_call(code+13), is_after_call(code+3));
}
HMODULE GetModuleHandleA(const char *a){ (void)a; return 0; }
HANDLE GetCurrentProcess(void){ return 0; }
HANDLE GetCurrentThread(void){ return 0; }
BOOL DuplicateHandle(HANDLE a,HANDLE b,HANDLE c,HANDLE *d,DWORD e,BOOL f,DWORD g){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f;(void)g; return 0; }
HANDLE CreateThread(void *a,SIZE_T b,DWORD (*c)(void *),void *d,DWORD e,DWORD *f){ (void)a;(void)b;(void)c;(void)d;(void)e;(void)f; return 0; }
void Sleep(DWORD a){ (void)a; }
DWORD SuspendThread(HANDLE a){ (void)a; return 0; }
DWORD ResumeThread(HANDLE a){ (void)a; return 0; }
BOOL GetThreadContext(HANDLE a, void *b){ (void)a;(void)b; return 0; }
short GetAsyncKeyState(int a){ (void)a; return 0; }
