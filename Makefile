CC = ia16-elf-gcc
HOSTCC ?= cc
OUT ?= build
CFLAGS = -Os -std=gnu89 -march=i8086 -mtune=i8086 -mcmodel=small -melks-libc -Wall -Wextra
all: $(OUT)/wonder $(OUT)/physics-test-elks

$(OUT)/wonder: wonder.c art.h physics.h windows/PHYSICS.H windows/SFXPLAY.H windows/WLSFX.H windows/SCOREIO.H $(MW)/lib/libnano-X.a
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DELKS=1 -I$(MW)/include -maout-heap=0x800 -maout-stack=0x800 \
		wonder.c $(MW)/lib/libnano-X.a -o $@

$(OUT)/physics-test-elks: physics_test.c windows/TEST.C windows/PHYSICS.H
	mkdir -p $(OUT)
	$(CC) $(CFLAGS) -DHOSTMAIN -maout-heap=0x800 -maout-stack=0x800 physics_test.c -o $@

$(OUT)/physics-test-host: physics_test.c windows/TEST.C windows/PHYSICS.H
	mkdir -p $(OUT)
	$(HOSTCC) -O2 -std=gnu89 -Wall -Wextra -DHOSTMAIN physics_test.c -o $@

.PHONY: all

test: $(OUT)/physics-test-host $(OUT)/raster-test $(OUT)/sfx-test $(OUT)/score-test $(OUT)/score-ini-test
	$(OUT)/physics-test-host
	$(OUT)/raster-test
	$(OUT)/sfx-test
	$(OUT)/score-test
	$(OUT)/score-ini-test

$(OUT)/raster-test: raster_test.c wonder.c art.h physics.h windows/PHYSICS.H
	mkdir -p $(OUT)
	$(HOSTCC) -O2 -std=gnu89 -Wall -Wextra -Werror -Wno-unused-function -Wno-unused-variable \
		-I$(MW)/include raster_test.c -o $@

$(OUT)/sfx-test: sfx_test.c windows/SFXPLAY.H windows/WLSFX.H physics.h windows/PHYSICS.H
	mkdir -p $(OUT)
	$(HOSTCC) -O2 -std=c89 -Wall -Wextra -Wno-unused-function -Wno-unused-variable sfx_test.c -o $@

$(OUT)/score-test: score_test.c windows/SCOREIO.H
	mkdir -p $(OUT)
	$(HOSTCC) -O2 -std=gnu89 -Wall -Wextra -Werror score_test.c -o $@

$(OUT)/score-ini-test: score_test.c windows/SCOREIO.H
	mkdir -p $(OUT)
	$(HOSTCC) -O2 -std=gnu89 -Wall -Wextra -Werror -DHS_INI score_test.c -o $@

.PHONY: test
