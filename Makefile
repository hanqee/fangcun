# Minimal prototype build. CUI 1.5.0 amalgamation is pinned in third_party/cui.
CC = clang
CFLAGS = -std=c99 -O2 -Wall -Wextra
CUI = third_party/cui
BUILD = build

ifeq ($(shell uname -s),Darwin)
CUIFLAGS = -x objective-c -fobjc-arc
LDFLAGS += -framework Cocoa -framework QuartzCore -framework OpenGL
else ifeq ($(OS),Windows_NT)
CUIFLAGS =
LDLIBS += -luser32 -lgdi32 -lopengl32 -lshell32 -limm32 -ldwmapi -lcomdlg32 -lole32
else
$(error This prototype Makefile currently supports macOS and Windows only)
endif

.PHONY: all clean
all: $(BUILD)/fangcun

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/cui.o: $(CUI)/cui.c $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) $(CUIFLAGS) -c $(CUI)/cui.c -o $@

$(BUILD)/main.o: src/main.c src/single_file.h $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -c src/main.c -o $@

$(BUILD)/single_file.o: src/single_file.c src/single_file.h src/single_file_win.inc | $(BUILD)
	$(CC) $(CFLAGS) -c src/single_file.c -o $@

$(BUILD)/fangcun: $(BUILD)/main.o $(BUILD)/single_file.o $(BUILD)/cui.o
	$(CC) $^ -o $@ $(LDFLAGS) $(LDLIBS)

clean:
	rm -f $(BUILD)/main.o $(BUILD)/single_file.o $(BUILD)/cui.o $(BUILD)/fangcun $(BUILD)/single_file_test
