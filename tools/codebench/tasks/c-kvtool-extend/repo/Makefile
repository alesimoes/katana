CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Werror -std=c11 -D_POSIX_C_SOURCE=200809L
OBJ = main.o store.o cmd.o util.o

kvtool: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

%.o: %.c cmd.h store.h util.h
	$(CC) $(CFLAGS) -c $<

test: kvtool
	sh tests/run.sh

clean:
	rm -f $(OBJ) kvtool
