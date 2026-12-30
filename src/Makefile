# w16 - Win16 compatibility layer for ELKS
#
#   make TOPDIR=/path/to/elks MWDIR=/path/to/microwindows      native ELKS NE (ia16-elf-gcc, medium model, 8086)
#   make host                                                  host test build of the NE loader (gcc, ASan/UBSan)
#
# TOPDIR is a built ELKS 0.9.2 tree (cross/bin on PATH); MWDIR is the patched Microwindows tree whose
# src/lib/libnano-X-medium.a was built with the matching Nano-X helper.
# The target kernel needs CONFIG_EXEC_OS2=y and CONFIG_EXEC_MMODEL=y.

.DEFAULT_GOAL := all

CC      = ia16-elf-gcc
# Medium-model functions are far; the native NE build uses three code groups
# and a shared read-only bank. Keep this separate from Nano-X's small-model library.
NANOX_LIB ?= $(MWDIR)/src/lib/libnano-X-medium.a
CFLAGS  = -mcmodel=medium -melks-libc -march=i8086 -mtune=i8086 -Os -mregparmcall -Wall -Wno-unused-function \
          -I$(TOPDIR)/include -I$(TOPDIR)/libc/include -I$(TOPDIR)/elks/include \
          -I$(MWDIR)/src/include -DELKS=1 -DW16_COMPACT_LOG -DMWCONFIG_FILE='"mwconfig.elks"'
OBJS    = shell.o legacy.o main.o ne.o api.o mem.o kernel.o localheap.o files.o filelist.o palette.o global.o session.o int21.o int21-route.o taskimage.o taskimage-asm.o launch.o icon.o drag.o clipboard.o caret.o user.o winproc.o ownerbutton.o editmulti.o resource.o scrollbar.o menu.o cursor.o pointer.o gdi.o clip.o mapping.o polygon.o oval.o bitmap.o bitmap_assets.o rasterfont.o dib.o rect.o registered.o textlayout.o linedda.o enumobj.o enumfont.o fontquery.o keyscan.o windowenum.o justify.o metafile.o metacore.o metarec.o metaenum.o displayic.o ansistr.o dlgtmpl.o statictext.o profile.o thunk.o


W16_SFX_BROKER ?= 0
ifneq ($(filter $(W16_SFX_BROKER),0 1),$(W16_SFX_BROKER))
$(error W16_SFX_BROKER must be 0 or 1)
endif
CFLAGS += -DW16_SFX_BROKER=$(W16_SFX_BROKER)
ifeq ($(W16_SFX_BROKER),1)
OBJS += soundext.o
endif
$(OBJS) $(addprefix .ro/,$(OBJS)): .rm-sfx
.PHONY: force-sfx
.rm-sfx: force-sfx
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_SFX_BROKER)"; then printf "%s\n" "$(W16_SFX_BROKER)" > $@.tmp && mv $@.tmp $@; fi

# General-purpose fixed profiles: full (default, existing API surface) or
# small (ordinary application API subset and lazy bitmap descriptors).
# Unlike tools/w16compact.py, this does not inspect or patch any guest.
W16_PROFILE ?= full
ifeq ($(W16_PROFILE),small)
W16_SMALL := 1
CFLAGS += -fdata-sections -DW16_LAZY_BITMAPS
# No recording/enum entrypoints and no GDI recording hook in SMALL.
OBJS := $(filter-out metafile.o metacore.o metarec.o metaenum.o linedda.o,$(OBJS))
else ifeq ($(W16_PROFILE),lean)
# Full API catalog with lazy descriptors and more metafile cold entries.
W16_SMALL := 0
CFLAGS += -DW16_LEAN=1 -DW16_LAZY_BITMAPS
else ifeq ($(W16_PROFILE),full)
W16_SMALL := 0
else
$(error W16_PROFILE must be full, lean or small)
endif
CFLAGS += -DW16_SMALL=$(W16_SMALL)

# Keep USER/menu helpers out of line within the native code-group limits.
user.o menu.o: CFLAGS += -fno-inline

