/*
 * Emerald NX on Switch 2 (kaiHEN): keep the heap and the main stack below
 * 4 GiB without a loader.
 *
 * The engine stores addresses in 32-bit fields, so the image, the newlib
 * heap and the main stack must stay below 0x1_0000_0000.  On Switch 1 the
 * two-stage loader arranged that with svcMapProcessCodeMemory, which a
 * kaiHEN game process may not call.  Instead:
 *
 *   - kaiHEN's RO maps every NRO at the first free address from the start of
 *     the ASLR region (0x8000000), .bss included, so this image is low;
 *   - __libnx_initheap (weak in libounce) points newlib's heap at a .bss
 *     arena, ignoring hbloader's heap override, which is high;
 *   - main is wrapped (-Wl,--wrap=main): the wrapper switches the stack to
 *     the bottom of the same arena and then runs the real main.
 *
 * Every launch writes sdmc:/switch/emerald-nx/lowmem.log through the FS
 * service (stdio is not mounted yet) with the layout and the checks, and
 * refuses to start the game if anything is above 4 GiB.  Horizon gives no
 * crash reports under kaiHEN, so this file is the record of the layout.
 *
 * Only built with SWITCH2=1 (switch2/switch2.mk).
 */
#include <switch.h>

#include <EGL/egl.h>

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define LOW_END 0x100000000ULL
/* 1 GiB, the first 8 MiB of it the stack (the Switch 1 loader's stack size).
 * The Switch 1 heap was 248 MiB; OunceVK takes its GPU memory from malloc
 * (memalign), and Zink over Vulkan may need more than Switch 1's nouveau GL,
 * so the heap gets 1016 MiB.  The image still ends far below 4 GiB. */
#define ARENA_SIZE (1024ULL * 1024ULL * 1024ULL)
#define ARENA_STACK (8ULL * 1024ULL * 1024ULL)
#define LOWMEM_LOG "/switch/emerald-nx/lowmem.log"

static u8 sArena[ARENA_SIZE] __attribute__((aligned(0x10000), section(".bss.switch2_arena")));

extern char __start__[];
extern char __end__[];
extern char *fake_heap_start;
extern char *fake_heap_end;

int __real_main(int argc, char **argv);
int __wrap_main(int argc, char **argv);
/* switch2_run_on_stack(fn, argc, argv, stack_top): fn(argc, argv) on the
 * given stack; returns its result on the original stack. */
int switch2_run_on_stack(int (*fn)(int, char **), int argc, char **argv, void *stack_top);

__asm__(
    "    .text\n"
    "    .global switch2_run_on_stack\n"
    "    .type switch2_run_on_stack, %function\n"
    "    .balign 4\n"
    "switch2_run_on_stack:\n"
    "    stp x29, x30, [sp, #-16]!\n"
    "    mov x29, sp\n"
    "    mov x4, sp\n"
    "    and x3, x3, #~15\n"
    "    mov sp, x3\n"
    "    stp x4, x19, [sp, #-16]!\n"
    "    mov x16, x0\n"
    "    mov x0, x1\n"
    "    mov x1, x2\n"
    "    blr x16\n"
    "    ldp x4, x19, [sp], #16\n"
    "    mov sp, x4\n"
    "    ldp x29, x30, [sp], #16\n"
    "    ret\n"
    "    .size switch2_run_on_stack, . - switch2_run_on_stack\n");

void __libnx_initheap(void)
{
    fake_heap_start = (char *)sArena + ARENA_STACK;
    fake_heap_end = (char *)sArena + ARENA_SIZE;
}

/* One log per launch, written through the FS service. */
static FsFileSystem sLogFs;
static bool sLogOpen;
static s64 sLogSize;

