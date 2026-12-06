#
# Makefile - PicoDrive bare-metal (Circle + circle-stdlib), Raspberry Pi 1 / 2 / 3, 32 bits
#
#   make RASPPI=3   ->  kernel8-32.img (Pi 3, Zero 2 W : Cortex-A53)
#   make RASPPI=2   ->  kernel7.img    (Pi 2 : Cortex-A7)
#   make RASPPI=1   ->  kernel.img     (Pi 1, Zero, Zero W : ARM1176, un cœur)
#
# Arborescence (préparée par setup.sh) :
#   mon-projet/
#   |-- circle-stdlib/            sous-module, source seulement (jamais compilé ici)
#   |-- build/piN/circle-stdlib/  copie configurée et compilée pour le Pi N
#   |-- build/piN/obj/            objets de ce Makefile, un dossier par modèle
#   |-- picodrive/                (irixxxx/picodrive)
#   `-- src/                      ce Makefile + le code Circle
#

RASPPI	?= 3
BUILD	= ../build/pi$(RASPPI)
CSTDLIB	= $(BUILD)/circle-stdlib
OBJDIR	= $(BUILD)/obj

# Carte emuBoot (setup.sh -e) : données dans /os/AdviceOS/ au lieu de la racine
# (os_paths.h) ; les objets de src/ sont rangés à part pour ne pas mélanger
# les deux versions (ceux de l'émulateur servent aux deux)
EMUBOOT	?= 0
ifeq ($(EMUBOOT),1)
DEFINE	+= -DEMUBOOT
SRCOBJ	= $(OBJDIR)/src-emuboot
else
SRCOBJ	= $(OBJDIR)/src
endif
PD	= ../picodrive

