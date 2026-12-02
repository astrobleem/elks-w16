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
OBJS    = shell.o legacy.o main.o ne.o api.o mem.o kernel.o files.o filelist.o palette.o global.o session.o int21.o int21-route.o taskimage.o taskimage-asm.o launch.o icon.o drag.o clipboard.o caret.o user.o scrollbar.o menu.o cursor.o pointer.o gdi.o mapping.o polygon.o oval.o bitmap.o bitmap_stretch.o rasterfont.o dib.o rect.o registered.o textlayout.o linedda.o enumobj.o enumfont.o displayic.o ansistr.o dlgtmpl.o profile.o thunk.o


# Keep USER/menu helpers out of line within the native code-group limits.
user.o menu.o: CFLAGS += -fno-inline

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

%.o: %.c w16.h wapi.h
	$(CC) $(CFLAGS) -c -o $@ $<

gdi.o bitmap.o polygon.o oval.o: polygon.h

bitmap.o bitmap_stretch.o gdi.o .ro/bitmap.o .ro/bitmap_stretch.o .ro/gdi.o: bitmap_priv.h dib.h

# Opt into the verified Entertainment Pack additions on the PM build only.
# Explicit per-feature settings still allow small or mixed builds.
W16_PM_WEP ?= 0

# Default the splash masks OFF to keep the small real-mode NE image unchanged.
# A protected-mode build can opt in without rebuilding Nano-X.
W16_PM_RASTER_MASKS ?= $(W16_PM_WEP)
bitmap_stretch.o .ro/bitmap_stretch.o: CFLAGS += -DW16_PM_RASTER_MASKS=$(W16_PM_RASTER_MASKS)
bitmap_stretch.o .ro/bitmap_stretch.o: ../build/.pm-raster-masks
.PHONY: force-mask-config
../build/.pm-raster-masks: force-mask-config
	@mkdir -p ../build
	@printf '%s\n' '$(W16_PM_RASTER_MASKS)' > $@.tmp
	@cmp -s $@.tmp $@ || cp $@.tmp $@


# These focused GDI additions are opt-in for the tested PM image. No
# added imports, code, data, or startup pressure in the default build.
W16_PM_ARC ?= $(W16_PM_WEP)
ARC_OBJS := api.o gdi.o oval.o mapping.o bitmap.o
$(ARC_OBJS) $(addprefix .ro/,$(ARC_OBJS)): CFLAGS += -DW16_PM_ARC=$(W16_PM_ARC)
$(ARC_OBJS) $(addprefix .ro/,$(ARC_OBJS)): ../build/.pm-arc
.PHONY: force-arc-config
../build/.pm-arc: force-arc-config
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_ARC)"; then \
	  printf '%s\n' '$(W16_PM_ARC)' > $@.tmp && mv $@.tmp $@; fi

W16_PM_NE83 ?= $(W16_PM_WEP)
ne.o .ro/ne.o: CFLAGS += -DW16_PM_NE83=$(W16_PM_NE83)
ne.o .ro/ne.o: ../build/.pm-ne83
.PHONY: force-ne83-config
../build/.pm-ne83: force-ne83-config
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_NE83)"; then \
	  printf '%s\n' '$(W16_PM_NE83)' > $@.tmp && mv $@.tmp $@; fi

# Indexed SRCPAINT for memory DCs only (the screen server negotiates
# separate capabilities). Opt in with the rest of the PM WEP build.
W16_PM_SRCPAINT ?= $(W16_PM_WEP)
bitmap.o .ro/bitmap.o: CFLAGS += -DW16_PM_SRCPAINT=$(W16_PM_SRCPAINT)
bitmap.o .ro/bitmap.o: ../build/.pm-srcpaint
.PHONY: force-srcpaint-config
../build/.pm-srcpaint: force-srcpaint-config
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_SRCPAINT)"; then \
	  printf '%s\n' '$(W16_PM_SRCPAINT)' > $@.tmp && mv $@.tmp $@; fi

# Bounded single-rectangle update validation for the PM WEP companions.
W16_PM_VALIDATE_RECT ?= $(W16_PM_WEP)
api.o user.o .ro/api.o .ro/user.o: CFLAGS += -DW16_PM_VALIDATE_RECT=$(W16_PM_VALIDATE_RECT)
api.o user.o .ro/api.o .ro/user.o: ../build/.pm-validate-rect
.PHONY: force-validate-config
../build/.pm-validate-rect: force-validate-config
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_VALIDATE_RECT)"; then \
	  printf '%s\n' '$(W16_PM_VALIDATE_RECT)' > $@.tmp && mv $@.tmp $@; fi