/* fresh: start this launch's log; otherwise append to it. */
static void LogOpen(bool fresh)
{
    if (R_FAILED(fsOpenSdCardFileSystem(&sLogFs))) {
        return;
    }
    if (fresh) {
        fsFsCreateDirectory(&sLogFs, "/switch");
        fsFsCreateDirectory(&sLogFs, "/switch/emerald-nx");
        fsFsDeleteFile(&sLogFs, LOWMEM_LOG);
        sLogSize = 0;
        sLogOpen = R_SUCCEEDED(fsFsCreateFile(&sLogFs, LOWMEM_LOG, 0, 0));
    } else {
        sLogOpen = true;
    }
    if (!sLogOpen) {
        fsFsClose(&sLogFs);
    }
}

static void LogLine(const char *fmt, ...)
{
    char line[256];
    va_list ap;
    if (!sLogOpen) {
        return;
    }
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line) - 1, fmt, ap);
    va_end(ap);
    if (n < 0) {
        return;
    }
    if ((size_t)n > sizeof(line) - 2) {
        n = sizeof(line) - 2;
    }
    line[n++] = '\n';
    FsFile file;
    if (R_SUCCEEDED(fsFsOpenFile(&sLogFs, LOWMEM_LOG, FsOpenMode_Write | FsOpenMode_Append, &file))) {
        if (R_SUCCEEDED(fsFileWrite(&file, sLogSize, line, (u64)n, FsWriteOption_Flush))) {
            sLogSize += n;
        }
        fsFileClose(&file);
    }
}

static void LogClose(void)
{
    if (sLogOpen) {
        fsFsClose(&sLogFs);
        sLogOpen = false;
    }
}

static bool IsLow(const void *start, const void *end)
{
    return (uintptr_t)start < (uintptr_t)end && (uint64_t)(uintptr_t)end <= LOW_END;
}

/* switch2_gpuheap.c uses it to send a pointer back to the heap it is from. */
bool Switch2LowMem_Contains(const void *ptr)
{
    return (uintptr_t)ptr >= (uintptr_t)sArena && (uintptr_t)ptr < (uintptr_t)(sArena + ARENA_SIZE);
}

bool Switch2GpuHeap_Init(void);
void Switch2GpuHeap_Describe(u64 *base, u64 *size);
void *ovk_malloc(size_t size);
void *ovk_calloc(size_t count, size_t size);
void *ovk_realloc(void *ptr, size_t size);
void *ovk_aligned_alloc(size_t alignment, size_t size);
void ovk_free(void *ptr);
u64 ovk_heapGetTotalSize(void);
u64 ovk_heapGetFreeSize(void);

/* The driver's heap the way OunceVK uses it, before the game starts. */
static void GpuHeapSelfTest(void)
{
    LogLine("gpu heap total %llu MiB, free %llu MiB",
            (unsigned long long)(ovk_heapGetTotalSize() >> 20),
            (unsigned long long)(ovk_heapGetFreeSize() >> 20));
    void *small = ovk_malloc(64);
    void *zeroed = ovk_calloc(16, 64);
    void *aligned = ovk_aligned_alloc(0x10000, 16ULL * 1024ULL * 1024ULL);
    void *big = ovk_malloc(64ULL * 1024ULL * 1024ULL + 0x10000);
    MemoryInfo info = {0};
    u32 page_info = 0;
    if (aligned) {
        svcQueryMemory(&info, &page_info, (u64)(uintptr_t)aligned);
    }
    LogLine("gpu heap malloc %p calloc %p aligned(64K,16M) %p (type 0x%x) malloc(64M) %p",
            small, zeroed, aligned, info.type, big);
    void *grown = ovk_realloc(small, 4096);
    LogLine("gpu heap realloc %p -> %p", small, grown);
    ovk_free(grown ? grown : small);
    ovk_free(zeroed);
    ovk_free(aligned);
    ovk_free(big);
}

/* With debug.txt, have Mesa, NVK and EGL log what they do (to stderr, which
 * the game sends to emerald-nx.log). */
static bool DebugEnabled(void)
{
    FsFileSystem fs;
    FsDirEntryType type;
    bool found = false;
    if (R_SUCCEEDED(fsOpenSdCardFileSystem(&fs))) {
        found = R_SUCCEEDED(fsFsGetEntryType(&fs, "/switch/emerald-nx/debug.txt", &type)) &&
                type == FsDirEntryType_File;
        fsFsClose(&fs);
    }
    return found;
}

