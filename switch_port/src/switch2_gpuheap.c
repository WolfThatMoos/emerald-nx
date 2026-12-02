/*
 * Emerald NX on Switch 2: a separate heap for the GPU driver.
 *
 * OunceVK (NVK + Zink) takes its GPU memory from malloc and then requires
 * that memory to be ordinary heap memory (MemType_Heap, from svcSetHeapSize)
 * before the GPU service will map it.  The game's newlib heap is the low
 * .bss arena of switch2_lowmem.c (MemType_ModuleCodeMutable), which the
 * driver refuses, and the process heap region is always far above 4 GiB, so
 * one heap cannot serve both.
 *
 * The build therefore links copies of two libraries (switch2/switch2.mk):
 *   - libounce's mimalloc with every global symbol prefixed ovkheap_, over
 *     the heap that hbloader passes to the NRO (MemType_Heap, high);
 *   - OunceVK with its malloc/calloc/realloc/free/aligned_alloc/_memalign_r
 *     and heapGet* calls renamed to the ovk_ functions below.
 * The game, libc and libstdc++ keep newlib's malloc in the low arena.  The
 * driver keeps no addresses in 32-bit fields, so its memory may be high.
 *
 * The driver can also free memory that libc allocated for it (strdup,
 * strndup, asprintf, vasprintf, realpath allocate through newlib), so
 * ovk_free and ovk_realloc route a pointer by the heap it is in.
 *
 * Only built with SWITCH2=1.
 */
#include <switch.h>

#include <errno.h>
#include <malloc.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/* The renamed mimalloc (libovkheap.a). */
void *ovkheap_malloc(size_t size);
void *ovkheap_calloc(size_t count, size_t size);
void *ovkheap_realloc(void *ptr, size_t size);
void ovkheap_free(void *ptr);
void *ovkheap_aligned_alloc(size_t alignment, size_t size);
void *ovkheap_memalign(size_t alignment, size_t size);
void ovkheap__mallocInitialize(void);
u64 ovkheap_heapGetTotalSize(void);
u64 ovkheap_heapGetFreeSize(void);
/* The renamed mimalloc's heap bounds, in place of newlib's fake_heap_*. */
char *ovkheap_fake_heap_start;
char *ovkheap_fake_heap_end;

/* switch2_lowmem.c: the low arena that newlib's heap is in. */
bool Switch2LowMem_Contains(const void *ptr);

static bool sReady;
static u64 sBase;
static u64 sSize;

bool Switch2GpuHeap_Init(void)
{
    if (sReady) {
        return true;
    }
    if (!envHasHeapOverride()) {
        return false;
    }
    sBase = (u64)(uintptr_t)envGetHeapOverrideAddr();
    sSize = envGetHeapOverrideSize();
    if (!sBase || sSize < 64ULL * 1024ULL * 1024ULL) {
        return false;
    }
    ovkheap_fake_heap_start = (char *)(uintptr_t)sBase;
    ovkheap_fake_heap_end = (char *)(uintptr_t)(sBase + sSize);
    ovkheap__mallocInitialize();
    sReady = true;
    return true;
}

/* mimalloc initialises its process state in a constructor of priority 101
 * (prim.c, mi_process_attach).  libounce gives it its heap before any
 * constructor, in __libnx_init; done later, from main, every allocation of
 * the copy failed (console run 3).  Priority 100 runs just before it, after
 * __libnx_init has set up the environment (hbloader's heap override), the
 * main thread and argv. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wprio-ctor-dtor"
__attribute__((constructor(100))) static void Switch2GpuHeap_EarlyInit(void)
{
    Switch2GpuHeap_Init();
}
#pragma GCC diagnostic pop

void Switch2GpuHeap_Describe(u64 *base, u64 *size)
{
    *base = sBase;
    *size = sSize;
}

/* Before Init (it runs before the game starts, so this is only a guard), and
 * for memory that came from newlib, use newlib. */
static bool FromLow(const void *ptr)
{
    return !sReady || Switch2LowMem_Contains(ptr);
}

void *ovk_malloc(size_t size)
{
    return sReady ? ovkheap_malloc(size) : malloc(size);
}

void *ovk_calloc(size_t count, size_t size)
{
    return sReady ? ovkheap_calloc(count, size) : calloc(count, size);
}

void *ovk_aligned_alloc(size_t alignment, size_t size)
{
    return sReady ? ovkheap_aligned_alloc(alignment, size) : memalign(alignment, size);
}

void *ovk__memalign_r(struct _reent *r, size_t alignment, size_t size)
{
    if (!sReady) {
        return _memalign_r(r, alignment, size);
    }
    void *ptr = ovkheap_memalign(alignment, size);
    if (!ptr && r) {
        r->_errno = ENOMEM;
    }
    return ptr;
}

void ovk_free(void *ptr)
{
    if (!ptr) {
        return;
    }
    if (FromLow(ptr)) {
        free(ptr);
    } else {
        ovkheap_free(ptr);
    }
}

void *ovk_realloc(void *ptr, size_t size)
{
    if (!ptr) {
        return ovk_malloc(size);
    }
    if (FromLow(ptr)) {
        return realloc(ptr, size);
    }
    return ovkheap_realloc(ptr, size);
}

u64 ovk_heapGetTotalSize(void)
{
    return sReady ? ovkheap_heapGetTotalSize() : 0;
}

u64 ovk_heapGetFreeSize(void)
{
    return sReady ? ovkheap_heapGetFreeSize() : 0;
}