# Screen regions require the matching opt-in VGA Nano-X build.
W16_PM_SCREEN_REGION ?= 0
REGION_OBJS := gdi.o api.o bitmap.o dlgtmpl.o user.o dib.o
$(REGION_OBJS) $(addprefix .ro/,$(REGION_OBJS)): CFLAGS += -DW16_PM_SCREEN_REGION=$(W16_PM_SCREEN_REGION)
$(REGION_OBJS) $(addprefix .ro/,$(REGION_OBJS)): ../build/.pm-screen-region
.PHONY: force-screen-region-config
../build/.pm-screen-region: force-screen-region-config
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_SCREEN_REGION)"; then \
	  printf '%s\n' '$(W16_PM_SCREEN_REGION)' > $@.tmp && mv $@.tmp $@; fi

# Opt in to Win16 LOGBRUSH patterns and the bounded 0xCA display transfer.
W16_PM_INDIRECT_BRUSH ?= 0
BRUSH_OBJS := api.o gdi.o bitmap.o bitmap_stretch.o
$(BRUSH_OBJS) $(addprefix .ro/,$(BRUSH_OBJS)): CFLAGS += -DW16_PM_INDIRECT_BRUSH=$(W16_PM_INDIRECT_BRUSH)
$(BRUSH_OBJS) $(addprefix .ro/,$(BRUSH_OBJS)): ../build/.pm-indirect-brush
.PHONY: force-indirect-brush-config
../build/.pm-indirect-brush: force-indirect-brush-config
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_INDIRECT_BRUSH)"; then \
	  printf '%s\n' '$(W16_PM_INDIRECT_BRUSH)' > $@.tmp && mv $@.tmp $@; fi

# Exact visibility queries require the optional dynamic Nano-X query extension.
W16_PM_CLIP_QUERY ?= 0
CLIP_QUERY_OBJS := api.o gdi.o mapping.o
$(CLIP_QUERY_OBJS) $(addprefix .ro/,$(CLIP_QUERY_OBJS)): CFLAGS += -DW16_PM_CLIP_QUERY=$(W16_PM_CLIP_QUERY)
$(CLIP_QUERY_OBJS) $(addprefix .ro/,$(CLIP_QUERY_OBJS)): ../build/.pm-clip-query
.PHONY: force-clip-query-config
../build/.pm-clip-query: force-clip-query-config
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_CLIP_QUERY)"; then \
	  printf '%s\n' '$(W16_PM_CLIP_QUERY)' > $@.tmp && mv $@.tmp $@; fi

# Optional USER/KERNEL entries used by the original Pack 3 Tetravex.
W16_PM_TETRAVEX_USER ?= 0
TETRAVEX_USER_OBJS := api.o kernel.o user.o menu.o thunk.o
$(TETRAVEX_USER_OBJS) $(addprefix .ro/,$(TETRAVEX_USER_OBJS)): CFLAGS += -DW16_PM_TETRAVEX_USER=$(W16_PM_TETRAVEX_USER)
$(TETRAVEX_USER_OBJS) $(addprefix .ro/,$(TETRAVEX_USER_OBJS)): ../build/.pm-tetravex-user
.PHONY: force-tetravex-user
../build/.pm-tetravex-user: force-tetravex-user
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_TETRAVEX_USER)"; then \
	  printf '%s\n' '$(W16_PM_TETRAVEX_USER)' > $@.tmp && mv $@.tmp $@; fi

# Scoped protected-mode module lookups and guest subclass calls.
W16_PM_CARDS ?= 0
CARDS_OBJS := api.o kernel.o user.o thunk.o
$(CARDS_OBJS) $(addprefix .ro/,$(CARDS_OBJS)): CFLAGS += -DW16_PM_CARDS=$(W16_PM_CARDS)
$(CARDS_OBJS) $(addprefix .ro/,$(CARDS_OBJS)): ../build/.pm-cards
.PHONY: force-cards-config
../build/.pm-cards: force-cards-config
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_CARDS)"; then \
	  printf '%s\n' '$(W16_PM_CARDS)' > $@.tmp && mv $@.tmp $@; fi

# Protected-mode named module preload, window DC, and real GDI region objects.
W16_PM_FREECELL ?= 0
FREECELL_OBJS := api.o kernel.o user.o main.o gdi.o bitmap.o bitmap_stretch.o thunk.o
$(FREECELL_OBJS) $(addprefix .ro/,$(FREECELL_OBJS)): CFLAGS += -DW16_PM_FREECELL=$(W16_PM_FREECELL)
$(FREECELL_OBJS) $(addprefix .ro/,$(FREECELL_OBJS)): ../build/.pm-freecell
.PHONY: force-freecell-config
../build/.pm-freecell: force-freecell-config
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_FREECELL)"; then \
	  printf '%s\n' '$(W16_PM_FREECELL)' > $@.tmp && mv $@.tmp $@; fi

