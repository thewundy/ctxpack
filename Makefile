ifeq ($(origin CC),default)
    CC := gcc
endif
CFLAGS  := -std=c11 -Wall -Wextra -Werror -O2 -Isrc
LDFLAGS :=

SRCS := src/buf.c src/cli.c src/glob.c src/text.c src/fs.c src/fmt.c src/stats.c src/clip.c
MAIN := src/main.c
TEST := tests/test_main.c

PRACTICE_SRCS := practice/01_tree_render.c practice/02_glob_match.c practice/03_utf8_check.c practice/test_practice.c

ifeq ($(OS),Windows_NT)
    SHELL           := cmd.exe
    TARGET          := ctxpack.exe
    TEST_TARGET     := ctxpack_tests.exe
    TEST_RUN        := .\ctxpack_tests.exe
    PRACTICE_TARGET := practice_tests.exe
    CFLAGS          += -D__USE_MINGW_ANSI_STDIO=1
    LDFLAGS         += -luser32 -lshell32
    RM              := del /Q
else
    TARGET          := ctxpack
    TEST_TARGET     := ctxpack_tests
    TEST_RUN        := ./ctxpack_tests
    PRACTICE_TARGET := practice_tests
    RM              := rm -f
endif

.PHONY: all release debug test practice-build clean

all: $(TARGET)

release: CFLAGS += -s
release: clean $(TARGET)

debug: CFLAGS := -std=c11 -Wall -Wextra -Werror -g -O0 -Isrc
ifeq ($(OS),Windows_NT)
debug: CFLAGS += -D__USE_MINGW_ANSI_STDIO=1
endif
debug: $(TARGET)

$(TARGET): $(SRCS) $(MAIN)
	$(CC) $(CFLAGS) $(SRCS) $(MAIN) -o $@ $(LDFLAGS)

$(TEST_TARGET): $(SRCS) $(TEST)
	$(CC) $(CFLAGS) $(SRCS) $(TEST) -o $@ $(LDFLAGS)

test: $(TEST_TARGET)
	$(TEST_RUN)

practice-build: $(PRACTICE_SRCS)
	$(CC) -std=c11 -Wall -Wextra -Werror -Ipractice $(PRACTICE_SRCS) -o $(PRACTICE_TARGET)

clean:
ifeq ($(OS),Windows_NT)
	@if exist $(TARGET) $(RM) $(TARGET)
	@if exist $(TEST_TARGET) $(RM) $(TEST_TARGET)
	@if exist $(PRACTICE_TARGET) $(RM) $(PRACTICE_TARGET)
else
	$(RM) $(TARGET) $(TEST_TARGET) $(PRACTICE_TARGET)
endif