ifeq ($(wildcard $(CSTDLIB)/Config.mk),)
$(error $(CSTDLIB) n'est pas prêt : lance ./setup.sh)
endif

# 1. Configuration generee par "./configure" de circle-stdlib
#    (definit CIRCLEHOME, CIRCLE_STDLIB_INCLUDES, CIRCLE_STDLIB_LIBS, etc.)
include $(CSTDLIB)/Config.mk

OPTIMIZE = -O3 -fomit-frame-pointer

# Options pour les fichiers C uniquement (Rules.mk n'ajoute C_STANDARD qu'au C).
# Depuis GCC 14, les pointeurs de types incompatibles sont une erreur ; dans
# PicoDrive il s'agit de u32 (unsigned long) contre unsigned int, de meme
# taille sur ARM 32 bits : sans danger, on revient au comportement de GCC 13.
C_STANDARD = -std=gnu99 -Wno-incompatible-pointer-types

# ---------------------------------------------------------------------------
# 2. TON code (la "plateforme Circle")
# ---------------------------------------------------------------------------
OBJS	= main.o kernel.o \
	  plat_circle.o in_circle.o sndout_circle.o vc4_video.o \
	  fe_main.o frontend.o ui.o sound_core.o bgload.o splash.o

# ---------------------------------------------------------------------------
# 3. Coeur PicoDrive (liste reprise de platform/common/common.mak)
# ---------------------------------------------------------------------------
OBJS	+= $(PD)/pico/pico.o $(PD)/pico/cart.o $(PD)/pico/memory.o \
	   $(PD)/pico/state.o $(PD)/pico/sek.o $(PD)/pico/z80if.o \
	   $(PD)/pico/videoport.o $(PD)/pico/draw2.o $(PD)/pico/draw.o \
	   $(PD)/pico/mode4.o $(PD)/pico/misc.o $(PD)/pico/eeprom.o \
	   $(PD)/pico/patch.o $(PD)/pico/debug.o $(PD)/pico/media.o \
	   $(PD)/pico/sms.o

# Mega CD
OBJS	+= $(PD)/pico/cd/mcd.o $(PD)/pico/cd/memory.o $(PD)/pico/cd/sek.o \
	   $(PD)/pico/cd/cdc.o $(PD)/pico/cd/cdd.o $(PD)/pico/cd/cd_image.o \
	   $(PD)/pico/cd/cd_parse.o $(PD)/pico/cd/gfx.o $(PD)/pico/cd/gfx_dma.o \
	   $(PD)/pico/cd/misc.o $(PD)/pico/cd/pcm.o $(PD)/pico/cd/megasd.o

# Pico, cartouches speciales, SVP (Virtua Racing)
OBJS	+= $(PD)/pico/pico/pico.o $(PD)/pico/pico/memory.o $(PD)/pico/pico/xpcm.o \
	   $(PD)/pico/carthw/carthw.o $(PD)/pico/carthw/eeprom_spi.o \
	   $(PD)/pico/carthw/svp/svp.o $(PD)/pico/carthw/svp/memory.o \
	   $(PD)/pico/carthw/svp/ssp16.o

# Son
OBJS	+= $(PD)/pico/sound/sound.o $(PD)/pico/sound/resampler.o \
	   $(PD)/pico/sound/sn76496.o $(PD)/pico/sound/ym2612.o \
	   $(PD)/pico/sound/ym2413.o $(PD)/pico/sound/vgm.o

# CPU : Cyclone (68000, asm ARM), DrZ80 (Z80, asm ARM)
OBJS	+= $(PD)/pico/m68kif_cyclone.o $(PD)/cpu/cyclone/Cyclone.o \
	   $(PD)/cpu/cyclone/tools/idle.o $(PD)/cpu/DrZ80/drz80.o \
	   $(PD)/cpu/drc/cmn.o

# 32X : desactivee par defaut (comme mega-pi). "make USE_32X=1" pour l'activer
# (SH2 en interpreteur). Sans 32X, il faut le patch pico_int-no32x.patch et
# definir "unsigned int p32x_event_times[1];" dans ton code.
USE_32X ?= 0
ifeq ($(USE_32X),1)
OBJS	+= $(PD)/pico/32x/32x.o $(PD)/pico/32x/memory.o $(PD)/pico/32x/draw.o \
	   $(PD)/pico/32x/sh2soc.o $(PD)/pico/32x/pwm.o \
	   $(PD)/cpu/sh2/sh2.o $(PD)/cpu/sh2/mame/sh2pico.o
else
DEFINE	+= -DNO_32X
endif

# Versions assembleur ARM du rendu, de la memoire, du son
OBJS	+= $(PD)/pico/draw_arm.o $(PD)/pico/draw2_arm.o $(PD)/pico/memory_arm.o \
	   $(PD)/pico/sound/ym2612_arm.o $(PD)/pico/sound/mix_arm.o \
	   $(PD)/pico/misc_arm.o $(PD)/pico/cd/misc_arm.o $(PD)/pico/cd/memory_arm.o

# ---------------------------------------------------------------------------
# 4. Frontend PicoDrive (menus) + libpicofe
# ---------------------------------------------------------------------------
# (platform/common/main.c est remplace par fe_main.c : boucle avec le frontend)
OBJS	+= $(PD)/platform/common/emu.o \
	   $(PD)/platform/common/upscale.o $(PD)/platform/common/menu_pico.o \
	   $(PD)/platform/common/keyboard.o $(PD)/platform/common/config_file.o \
	   $(PD)/platform/libpicofe/input.o $(PD)/platform/libpicofe/fonts.o
# platform/linux/emu.c ne depend ni de Linux ni de SDL : on le reutilise tel quel
# (rendu, mise a l'echelle logicielle, messages de statut).
OBJS	+= $(PD)/platform/linux/emu.o
# Non compiles : libpicofe/sndout.c (remplace par sndout_circle.c) et
# readpng.c (image de fond du menu, demande libpng : stub dans plat_circle.c).

# Pistes audio MP3 / OGG des jeux Mega CD
OBJS	+= $(PD)/platform/common/mp3.o $(PD)/platform/common/mp3_sync.o \
	   $(PD)/platform/common/mp3_drmp3.o $(PD)/platform/common/ogg.o
TREMOR	= $(PD)/platform/common/tremor
TREMOR_OBJS = $(TREMOR)/block.o $(TREMOR)/codebook.o $(TREMOR)/floor0.o \
	   $(TREMOR)/floor1.o $(TREMOR)/info.o $(TREMOR)/mapping0.o $(TREMOR)/mdct.o \
	   $(TREMOR)/registry.o $(TREMOR)/res012.o $(TREMOR)/sharedbook.o \
	   $(TREMOR)/synthesis.o $(TREMOR)/window.o $(TREMOR)/vorbisfile.o \
	   $(TREMOR)/framing.o $(TREMOR)/bitwise.o
OBJS	+= $(TREMOR_OBJS)

# ---------------------------------------------------------------------------
# 5. Bibliotheques embarquees : zlib, unzip, libchdr (images CD .chd)
# ---------------------------------------------------------------------------
ZLIB_OBJS = $(addprefix $(PD)/zlib/, gzio.o inffast.o inflate.o inftrees.o \
	   trees.o deflate.o crc32.o adler32.o zutil.o compress.o uncompr.o)
OBJS	+= $(ZLIB_OBJS) $(PD)/unzip/unzip.o

CHDR	= $(PD)/pico/cd/libchdr
LZMA	= $(CHDR)/deps/lzma-24.05
ZSTD	= $(CHDR)/deps/zstd-1.5.6/lib
CHDR_OBJS = $(CHDR)/src/libchdr_chd.o $(CHDR)/src/libchdr_cdrom.o \
	   $(CHDR)/src/libchdr_flac.o $(CHDR)/src/libchdr_bitstream.o \
	   $(CHDR)/src/libchdr_huffman.o
LZMA_OBJS = $(addprefix $(LZMA)/src/, CpuArch.o Alloc.o LzmaEnc.o Sort.o \
	   LzmaDec.o LzFind.o Delta.o)
ZSTD_OBJS = $(ZSTD)/common/entropy_common.o $(ZSTD)/common/error_private.o \
	   $(ZSTD)/common/fse_decompress.o $(ZSTD)/common/xxhash.o \
	   $(ZSTD)/common/zstd_common.o $(ZSTD)/decompress/huf_decompress.o \
	   $(ZSTD)/decompress/zstd_ddict.o $(ZSTD)/decompress/zstd_decompress_block.o \
	   $(ZSTD)/decompress/zstd_decompress.o
OBJS	+= $(CHDR_OBJS) $(LZMA_OBJS) $(ZSTD_OBJS)

# ---------------------------------------------------------------------------
# 6. Options de compilation de PicoDrive
# ---------------------------------------------------------------------------
DEFINE	+= -DEMU_C68K -D_USE_DRZ80 \
	   -D_ASM_DRAW_C -D_ASM_MEMORY_C -D_ASM_YM2612_C -D_ASM_MISC_C \
	   -D_ASM_CD_MEMORY_C \
	   -DUSE_LIBCHDR -DUSE_TREMOR -DZ7_ST \
	   -DREVISION=\"-circle\"

# "-I ." : pour que menu_pico.c trouve circle_menu.c (dans src/)
INCLUDE	+= -I . -I $(PD) -I $(PD)/pico -I $(PD)/cpu -I $(PD)/zlib \
	   -I $(LZMA)/include -I $(CHDR)/include -I $(ZSTD) -I $(TREMOR)

# Diagnostic : "make TRACE_IO=1" affiche les acces fichiers de PicoDrive
# (fopen/fread/fseek/ftell/fclose) sur la console, voir trace_io.c
TRACE_IO ?= 0
ifeq ($(TRACE_IO),1)
OBJS	+= trace_io.o
LDFLAGS	+= --wrap=fopen --wrap=fread --wrap=fseek --wrap=ftell --wrap=fclose
endif

# ---------------------------------------------------------------------------
# 7. Objets rangés par modèle : $(SRCOBJ)/... et $(OBJDIR)/pd/...
#    (les mêmes sources compilées pour le Pi 2 et le Pi 3 ne se mélangent pas)
# ---------------------------------------------------------------------------
objpath = $(patsubst $(PD)/%,$(OBJDIR)/pd/%,$(filter $(PD)/%,$(1))) \
	  $(addprefix $(SRCOBJ)/,$(filter-out $(PD)/%,$(1)))
OBJS	:= $(call objpath,$(OBJS))
LZMA_OBJS := $(call objpath,$(LZMA_OBJS))
ZSTD_OBJS := $(call objpath,$(ZSTD_OBJS))
CHDR_OBJS := $(call objpath,$(CHDR_OBJS))
TREMOR_OBJS := $(call objpath,$(TREMOR_OBJS))

# Règles de compilation de Circle (kernel7.img ou kernel8-32.img selon RASPPI)
include $(CIRCLEHOME)/Rules.mk

# dépendances (.d) écrites à côté des objets par -MMD
DEPS	:= $(OBJS:.o=.d)
DEPFLAGS = -MMD -MP

$(OBJDIR)/pd/%.o: $(PD)/%.c
	@echo "  CC    $(patsubst $(OBJDIR)/%,%,$@)"
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) $(C_STANDARD) $(DEPFLAGS) -c -o $@ $<

