# Minimal prototype build. CUI 1.5.0 amalgamation is pinned in third_party/cui.
CROSS ?=
CC = clang
CFLAGS = -std=c99 -O2 -Wall -Wextra
CUI = third_party/cui
BUILD = $(if $(CROSS),build/win,build)
SARASA = SarasaFixedSC-TTF-1.0.44/SarasaFixedSC-Regular.ttf
SARASA_LICENSE = assets/fonts/OFL-Sarasa-Gothic-1.0.44.txt
BUNDLED_FONT = $(BUILD)/assets/fonts/SarasaFixedSC-Regular.ttf
BUNDLED_LICENSE = $(BUILD)/assets/fonts/OFL-Sarasa-Gothic-1.0.44.txt
PKG_DIR = build/pkg/fangcun
DIST_ZIP = dist/fangcun-win.zip

ifeq ($(CROSS),win)
CC = /Users/hanqee/toolchain/llvm-mingw/bin/x86_64-w64-mingw32-clang
CUIFLAGS =
LDFLAGS = -static -mwindows
LDLIBS += -luser32 -lgdi32 -lopengl32 -lshell32 -limm32 -ldwmapi -lcomdlg32 -lole32 -lwinhttp -lwinpthread
else ifeq ($(shell uname -s),Darwin)
CUIFLAGS = -x objective-c -fobjc-arc
LDFLAGS += -framework Cocoa -framework QuartzCore -framework CoreGraphics -framework OpenGL
LDLIBS += -liconv -pthread
else ifeq ($(OS),Windows_NT)
CUIFLAGS =
LDLIBS += -luser32 -lgdi32 -lopengl32 -lshell32 -limm32 -ldwmapi -lcomdlg32 -lole32
else
$(error This prototype Makefile currently supports macOS and Windows only)
endif

.PHONY: all clean package-win
all: $(BUILD)/fangcun$(if $(CROSS),.exe) $(BUNDLED_FONT) $(BUNDLED_LICENSE)

$(BUNDLED_FONT): $(SARASA)
	mkdir -p $(BUILD)/assets/fonts
	cp "$<" "$@"

$(BUNDLED_LICENSE): $(SARASA_LICENSE)
	mkdir -p $(BUILD)/assets/fonts
	cp "$<" "$@"

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/cui.o: $(CUI)/cui.c $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) $(CUIFLAGS) -c $(CUI)/cui.c -o $@

$(BUILD)/main.o: src/main.c src/single_file.h src/ui_settings.h src/project.h src/font_support.h src/shortcuts.h src/toolchain.h src/git.h src/agent.h src/log.h src/workspace_state.h third_party/cjson/cJSON.h $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -Ithird_party/cjson -c src/main.c -o $@

$(BUILD)/single_file.o: src/log.h src/single_file.c src/single_file.h src/single_file_win.inc src/process.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/single_file.c -o $@

$(BUILD)/project.o: src/log.h src/project.c src/project.h src/process.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/project.c -o $@

$(BUILD)/process.o: src/process.c src/process.h src/single_file.h src/log.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/process.c -o $@

$(BUILD)/log.o: src/log.c src/log.h src/process.h src/toolchain.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/log.c -o $@

$(BUILD)/ui_settings.o: src/log.h src/ui_settings.c src/ui_settings.h src/single_file.h src/toolchain.h third_party/cjson/cJSON.h | $(BUILD)
	$(CC) $(CFLAGS) -Ithird_party/cjson -c src/ui_settings.c -o $@

$(BUILD)/font_support.o: src/log.h src/font_support.c src/font_support.h src/single_file.h src/toolchain.h $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -c src/font_support.c -o $@

$(BUILD)/shortcuts.o: src/shortcuts.c src/shortcuts.h $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -c src/shortcuts.c -o $@

$(BUILD)/toolchain.o: src/log.h src/toolchain.c src/toolchain.h src/process.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/toolchain.c -o $@

$(BUILD)/cJSON.o: third_party/cjson/cJSON.c third_party/cjson/cJSON.h third_party/cjson/LICENSE | $(BUILD)
	$(CC) $(CFLAGS) -Ithird_party/cjson -c third_party/cjson/cJSON.c -o $@

$(BUILD)/agent.o: src/log.h src/agent.c src/agent.h src/single_file.h third_party/cjson/cJSON.h | $(BUILD)
	$(CC) $(CFLAGS) $(CUIFLAGS) -Ithird_party/cjson -pthread -c src/agent.c -o $@

$(BUILD)/git.o: src/log.h src/git.c src/git.h src/process.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -pthread -c src/git.c -o $@

$(BUILD)/workspace_state.o: src/workspace_state.c src/workspace_state.h src/single_file.h third_party/cjson/cJSON.h | $(BUILD)
	$(CC) $(CFLAGS) -Ithird_party/cjson -c src/workspace_state.c -o $@

$(BUILD)/fangcun$(if $(CROSS),.exe): $(BUILD)/main.o $(BUILD)/single_file.o $(BUILD)/process.o $(BUILD)/log.o $(BUILD)/project.o $(BUILD)/ui_settings.o $(BUILD)/font_support.o $(BUILD)/shortcuts.o $(BUILD)/toolchain.o $(BUILD)/git.o $(BUILD)/agent.o $(BUILD)/workspace_state.o $(BUILD)/cJSON.o $(BUILD)/cui.o
	$(CC) $^ -o $@ $(LDFLAGS) $(LDLIBS)

clean:
	rm -rf build build/win

# Windows 便携包。输出位置固定：dist/fangcun-win.zip，每次打包覆盖旧包；
# 包内布局与 README 的“构建信息”段在打包时生成，不落回 build/。
package-win:
	$(MAKE) CROSS=win
	rm -rf build/pkg
	mkdir -p dist $(PKG_DIR)/assets/fonts $(PKG_DIR)/config
	cp build/win/fangcun.exe $(PKG_DIR)/
	cp $(SARASA) $(PKG_DIR)/assets/fonts/
	cp $(SARASA_LICENSE) $(PKG_DIR)/assets/fonts/
	cp packaging/win/README.txt $(PKG_DIR)/README.txt
	printf '\n构建信息\n--------\n构建日期：%s\n提交：%s\n' "$$(date '+%Y-%m-%d %H:%M')" "$$(git describe --always --dirty)" >> $(PKG_DIR)/README.txt
	cd $(PKG_DIR) && zip -r -q -X ../../../$(DIST_ZIP) fangcun.exe README.txt assets config