# Optional real-mode native cold-handler overlay; ordinary image is unchanged.
W16_NATIVE_OVL ?= 0
ifeq ($(W16_SFX_BROKER),1)
ifneq ($(W16_NATIVE_OVL),4)
$(error Opt-in W16_SFX_BROKER=1 requires W16_NATIVE_OVL=4)
endif
endif
ifeq ($(W16_PROFILE),lean)
ifneq ($(W16_NATIVE_OVL),4)
$(error W16_PROFILE=lean requires W16_NATIVE_OVL=4)
endif
endif
ifeq ($(W16_PROFILE):$(W16_NATIVE_OVL),small:1)
$(error W16_NATIVE_OVL=1 only supports the full metafile playback profile; use 0, 2, 3 or 4 for small)
endif
CFLAGS += -DW16_NATIVE_OVL=$(W16_NATIVE_OVL)
ifneq ($(filter 1 2,$(W16_NATIVE_OVL)),)
OBJS += nativeovl.o
endif
ifneq ($(filter 3 4,$(W16_NATIVE_OVL)),)
OBJS += nativeovl_multi.o
endif
$(OBJS) $(addprefix .ro/,$(OBJS)): .rm-profile
.PHONY: force-rm-profile
.rm-profile: force-rm-profile
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PROFILE)"; then \
	  printf '%s\n' '$(W16_PROFILE)' > $@.tmp && mv $@.tmp $@; fi

$(OBJS) $(addprefix .ro/,$(OBJS)): .rm-nativeovl
nativeovl.o .ro/nativeovl.o: nativeovl-entries.h nativeovl-dialog-entries.h
nativeovl_multi.o .ro/nativeovl_multi.o: nativeovl-entries.h nativeovl-dialog-entries.h nativeovl-asset-entries.h nativeovl-doc-entries.h nativeovl-edit-entries.h
.PHONY: force-nativeovl
.rm-nativeovl: force-nativeovl
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_NATIVE_OVL)"; then \
	  printf '%s\n' '$(W16_NATIVE_OVL)' > $@.tmp && mv $@.tmp $@; fi

# Opt in on the stock real-mode build. Keep default native code size unchanged.
W16_RM_RLE4 ?= 0
bitmap.o dib.o .ro/bitmap.o .ro/dib.o: CFLAGS += -DW16_RM_RLE4=$(W16_RM_RLE4)
bitmap.o dib.o .ro/bitmap.o .ro/dib.o: dib.h .rm-rle4
.PHONY: force-rm-rle4
.rm-rle4: force-rm-rle4
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_RM_RLE4)"; then \
	  printf '%s\n' '$(W16_RM_RLE4)' > $@.tmp && mv $@.tmp $@; fi

# Optional compact backing for small raw NE bitmap resources.
W16_RM_RESOURCE_BITMAPS ?= 0
ASSET_OBJS := bitmap.o bitmap_assets.o
$(ASSET_OBJS) $(addprefix .ro/,$(ASSET_OBJS)): CFLAGS += -DW16_RM_RESOURCE_BITMAPS=$(W16_RM_RESOURCE_BITMAPS)
$(ASSET_OBJS) $(addprefix .ro/,$(ASSET_OBJS)): bitmap-storage.h .rm-resource
.PHONY: force-rm-resource
.rm-resource: force-rm-resource
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_RM_RESOURCE_BITMAPS)"; then \
	  printf '%s\n' '$(W16_RM_RESOURCE_BITMAPS)' > $@.tmp && mv $@.tmp $@; fi

# Optional immutable export snapshot after all internal entry fixups finish.
W16_COMPACT_EXPORTS ?= 0
CFLAGS += -DW16_COMPACT_EXPORTS=$(W16_COMPACT_EXPORTS)
$(OBJS) $(addprefix .ro/,$(OBJS)): .rm-exports
.PHONY: force-rm-exports
.rm-exports: force-rm-exports
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_COMPACT_EXPORTS)"; then \
	  printf '%s\n' '$(W16_COMPACT_EXPORTS)' > $@.tmp && mv $@.tmp $@; fi

