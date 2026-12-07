# Test trên PC cho code portable trong ../common  (cần gcc và make)
CC      = gcc
CFLAGS  = -std=c11 -Wall -Wextra -Werror -O1 -g -I../common
SRC     = test_common.c ../common/can_queue.c ../common/j1939_core.c

test: test_common
	./test_common

test_common: $(SRC) ../common/*.h
	$(CC) $(CFLAGS) $(SRC) -o $@

clean:
	rm -f test_common

.PHONY: test clean
