# make: build for this machine; make test: build and run the tests; sh build.sh TARGET: any other system
NAME = @NAME@
OUT ?= dist/native
EXE ?=
CFLAGS ?= -O2 -g
override CFLAGS += -std=c11 -Wall -Wextra -Isrc -MMD -MP $(XCFLAGS)
LIB_SRC = src/platform.c
LIB_OBJ = $(LIB_SRC:%.c=$(OUT)/obj/%.o)

all: $(OUT)/$(NAME)$(EXE)

$(OUT)/$(NAME)$(EXE): $(OUT)/obj/src/main.o $(LIB_OBJ)
	$(CC) -o $@ $^ $(LDFLAGS) $(XLDFLAGS) $(LDLIBS)

$(OUT)/test_platform$(EXE): $(OUT)/obj/tests/test_platform.o $(LIB_OBJ)
	$(CC) -o $@ $^ $(LDFLAGS) $(XLDFLAGS) $(LDLIBS)

$(OUT)/obj/%.o: %.c
	@mkdir -p $(@D)
	$(CC) $(CFLAGS) -c -o $@ $<

test: $(OUT)/test_platform$(EXE)
	./$(OUT)/test_platform$(EXE)

clean:
	rm -rf ./dist

-include $(OUT)/obj/src/main.d $(LIB_OBJ:.o=.d) $(OUT)/obj/tests/test_platform.d
.PHONY: all test clean
