CC ?= gcc
CFLAGS ?= -O2 -g -Wall -Wextra
SRCS = src/main.c src/reader.c src/ring.c src/filter.c

logtail: $(SRCS) src/reader.h src/ring.h src/filter.h
	$(CC) $(CFLAGS) -o $@ $(SRCS)

clean:
	rm -f logtail

.PHONY: clean
