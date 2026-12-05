CC ?= gcc
CFLAGS ?= -O2 -Wall -Wextra -Isrc

iniget: src/main.c src/ini.c src/strutil.c src/ini.h src/strutil.h
	$(CC) $(CFLAGS) -o $@ src/main.c src/ini.c src/strutil.c

clean:
	rm -f iniget

.PHONY: clean
