# Host tests for the tessera DSP and app. `make` builds and runs them under ASan + UBSan;
# `make render` builds the offline renderer (render.c) for listening files.
CC ?= cc
CFLAGS ?= -O1 -g -std=gnu11 -Wall -Wextra -Wno-unused-parameter -Werror -fsanitize=address,undefined
INC := -I../main/include -Istubs
APP := $(wildcard ../main/src/lib/*.c ../main/src/audio/*.c) ../main/src/apps/bm_app_tessera.c stubs/esp_heap_caps.c
HDR := $(wildcard ../main/include/*.h ../main/include/*/*.h)

run: test_tessera
	./test_tessera

test_tessera: test_tessera.c $(APP) $(HDR)
	$(CC) $(CFLAGS) $(INC) -o $@ test_tessera.c $(APP) -lm

render: render.c $(APP) $(HDR)
	$(CC) -O2 -std=gnu11 -Wall -Wextra -Wno-unused-parameter $(INC) -o $@ render.c $(APP) -lm

clean:
	rm -f test_tessera render

.PHONY: run clean
