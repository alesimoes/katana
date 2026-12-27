CC = gcc
CFLAGS = -O2 -Wall -Wextra -msse2 -Isrc

build/sumfile: build/main.o build/sum.o
	$(CC) -o $@ $^

build/%.o: src/%.c src/sum.h
	@mkdir -p build
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf ./build

.PHONY: clean