api.o: api-slots.h

# Protected-mode TriPeaks profile: DC state queries and child window capacity.
W16_PM_TRIPEAKS ?= 0
TRIPEAKS_OBJS := api.o gdi.o mapping.o bitmap.o thunk.o user.o cursor.o menu.o drag.o
$(TRIPEAKS_OBJS) $(addprefix .ro/,$(TRIPEAKS_OBJS)): CFLAGS += -DW16_PM_TRIPEAKS=$(W16_PM_TRIPEAKS)
$(TRIPEAKS_OBJS) $(addprefix .ro/,$(TRIPEAKS_OBJS)): ../build/.pm-tripeaks
.PHONY: force-tripeaks-config
../build/.pm-tripeaks: force-tripeaks-config
	@mkdir -p ../build
	@if test "$$(cat $@ 2>/dev/null)" != "$(W16_PM_TRIPEAKS)"; then \
	  printf '%s\n' '$(W16_PM_TRIPEAKS)' > $@.tmp && mv $@.tmp $@; fi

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

w16host: main.c ne.c api.c mem.c dlgtmpl.c profile.c w16.h wapi.h
	$(HOSTCC) $(HOSTCFLAGS) -o $@ main.c ne.c api.c mem.c dlgtmpl.c profile.c

clean:
	rm -f *.o w16 w16host w16-medium.ld w16-medium.ld.tmp rasterfont-data.h rasterfont-data.h.tmp w16-ne.ld w16-ne.ld.tmp w16-ne.elf w16.ne w16-ro.elf w16-ro.ne
	rm -rf .ro

.PHONY: all w16 check-native-kernel host clean

# Preserve every original font pixel while avoiding wasteful near-data padding.
rasterfont.o: rasterfont-data.h
rasterfont-data.h: $(MWDIR)/src/fonts/compiled/winFreeSansSerif11x13.c ../scripts/pack-rasterfont.py
	python3 ../scripts/pack-rasterfont.py $< > $@.tmp
	mv $@.tmp $@

# Native NE layout, derived from the IA16 medium-model linker layout.
w16-ne.ld: w16-medium.ld ../scripts/w16-ne-layout.py
	python3 ../scripts/w16-ne-layout.py $< > $@.tmp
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
.ro/user.o .ro/menu.o: CFLAGS += -fno-inline
.ro/%.o: %.c w16.h wapi.h api-slots.h int21.h launch.h taskimage.h polygon.h rasterfont-data.h
	mkdir -p .ro
	$(CC) $(CFLAGS) -DW16_SHARED_RODATA -DW16_LAZY_UI -c -o $@ $<
.ro/%.o: %.S w16.h api-slots.h int21.h taskimage.h
	mkdir -p .ro
	$(CC) $(CFLAGS) -DW16_SHARED_RODATA -DW16_LAZY_UI -c -o $@ $<
.ro/taskimage-asm.o: taskimage.S taskimage.h
	mkdir -p .ro
	$(CC) $(CFLAGS) -DW16_SHARED_RODATA -DW16_LAZY_UI -c -o $@ $<
w16-ro.elf: $(RO_OBJS) $(NANOX_LIB) w16-ne.ld
	mkdir -p ../build
	@ne_crt=$$($(CC) -mcmodel=medium -mregparmcall -melks-libc -print-file-name=crt0.o); \
	ne_libc=$$($(CC) -mcmodel=medium -mregparmcall -melks-libc -print-file-name=libc.a); \
	ne_gcc=$$($(CC) -mcmodel=medium -mregparmcall -melks-libc -print-libgcc-file-name); \
	ia16-elf-ld.gold -m i386elks --gc-sections --defsym=_heap=0x2800 --defsym=_stack=0x1800 \
	-T w16-ne.ld -Map ../build/w16-ro.map -o $@ "$$ne_crt" $(RO_OBJS) $(NANOX_LIB) "$$ne_gcc" "$$ne_libc" "$$ne_gcc"
w16-ro.ne: w16-ro.elf ../scripts/elf2w16ne.py
	python3 ../scripts/elf2w16ne.py $< $@

.PHONY: check-shared-rodata
check-shared-rodata: w16-ro.ne
	cd .. && python3 tests/sharedrodatatest.py