# Optional RM entry indirection. Every NE segment still stays resident.
W16_STABLE_ENTRIES ?= 0
CFLAGS += -DW16_STABLE_ENTRIES=$(W16_STABLE_ENTRIES)
$(OBJS) $(addprefix .ro/,$(OBJS)): .rm-entry
.PHONY: force-rm-entry
.rm-entry: force-rm-entry
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_STABLE_ENTRIES)"; then \
	  printf '%s\n' '$(W16_STABLE_ENTRIES)' > $@.tmp && mv $@.tmp $@; fi

# The matching Nano-X server and client must be built with NANOX_REGIONS=1.
W16_RM_CLIP ?= 0
CFLAGS += -DW16_RM_CLIP=$(W16_RM_CLIP)
$(OBJS) $(addprefix .ro/,$(OBJS)): .rm-clip
.PHONY: force-rm-clip
.rm-clip: force-rm-clip
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_RM_CLIP)"; then \
	  printf '%s\n' '$(W16_RM_CLIP)' > $@.tmp && mv $@.tmp $@; fi

# Opt in for WEP programs with many simultaneous child and modal windows.
W16_RM_LARGE_WINDOWS ?= 0
CFLAGS += -DW16_RM_LARGE_WINDOWS=$(W16_RM_LARGE_WINDOWS)
$(OBJS) $(addprefix .ro/,$(OBJS)): .rm-windows
.PHONY: force-rm-windows
.rm-windows: force-rm-windows
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_RM_LARGE_WINDOWS)"; then \
	  printf '%s\n' '$(W16_RM_LARGE_WINDOWS)' > $@.tmp && mv $@.tmp $@; fi

# Pattern snapshot slots: 0 uses four, the WEP opt-in 1 uses eight.
# Larger apps can opt in to an explicit count (e.g. 17 for Cube dithering).
W16_RM_PATTERN_BRUSH ?= 0
gdi.o bitmap.o .ro/gdi.o .ro/bitmap.o: CFLAGS += -DW16_RM_PATTERN_BRUSH=$(W16_RM_PATTERN_BRUSH)
gdi.o bitmap.o .ro/gdi.o .ro/bitmap.o: .rm-pattern
.PHONY: force-rm-pattern
.rm-pattern: force-rm-pattern
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_RM_PATTERN_BRUSH)"; then \
	  printf '%s\n' '$(W16_RM_PATTERN_BRUSH)' > $@.tmp && mv $@.tmp $@; fi

all: w16

# Keep the installed name stable. The historical two-group a.out runtime no
# longer fits and is not a supported build target.
w16: check-native-kernel w16-ro.ne
	cp w16-ro.ne $@

check-native-kernel:
	@test -f "$(TOPDIR)/.config" || { echo 'Set TOPDIR to a configured, built ELKS tree' >&2; exit 1; }
	@grep -q '^CONFIG_EXEC_OS2=y$$' "$(TOPDIR)/.config" && \
	 grep -q '^CONFIG_EXEC_MMODEL=y$$' "$(TOPDIR)/.config" || \
	 { echo 'The native w16 NE executable requires CONFIG_EXEC_OS2=y and CONFIG_EXEC_MMODEL=y' >&2; exit 1; }

w16-medium.ld: ../scripts/w16-link-layout.sh
	sh $< "$(CC)" > $@.tmp
	mv $@.tmp $@

kernel.o .ro/kernel.o: keynames.h

%.o: %.c w16.h wapi.h
	$(CC) $(CFLAGS) -c -o $@ $<

gdi.o bitmap.o polygon.o oval.o: polygon.h

api.o: api-slots.h
metafile.o metacore.o metarec.o metaenum.o .ro/metafile.o .ro/metacore.o .ro/metarec.o .ro/metaenum.o: metafile-int.h

main.o int21.o: int21.h

main.o kernel.o user.o launch.o: launch.h
launch.o: taskimage.h int21.h

int21-route.o: int21-route.S int21.h
	$(CC) $(CFLAGS) -c -o $@ $<

taskimage.o: taskimage.h int21.h

taskimage-asm.o: taskimage.S taskimage.h
	$(CC) $(CFLAGS) -c -o $@ $<

