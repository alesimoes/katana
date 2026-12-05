CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -g
OBJ = main.o limiter.o trace.o

gatelimit: $(OBJ)
	$(CC) $(CFLAGS) -o $@ $(OBJ)

%.o: %.c limiter.h trace.h
	$(CC) $(CFLAGS) -c $<

clean:
	rm -f $(OBJ) gatelimit
