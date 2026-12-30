CC ?= cc
CFLAGS ?= -std=c99 -Wall -Wextra -Werror -pedantic -O2
.PHONY: test clean
test: test_packet
	./test_packet
test_packet: test_packet.c ../packet.c ../packet.h
	$(CC) $(CFLAGS) -o $@ test_packet.c ../packet.c
clean:
	rm -f test_packet
