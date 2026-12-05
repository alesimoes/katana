CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Isrc
SRCS = src/main.c src/table.c src/tsv.c

tabfmt: $(SRCS) src/table.h src/tsv.h
	$(CC) $(CFLAGS) -o $@ $(SRCS)

clean:
	rm -f tabfmt

.PHONY: clean
