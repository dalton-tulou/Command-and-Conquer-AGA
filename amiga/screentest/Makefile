# Builds the AGA screen test with Bebbo's amiga-gcc.
# make OUT=<dir> puts the executable there (default: ../../build-amiga/uae/boot).

AMIGA_GCC ?= $(HOME)/dev/tools/amiga/bin/m68k-amigaos-gcc
OUT ?= ../../build-amiga/uae/boot
CFLAGS = -O2 -m68060 -noixemul -std=gnu99 -Wall -Wno-pointer-sign

$(OUT)/screentest: screentest.c
	mkdir -p $(OUT)
	$(AMIGA_GCC) $(CFLAGS) -o $@ $<

clean:
	rm -f $(OUT)/screentest

.PHONY: clean