thunk.o: thunk.S api-slots.h int21.h
	$(CC) $(CFLAGS) -c -o $@ $<

HOSTCC     = gcc
# Avoid ASan shadow-map collisions on Linux hosts with a large randomized address range.
HOSTCFLAGS = -DW16_HOST -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers -fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie

host: w16host

w16host: main.c ne.c api.c mem.c dlgtmpl.c profile.c w16.h wapi.h .rm-entry .rm-profile .rm-sfx
	$(HOSTCC) $(HOSTCFLAGS) -DW16_SMALL=$(W16_SMALL) -DW16_STABLE_ENTRIES=$(W16_STABLE_ENTRIES) -DW16_SFX_BROKER=$(W16_SFX_BROKER) -o $@ main.c ne.c api.c mem.c dlgtmpl.c profile.c

clean:
	rm -f *.o w16 w16host w16-medium.ld w16-medium.ld.tmp rasterfont-data.h rasterfont-data.h.tmp w16-ne.ld w16-ne.ld.tmp w16-ne.elf w16.ne w16-ro.elf w16-ro.ne
	rm -rf .ro .rm-rle4 .rm-rle4.tmp .rm-clip .rm-clip.tmp .rm-pattern .rm-pattern.tmp .rm-resource .rm-resource.tmp .rm-exports .rm-exports.tmp .rm-entry .rm-entry.tmp .rm-nativeovl .rm-nativeovl.tmp .rm-profile .rm-profile.tmp .rm-sfx .rm-sfx.tmp

.PHONY: all w16 check-native-kernel host clean

# Preserve every original font pixel while avoiding wasteful near-data padding.
rasterfont.o: rasterfont-data.h
rasterfont-data.h: $(MWDIR)/src/fonts/compiled/winFreeSansSerif11x13.c ../scripts/pack-rasterfont.py
	python3 ../scripts/pack-rasterfont.py $< > $@.tmp
	mv $@.tmp $@

# Native NE layout, derived from the IA16 medium-model linker layout.
w16-ne.ld: w16-medium.ld ../scripts/w16-ne-layout.py nativeovl-entries.h nativeovl-dialog-entries.h nativeovl-asset-entries.h .rm-nativeovl
	python3 ../scripts/w16-ne-layout.py $< $(W16_NATIVE_OVL) > $@.tmp
	mv $@.tmp $@

# Small native two-task routing check. This is not a Win16 app or WinExec.
.PHONY: int21route-probe
int21route-probe: int21.o int21-route.o thunk.o mem.o w16-ne.ld
	mkdir -p ../build/int21route
	$(CC) $(CFLAGS) -I. -c ../tests/elks/int21route.c -o ../build/int21route/probe.o
	$(CC) $(CFLAGS) -I. -c ../tests/elks/int21route.S -o ../build/int21route/probe-asm.o
	$(CC) $(CFLAGS) -I. -c ../tests/elks/int21route-third.c -o ../build/int21route/user.o
	@ne_crt=$$($(CC) -mcmodel=medium -mregparmcall -melks-libc -print-file-name=crt0.o); \
	ne_libc=$$($(CC) -mcmodel=medium -mregparmcall -melks-libc -print-file-name=libc.a); \
	ne_gcc=$$($(CC) -mcmodel=medium -mregparmcall -melks-libc -print-libgcc-file-name); \
	cd ../build/int21route && ia16-elf-ld.gold -m i386elks --gc-sections \
	--defsym=_heap=0x2800 --defsym=_stack=0x1800 -T $(CURDIR)/w16-ne.ld -o probe.elf \
	"$$ne_crt" probe.o probe-asm.o user.o $(addprefix $(CURDIR)/,int21.o int21-route.o thunk.o mem.o) "$$ne_gcc" "$$ne_libc" "$$ne_gcc"
	python3 ../scripts/elf2w16ne.py ../build/int21route/probe.elf ../build/int21route/route-ne

