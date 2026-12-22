/* strays.c — functions that only ever pass by address, in the middle of what the listing takes for another function: neither the decompiler nor the
 * emitter knows them. Found by the standalone (docs/standalone.md) and tools/standalone/prove_no_retail_code.py, which looks for more. */
#include "../p3rt.h"

PORT_MANUAL(0x64b5ac)   /* stl_lockit_exit */
PORT_MANUAL(0x5114658)  /* archiver_thread_state_create */

#define AT(T, va) (*(__typeof__(T) *)(va))

/* atexit of std::_Lockit (0x64b52e): the lock that all of the C++ library shares goes; 0x6f08b8 = 2 while it exists */
void stl_lockit_exit(void)
{
    if (AT(int32_t (STDCALL *)(int32_t *, int32_t), 0x66a2cc)((int32_t *)0x6f08b8, 3) == 2) AT(void (STDCALL *)(void *), 0x66a1a8)((void *)0x6f08a0);
}

/* MFC in Archiver.dll: `new` of a thread's state, handed to CThreadLocalObject::GetData (0x5114641) */
void *archiver_thread_state_create(void)
{
    void *p = ((void *(STDCALL *)(uint32_t))0x5113f45)(60);
    return p ? ((void *(THISCALL *)(void *))0x5114512)(p) : 0;
}
