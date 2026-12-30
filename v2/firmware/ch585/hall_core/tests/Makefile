CC ?= cc
CFLAGS ?= -std=c99 -O2 -Wall -Wextra -Werror
.PHONY: test clean
test: test_core
	./test_core
test_core: test_core.c ../hall_core.c ../hall_core.h ../../ref/hid_engine.c ../../ref/hid_engine.h
	$(CC) $(CFLAGS) -I../../ref test_core.c ../hall_core.c ../../ref/hid_engine.c -o $@
clean:
	rm -f test_core