$(OBJDIR)/pd/%.o: $(PD)/%.S
	@echo "  AS    $(patsubst $(OBJDIR)/%,%,$@)"
	@mkdir -p $(@D)
	@$(AS) $(AFLAGS) $(DEPFLAGS) -c -o $@ $<

# fichiers .s (minuscule, Cyclone.s) : pas de préprocesseur, pas de .d
$(OBJDIR)/pd/%.o: $(PD)/%.s
	@echo "  AS    $(patsubst $(OBJDIR)/%,%,$@)"
	@mkdir -p $(@D)
	@$(AS) $(AFLAGS) -c -o $@ $<

$(SRCOBJ)/%.o: %.c
	@echo "  CC    $(patsubst $(OBJDIR)/%,%,$@)"
	@mkdir -p $(@D)
	@$(CC) $(CFLAGS) $(C_STANDARD) $(DEPFLAGS) -c -o $@ $<

$(SRCOBJ)/%.o: %.cpp
	@echo "  CPP   $(patsubst $(OBJDIR)/%,%,$@)"
	@mkdir -p $(@D)
	@$(CPP) $(CPPFLAGS) $(DEPFLAGS) -c -o $@ $<

INCLUDE	:= $(CIRCLE_STDLIB_INCLUDES) $(INCLUDE)

