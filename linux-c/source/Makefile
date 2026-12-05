CC ?= cc
CFLAGS ?= -O3 -march=native -mtune=native -ffp-contract=off -Wall -Wextra -std=c11
LDLIBS = -lX11 -lm -pthread -ldl

# JPG save needs libjpeg (optional: builds without it, JPG then reports
# the missing dev package). Install with: sudo apt install libjpeg-dev
HAVE_JPEG := $(shell printf '#include <jpeglib.h>\nint main(void){return 0;}\n' | $(CC) -x c - -ljpeg -o /dev/null 2>/dev/null && echo 1)
ifeq ($(HAVE_JPEG),1)
LDLIBS += -ljpeg
CFLAGS += -DHAVE_JPEG=1
else
$(info libjpeg not found - JPG save disabled (sudo apt install libjpeg-dev))
endif

all: mandelf

mandelf: mandelf.c
	$(CC) $(CFLAGS) -o $@ $< $(LDLIBS)

diag: mandelf
	./mandelf --diag

bench: mandelf
	./mandelf --bench 8

shot: mandelf
	./mandelf --shot shot.ppm 960x540

clean:
	rm -f mandelf shot.ppm mandelf-*.ppm

.PHONY: all diag bench shot clean