int __wrap_main(int argc, char **argv)
{
    LogOpen(true);
    LogLine("Emerald NX (Switch 2) low-memory start");
    LogLine("image  %p..%p", (void *)__start__, (void *)__end__);
    LogLine("arena  %p..%p (%llu MiB)", (void *)sArena, (void *)(sArena + ARENA_SIZE),
            ARENA_SIZE >> 20);
    LogLine("stack  %p..%p", (void *)sArena, (void *)(sArena + ARENA_STACK));
    LogLine("heap   %p..%p", (void *)fake_heap_start, (void *)fake_heap_end);

    const bool image_low = IsLow(__start__, __end__);
    const bool arena_low = IsLow(sArena, sArena + ARENA_SIZE);
    /* argvSetup may have taken argument storage from the heap start. */
    const bool heap_low = IsLow(fake_heap_start, fake_heap_end) &&
                          (uintptr_t)fake_heap_start >= (uintptr_t)(sArena + ARENA_STACK);
    LogLine("checks image=%s arena=%s heap=%s", image_low ? "ok" : "HIGH",
            arena_low ? "ok" : "HIGH", heap_low ? "ok" : "BAD");

    if (!image_low || !arena_low || !heap_low) {
        LogLine("refusing to start: the engine needs all of these below 4 GiB.");
        LogLine("kaiHEN may have loaded this NRO elsewhere; report this log.");
        LogClose();
        return 1;
    }

    /* The GPU driver's heap: hbloader's heap override, which is real heap
     * memory (OunceVK requires MemType_Heap for its GPU memory). */
    const bool gpu_heap = Switch2GpuHeap_Init();
    u64 gpu_base = 0, gpu_size = 0;
    Switch2GpuHeap_Describe(&gpu_base, &gpu_size);
    MemoryInfo gpu_info = {0};
    u32 page_info = 0;
    if (gpu_base) {
        svcQueryMemory(&gpu_info, &page_info, gpu_base);
    }
    LogLine("gpu    0x%llx..0x%llx (%llu MiB) type 0x%x perm %u -> %s",
            (unsigned long long)gpu_base, (unsigned long long)(gpu_base + gpu_size),
            (unsigned long long)(gpu_size >> 20), gpu_info.type, gpu_info.perm,
            gpu_heap ? "ok" : "NO HEAP OVERRIDE (start from hbmenu)");
    if (!gpu_heap) {
        LogClose();
        return 1;
    }
    GpuHeapSelfTest();

    if (DebugEnabled()) {
        setenv("NVK_DEBUG", "errors", 1);
        setenv("EGL_LOG_LEVEL", "debug", 1);
        setenv("MESA_DEBUG", "1", 1);
        setenv("MESA_LOG_LEVEL", "debug", 1);
        LogLine("debug.txt: Mesa/NVK/EGL logging on (in emerald-nx.log)");
    }
    /* eglGetDisplay is safe to call twice: the game's call returns the same
     * display.  eglInitialize is left to the game. */
    EGLDisplay display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    LogLine("eglGetDisplay -> %p (error 0x%x)", (void *)display, eglGetError());

    /* The game converts ticks with a fixed SYSCLOCK_ARM11 (3ds.h): it must be
     * the counter's real frequency, or every timing and the pacer are off. */
    const u64 tick_hz = armGetSystemTickFreq();
    LogLine("tick   %llu Hz (game assumes 31250000)%s", (unsigned long long)tick_hz,
            tick_hz == 31250000ULL ? "" : " -> MISMATCH: timing and audio speed will be wrong");

    LogLine("switching to the low stack and starting the game");
    LogClose();
    const int rc = switch2_run_on_stack(__real_main, argc, argv, sArena + ARENA_STACK);

    LogOpen(false);
    LogLine("game returned %d", rc);
    LogClose();
    return rc;
}
