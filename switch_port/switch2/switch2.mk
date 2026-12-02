# Switch 2 (kaiHEN) settings, included by switch.mk when SWITCH2=1.
#
# Differences from the Switch 1 build:
#   - libounce (libnx for Switch 2) and OunceVK (EGL/GLES over Vulkan)
#     instead of libnx and switch-mesa; the Cortex-A78C CPU flags.
#   - One NRO, no loader.  kaiHEN's RO maps every NRO at the first free
#     address from 0x8000000 (the start of the ASLR region), .bss included,
#     so the game image is already below 4 GiB.  switch2_lowmem.c puts the
#     newlib heap and the main stack in a .bss arena, which therefore is too.
#   - libounce_core: newlib's malloc, as on Switch 1, not libounce's mimalloc
#     (a 200 MiB block failed under mimalloc in the console probe).

include $(DEVKITPRO)/libounce/switch2_cpu.mk

NX_ARCH := $(SWITCH2_CPU)
NX_LIBDIR := $(DEVKITPRO)/libounce
NX_SPECS_LD := /libounce/switch.ld
NX_PORTLIBS := $(DEVKITPRO)/portlibs/switch2
NX_LIB := -lounce_core
NX_LIBNAME := libounce
NX_VERSION_SUFFIX := 2
NX_DEFINES := -D__SWITCH2__ -DPLATFORM_SWITCH2
NX_EXTRA_SRCS := $(SWITCH_PORT)/src/switch2_lowmem.c $(SWITCH_PORT)/src/switch2_gpuheap.c
# crt0 branches to main; the wrapper moves the stack into the low arena first.
NX_EXTRA_LDFLAGS := -Wl,--wrap=main

# The GPU driver's own heap (switch2_gpuheap.c).  OunceVK requires real heap
# memory (MemType_Heap) for its GPU memory, which is never below 4 GiB, so
# the driver allocates from a second allocator over hbloader's heap:
#   libouncevk-gl.a  OunceVK, its allocation calls renamed to ovk_*
#   libovkheap.a     libounce's mimalloc, every global renamed ovkheap_*,
#                    bounded by ovkheap_fake_heap_start/end
#   libEGL.a         -lEGL for this build: the two above, then as OunceVK's
# The directory comes first in the library path, so -lEGL finds these.
OVK_DIR := build/switch2-lib
OVK_OBJCOPY := $(DEVKITA64)/bin/aarch64-none-elf-objcopy
OVK_NM := $(DEVKITA64)/bin/aarch64-none-elf-nm
OVK_RENAMES := malloc calloc realloc free aligned_alloc _memalign_r heapGetTotalSize heapGetFreeSize
NX_EXTRA_LIBPATHS := -L$(OVK_DIR)
NX_EXTRA_LINK_DEPS := $(OVK_DIR)/libouncevk-gl.a $(OVK_DIR)/libovkheap.a $(OVK_DIR)/libEGL.a

$(OVK_DIR)/libouncevk-gl.a: $(NX_PORTLIBS)/lib/libouncevk-gl.a $(SWITCH_PORT)/switch2/switch2.mk
	@mkdir -p $(OVK_DIR)
	printf '%s\n' $(foreach s,$(OVK_RENAMES),'$(s) ovk_$(s)') > $(OVK_DIR)/ouncevk.syms
	"$(OVK_OBJCOPY)" --redefine-syms=$(OVK_DIR)/ouncevk.syms $< $@

$(OVK_DIR)/libovkheap.a: $(NX_LIBDIR)/lib/libounce_malloc.a $(SWITCH_PORT)/switch2/switch2.mk
	@mkdir -p $(OVK_DIR)
	{ "$(OVK_NM)" --defined-only -g $< | awk 'NF == 3 { print $$3 }' | sort -u \
		| awk '{ print $$1 " ovkheap_" $$1 }'; \
	  printf '%s\n' 'fake_heap_start ovkheap_fake_heap_start' 'fake_heap_end ovkheap_fake_heap_end'; \
	} > $(OVK_DIR)/ovkheap.syms
	"$(OVK_OBJCOPY)" --redefine-syms=$(OVK_DIR)/ovkheap.syms $< $@

$(OVK_DIR)/libEGL.a: $(SWITCH_PORT)/switch2/switch2.mk
	@mkdir -p $(OVK_DIR)
	printf '%s\n' 'INPUT(-louncevk-gl -lovkheap -lstdc++ -lm)' > $@