# Default runtime: private task data, lazy UI storage and a shared read-only bank.
# Keep these objects separate from the small native routing probe above.
RO_OBJS = $(addprefix .ro/,$(OBJS))
ifeq ($(W16_PROFILE),lean)
.ro/api-bank-map.h: api.c api-slots.h .rm-clip .rm-sfx ../scripts/nativeovl_api_map.py ../scripts/nativeovl_profile.py nativeovl-entries.h nativeovl-asset-entries.h nativeovl-doc-entries.h nativeovl-edit-entries.h nativeovl-dialog-entries.h
	mkdir -p .ro
	python3 ../scripts/nativeovl_api_map.py $(W16_RM_CLIP) $(W16_SFX_BROKER) > $@.tmp
	mv $@.tmp $@
nativeovl_multi.o api.o .ro/nativeovl_multi.o .ro/api.o: .ro/api-bank-map.h
endif
.ro/user.o .ro/menu.o: CFLAGS += -fno-inline
# Keep cold DIB operations in the second native code bank. ia16 emits
# valid inter-section far calls when function sections are enabled.
$(RO_OBJS): CFLAGS += -ffunction-sections
ifneq ($(filter 2 3 4,$(W16_NATIVE_OVL)),)
$(RO_OBJS): ../scripts/nativeovl-sections.py ../scripts/nativeovl_profile.py nativeovl-entries.h nativeovl-dialog-entries.h nativeovl-asset-entries.h nativeovl-doc-entries.h nativeovl-edit-entries.h
endif
.ro/%.o: %.c w16.h wapi.h api-slots.h int21.h launch.h taskimage.h polygon.h rasterfont-data.h
	mkdir -p .ro
	$(CC) $(CFLAGS) -DW16_SHARED_RODATA -DW16_LAZY_UI -c -o $@ $<
ifneq ($(filter 2 3 4,$(W16_NATIVE_OVL)),)
	python3 ../scripts/nativeovl-sections.py $@ $(W16_NATIVE_OVL) $(W16_PROFILE)
endif
.ro/%.o: %.S w16.h api-slots.h int21.h taskimage.h
	mkdir -p .ro
	$(CC) $(CFLAGS) -DW16_SHARED_RODATA -DW16_LAZY_UI -c -o $@ $<
.ro/taskimage-asm.o: taskimage.S taskimage.h
	mkdir -p .ro
	$(CC) $(CFLAGS) -DW16_SHARED_RODATA -DW16_LAZY_UI -c -o $@ $<
# The compact builder uses a fresh worktree for optional heap profiles.
W16_NE_HEAP ?= 0x2800
.PHONY: force-ne-heap
.ro/heap: force-ne-heap
	@mkdir -p .ro
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_NE_HEAP)"; then \
	  printf '%s\n' '$(W16_NE_HEAP)' > $@.tmp && mv $@.tmp $@; fi
w16-ro.elf: $(RO_OBJS) $(NANOX_LIB) w16-ne.ld .ro/heap
	mkdir -p ../build
	@ne_crt=$$($(CC) -mcmodel=medium -mregparmcall -melks-libc -print-file-name=crt0.o); \
	ne_libc=$$($(CC) -mcmodel=medium -mregparmcall -melks-libc -print-file-name=libc.a); \
	ne_gcc=$$($(CC) -mcmodel=medium -mregparmcall -melks-libc -print-libgcc-file-name); \
	ia16-elf-ld.gold -m i386elks --gc-sections --defsym=_heap=$(W16_NE_HEAP) --defsym=_stack=0x1800 \
	-T w16-ne.ld -Map ../build/w16-ro.map -o $@ "$$ne_crt" $(RO_OBJS) $(NANOX_LIB) "$$ne_gcc" "$$ne_libc" "$$ne_gcc"
w16-ro.ne: w16-ro.elf ../scripts/elf2w16ne.py ../scripts/nativeovl_profile.py nativeovl-entries.h nativeovl-dialog-entries.h nativeovl-asset-entries.h nativeovl-doc-entries.h nativeovl-edit-entries.h
	python3 ../scripts/elf2w16ne.py $< $@ $(W16_NE_HEAP) $(W16_PROFILE)

.PHONY: check-shared-rodata
check-shared-rodata: w16-ro.ne
	cd .. && python3 tests/sharedrodatatest.py
