CC = gcc
CFLAGS = -O2 -Wall -Wextra
DEPFLAGS = -MMD -MP
BUILD = build
OBJS = $(BUILD)/main.o $(BUILD)/greet.o

greet: $(OBJS)
	$(CC) $(CFLAGS) -o $@ $(OBJS)

$(BUILD)/%.o: src/%.c
	@mkdir -p $(BUILD)
	$(CC) $(CFLAGS) $(DEPFLAGS) -c -o $@ $<

test: greet
	./greet | cmp -s - tests/expected.txt

clean:
	rm -rf $(BUILD) greet

-include $(OBJS:.o=.d)

.PHONY: clean test
