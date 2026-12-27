CC = gcc
OUT = build
CFLAGS = -O2 -Wall -Wextra -Isrc

$(OUT)/sumfile: $(OUT)/main.o $(OUT)/sum.o
	$(CC) -o $@ $^

$(OUT)/%.o: src/%.c src/sum.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -c -o $@ $<

clean:
	rm -rf ./build ./build-arm64

.PHONY: clean
