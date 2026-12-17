CC ?= cc
CFLAGS ?= -O3 -march=native -mtune=native -ffp-contract=off -Wall -Wextra -std=c11
LDLIBS = -lX11 -lm -pthread -ldl

# JPG save needs libjpeg (optional: builds without it, JPG then reports
# the missing dev package). Install with: sudo apt install libjpeg-dev
HAVE_JPEG := $(shell printf '#include <stdio.h>\n#include <jpeglib.h>\nint main(void){return 0;}\n' | $(CC) -x c - -ljpeg -o /dev/null 2>/dev/null && echo 1)
ifeq ($(HAVE_JPEG),1)
LDLIBS += -ljpeg
CFLAGS += -DHAVE_JPEG=1
else
$(info libjpeg not found - JPG save disabled (sudo apt install libjpeg-dev))
endif

all: mandelf

# Auto-incremented build number (X.Y.Z.B scheme): every compilation bumps
# the local .build-counter (gitignored) and stamps -DBUILD=n; the phony
# prerequisite forces a real compile so each `make` counts exactly once.
.PHONY: force-buildnum
force-buildnum:

mandelf: mandelf.c force-buildnum
	@n=`cat .build-counter 2>/dev/null || echo 0`; n=$$((n+1)); echo $$n > .build-counter; echo "build $$n"; $(CC) $(CFLAGS) -DBUILD=$$n -o $@ $< $(LDLIBS)

diag: mandelf
	./mandelf --diag

bench: mandelf
	./mandelf --bench 8

shot: mandelf
	./mandelf --shot shot.ppm 960x540

# Profile-guided build (same machine only): layout tuned on real
# workloads (diag + standard bench + default-view shot). Reproducible:
# same flags, same sources, just branch layout from profiles.
pgo:
	rm -f *.gcda mandelf
	$(MAKE) CFLAGS="$(CFLAGS) -fprofile-generate" mandelf
	./mandelf --diag >/dev/null
	./mandelf --bench 5
	./mandelf --shot /tmp/opencode/pgo-train.ppm 960x540
	rm -f mandelf
	$(MAKE) CFLAGS="$(CFLAGS) -fprofile-use" mandelf
	rm -f *.gcda

clean:
	rm -f mandelf shot.ppm mandelf-*.ppm *.gcda *.gcno

.PHONY: all diag bench shot pgo clean force-buildnum