# GPU (addon vc4 de Circle, compile par setup.sh) : EGL / OpenGL ES 2 / Dispmanx,
# VCHIQ (canal ARM <-> GPU) et l'emulation Linux dont VCHIQ a besoin
VC4	= $(CIRCLEHOME)/addon/vc4
VC4_LIBS = $(VC4)/interface/bcm_host/libbcm_host.a \
	   $(VC4)/interface/khronos/libkhrn_client.a \
	   $(VC4)/interface/vmcs_host/libvmcs_host.a \
	   $(VC4)/interface/vcos/libvcos.a \
	   $(VC4)/vchiq/libvchiq.a \
	   $(CIRCLEHOME)/addon/linux/liblinuxemu.a

LIBS	:= $(VC4_LIBS) $(CIRCLEHOME)/lib/sound/libsound.a $(CIRCLE_STDLIB_LIBS)

# bcm_host.h se trouve dans khronos/include (deja dans INCLUDE via Rules.mk)
$(SRCOBJ)/vc4_video.o $(SRCOBJ)/ui.o: INCLUDE += -I $(VC4)/interface/khronos/include
# stb_image : avertissements sans conséquence dans le code de Sean Barrett
$(SRCOBJ)/ui.o: CFLAGS += -Wno-maybe-uninitialized

# Memes options particulieres que le Makefile de PicoDrive
$(OBJDIR)/pd/pico/draw.o $(OBJDIR)/pd/pico/draw2.o $(OBJDIR)/pd/pico/mode4.o: CFLAGS += -fno-strict-aliasing
$(LZMA_OBJS) $(ZSTD_OBJS) $(CHDR_OBJS) $(TREMOR_OBJS): WARNINGS = -w

# ---------------------------------------------------------------------------
# 8. Fichiers generes
# ---------------------------------------------------------------------------
# Cyclone.s : produit par un generateur compile pour TON PC (gcc/g++ natifs),
# un par modèle (rangé dans $(OBJDIR)/gen/) :
#   Pi 2 / 3 : HAVE_ARMv6T2=1, instructions ARMv6T2 (incluses dans l'ARMv7).
#     C'est le niveau le plus eleve que connait le generateur Cyclone
#     (HAVE_ARMV7 n'existe pas pour lui et serait ignore).
#   Pi 1 : ARMv6 seul (l'ARM1176 n'a pas les instructions ARMv6T2).
# Attention : CC/CFLAGS passent par l'environnement (avant "$(MAKE)"), pas en
# arguments de make, sinon la configuration Mega Drive de Cyclone est ignoree.
ifeq ($(RASPPI),1)
CYCLONE_ARCH =
else
CYCLONE_ARCH = HAVE_ARMv6T2=1
endif

$(OBJDIR)/gen/Cyclone.s:
	@mkdir -p $(@D)
	CC=gcc CXX=g++ $(MAKE) -s -C $(PD)/cpu/cyclone clean
	CC=gcc CXX=g++ CFLAGS=-O2 CXXFLAGS=-O2 CPPFLAGS= LDFLAGS= \
		$(MAKE) -C $(PD)/cpu/cyclone CONFIG_FILE=../cyclone_config.h $(CYCLONE_ARCH)
	mv $(PD)/cpu/cyclone/Cyclone.s $@

$(OBJDIR)/pd/cpu/cyclone/Cyclone.o: $(OBJDIR)/gen/Cyclone.s
	@echo "  AS    $(patsubst $(OBJDIR)/%,%,$@)"
	@mkdir -p $(@D)
	@$(AS) $(AFLAGS) -c -o $@ $<

# Offsets des structures C pour les fichiers assembleur : calculés avec le
# compilateur ARM et les mêmes options (le fichier précalculé
# tools/offsets/generic-ilp32-offsets.h est périmé, ne pas l'utiliser).
$(PD)/pico/pico_int_offs.h:
	cd $(PD)/tools && CC="$(CC)" CFLAGS="$(DEFINE) -I../pico/sound" \
		sh ./mkoffsets.sh ../pico

# Ce fichier doit exister AVANT les .o (il est le même pour le Pi 2 et le Pi 3)
$(OBJS): | $(PD)/pico/pico_int_offs.h

# "make clean" de Circle ne nettoie que src/ : on nettoie aussi les objets de
# ce modèle. "make clean-all" : en plus, les fichiers générés de PicoDrive.
clean: clean-obj
clean-obj:
	rm -rf $(OBJDIR)

clean-all: clean
	rm -f $(PD)/pico/pico_int_offs.h
	CC=gcc CXX=g++ $(MAKE) -C $(PD)/cpu/cyclone clean

.PHONY: clean-all clean-obj

-include $(DEPS)
