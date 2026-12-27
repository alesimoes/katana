CC = gcc
CFLAGS = -std=c11 -O2 -Wall -Wextra -Werror -Ilib

geo: src/main.o src/report.o lib/libshape.a
	$(CC) -o $@ src/main.o src/report.o lib/libshape.a -lm

lib/libshape.a: lib/shape.o
	ar rcs $@ $^

%.o: %.c lib/shape.h src/report.h
	$(CC) $(CFLAGS) -c -o $@ $<

test: geo
	./geo circle 2 | grep -qx "circle area 12.566 calls 1"
	./geo hyp 3 4 | grep -qx "hyp length 5.000 calls 1"

clean:
	rm -f geo lib/*.o lib/*.a src/*.o

.PHONY: test clean
