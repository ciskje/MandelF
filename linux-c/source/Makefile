CC ?= cc
CFLAGS ?= -O3 -march=native -mtune=native -ffp-contract=off -Wall -Wextra -std=c11
LDLIBS = -lX11 -lm -pthread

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
