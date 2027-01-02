# Minimal prototype build. CUI 1.5.0 amalgamation is pinned in third_party/cui.
CROSS ?=
LLVM_MINGW ?= /Users/hanqee/toolchain/llvm-mingw
WINARCH ?= x86_64
WIN_CRT ?= msvcrt
# Agent 后端：self＝自研 src/agent.c；adam＝src/agent_adam.c＋vendor 的 Adam。
# 本机（macOS）默认 adam；Windows 尚未过决策 0002 门禁③（curl＋mbedTLS 交叉构建），
# CROSS=win 未显式指定后端时固定 self，显式要 adam 则报错。
# 注意：?＝ 之后 origin 变成 file，判断“用户是否指定”必须在看默认值之前记录。
FC_BACKEND_ORIGIN := $(origin AGENT_BACKEND)
AGENT_BACKEND ?= adam
ifeq ($(CROSS),win)
ifeq ($(FC_BACKEND_ORIGIN),undefined)
AGENT_BACKEND := self
else ifeq ($(AGENT_BACKEND),adam)
$(error AGENT_BACKEND=adam 暂不支持 Windows（决策 0002 门禁③ curl＋mbedTLS 交叉构建未过），CROSS=win 请用自研后端)
endif
endif
CC = clang
CFLAGS = -std=c99 -O2 -Wall -Wextra -DFC_VERSION_STRING=\"$(FC_VERSION)\"
CUI = third_party/cui
ADAM = third_party/adam
# libvterm vendor（0123 内嵌终端；记账见 third_party/libvterm/UPSTREAM.md）
LV = third_party/libvterm
LV_SRCS = vterm parser state screen pen keyboard mouse unicode encoding
LV_OBJS = $(LV_SRCS:%=$(BUILD)/libvterm/%.o)

# Adam vendor 源集与开关（与门禁① Spike 验证集一致；仅 AGENT_BACKEND=adam 使用）
ADAM_CORE = arena adam adam_json adam_http adam_stream adam_voice adam_audio \
            adam_session adam_local adam_stt_local adam_memory adam_evolve \
            adam_research adam_tools adam_cache
ADAM_M = adam_net_apple adam_tts_system
ADAM_VEC = sqlite-vector distance-cpu distance-neon distance-avx2 distance-avx512 distance-sse2 distance-rvv
ADAM_MEM = sqlite-memory dbmem-utils dbmem-parser dbmem-search md4c
ADAM_CFLAGS = -std=gnu11 -O2 -D_POSIX_C_SOURCE=200809L -D_GNU_SOURCE -D_DARWIN_C_SOURCE=1 \
              -DADAM_NO_LOCAL -DADAM_NO_VOICE -DADAM_NO_CURL -DADAM_NO_SHELL -DADAM_NO_FILESYSTEM
ADAM_INC = -I$(ADAM)/src -I$(ADAM)/modules/sqlite -I$(ADAM)/modules/sqlite-memory/src \
           -I$(ADAM)/modules/sqlite-vector/src -I$(ADAM)/modules/sqlite-vector/libs
ADAM_EXT = -DSQLITE_CORE -DDBMEM_OMIT_REMOTE_ENGINE -DDBMEM_OMIT_LOCAL_ENGINE
# vendor 第三方源不套用本项目 -Wall -Wextra 门槛，单独静默编译
ADAMW = -w
ADAM_OBJS = $(ADAM_CORE:%=$(BUILD)/adam/%.o) $(ADAM_M:%=$(BUILD)/adam/%.o) \
            $(BUILD)/adam/sqlite3.o $(ADAM_VEC:%=$(BUILD)/adam/vec_%.o) $(ADAM_MEM:%=$(BUILD)/adam/mem_%.o)
AGENT_OBJS = $(if $(filter adam,$(AGENT_BACKEND)),$(BUILD)/agent_adam.o $(ADAM_OBJS),$(BUILD)/agent.o)
ADAM_LIBS = $(if $(filter adam,$(AGENT_BACKEND)),-framework Foundation -framework AVFoundation \
            -framework CoreAudio -framework AudioToolbox -framework Security \
            -framework SystemConfiguration -lz)
BUILD = $(if $(CROSS),build/win$(if $(filter i686,$(WINARCH)),-i686),build)
SARASA = SarasaFixedSC-TTF-1.0.44/SarasaFixedSC-Regular.ttf
SARASA_LICENSE = assets/fonts/OFL-Sarasa-Gothic-1.0.44.txt
BUNDLED_FONT = $(BUILD)/assets/fonts/SarasaFixedSC-Regular.ttf
BUNDLED_LICENSE = $(BUILD)/assets/fonts/OFL-Sarasa-Gothic-1.0.44.txt
PKG_DIR = build/pkg/fangcun
# 版本唯一真源：仓库根 VERSION 文件；功能规划全部完成前一律 alpha（见 tasks/0089）。
FC_VERSION := $(shell cat VERSION 2>/dev/null || echo v0.1.1-alpha)
WINARCH_TAG := $(if $(filter i686,$(WINARCH)),x86,x64)
# 打包输出固定 dist/（gitignored），命名对齐 docs/decisions/0005 §十三 发布矩阵。
DIST_ZIP = dist/fangcun-win-$(WINARCH_TAG)-light-$(FC_VERSION).zip

ifeq ($(CROSS),win)
CC = $(LLVM_MINGW)/bin/$(WINARCH)-w64-mingw32-clang
CUIFLAGS =
WIN_BRIDGE = $(BUILD)/fc_chrome_win32.o
LDFLAGS = -static -mwindows -Wl,--stack,8388608
# WIN_CRT=msvcrt：绕开 llvm-mingw 默认的 UCRT 链接（api-ms-win-crt-* 在裸 Win7 缺失），
# 手工给 mingw-w64 的 msvcrt 启动件与导入库，产物只依赖 KERNEL32/msvcrt 等系统 DLL。
ifeq ($(WIN_CRT),msvcrt)
WIN_SYSROOT = $(LLVM_MINGW)/$(WINARCH)-w64-mingw32
WIN_BUILTINS = $(shell $(CC) -print-file-name=libclang_rt.builtins-$(if $(filter i686,$(WINARCH)),i386,x86_64).a)
WIN_STARTUP = $(WIN_SYSROOT)/lib/crt2.o
LDFLAGS += -nostdlib
LDLIBS += $(WIN_STARTUP) $(WIN_SYSROOT)/lib/libmingw32.a $(WIN_SYSROOT)/lib/libmoldname.a \
          $(WIN_SYSROOT)/lib/libmingwex.a $(WIN_SYSROOT)/lib/libmsvcrt-os.a $(WIN_BUILTINS) \
          -lkernel32 -ladvapi32
endif
LDLIBS += -luser32 -lgdi32 -lopengl32 -lshell32 -limm32 -ldwmapi -lcomdlg32 -lole32 -lwinhttp -lwinpthread -lcrypt32
else ifeq ($(shell uname -s),Darwin)
CUIFLAGS = -x objective-c -fobjc-arc
MAC_BRIDGE = $(BUILD)/fc_chrome_macos.o
LDFLAGS += -framework Cocoa -framework QuartzCore -framework CoreGraphics -framework OpenGL -framework CoreFoundation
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

$(BUILD)/main.o: src/main.c src/single_file.h src/ui_settings.h src/i18n.h src/i18n_keys.inl src/project.h src/font_support.h src/shortcuts.h src/fc_chrome.h src/debug_ui.h src/terminal.h src/debugger.h src/stl_render.h src/toolchain.h src/toolkit.h src/edition.h src/git.h src/agent.h src/log.h src/workspace_state.h src/workspace_files.h third_party/cjson/cJSON.h $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -Ithird_party/cjson -c src/main.c -o $@

$(BUILD)/single_file.o: src/log.h src/single_file.c src/single_file.h src/single_file_win.inc src/process.h src/i18n.h src/i18n_keys.inl | $(BUILD)
	$(CC) $(CFLAGS) -c src/single_file.c -o $@

$(BUILD)/project.o: src/log.h src/project.c src/project.h src/process.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/project.c -o $@

$(BUILD)/process.o: src/process.c src/process.h src/single_file.h src/log.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/process.c -o $@

$(BUILD)/log.o: src/log.c src/log.h src/process.h src/toolchain.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/log.c -o $@

$(BUILD)/ui_settings.o: src/log.h src/ui_settings.c src/ui_settings.h src/i18n.h src/i18n_keys.inl src/single_file.h src/toolchain.h third_party/cjson/cJSON.h | $(BUILD)
	$(CC) $(CFLAGS) -Ithird_party/cjson -c src/ui_settings.c -o $@

$(BUILD)/i18n.o: src/i18n.c src/i18n.h src/i18n_keys.inl src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/i18n.c -o $@

$(BUILD)/i18n_zh.o: src/i18n_zh.c src/i18n.h src/i18n_keys.inl src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/i18n_zh.c -o $@

$(BUILD)/i18n_en.o: src/i18n_en.c src/i18n.h src/i18n_keys.inl src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/i18n_en.c -o $@

$(BUILD)/font_support.o: src/log.h src/font_support.c src/font_support.h src/single_file.h src/toolchain.h $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -c src/font_support.c -o $@

$(BUILD)/shortcuts.o: src/shortcuts.c src/shortcuts.h $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -c src/shortcuts.c -o $@

$(BUILD)/fc_chrome.o: src/fc_chrome.c src/fc_chrome.h src/i18n.h src/shortcuts.h $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -c src/fc_chrome.c -o $@

# 0129（0009 阶段1）：macOS 系统菜单栏桥接，仅本机 macOS 构建参与链接（CROSS=win 排除）。
$(BUILD)/fc_chrome_macos.o: src/fc_chrome_macos.m src/fc_chrome.h src/i18n.h src/shortcuts.h | $(BUILD)
	$(CC) $(CFLAGS) $(CUIFLAGS) -I$(CUI) -c src/fc_chrome_macos.m -o $@
$(BUILD)/fc_chrome_win32.o: src/fc_chrome_win32.c src/fc_chrome.h src/i18n.h src/shortcuts.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -c src/fc_chrome_win32.c -o $@

$(BUILD)/toolchain.o: src/log.h src/toolchain.c src/toolchain.h src/toolkit.h src/process.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/toolchain.c -o $@

$(BUILD)/toolkit.o: src/toolkit.c src/toolkit.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/toolkit.c -o $@

$(BUILD)/mi_parse.o: src/mi_parse.c src/mi_parse.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/mi_parse.c -o $@

$(BUILD)/debugger.o: src/debugger.c src/debugger.h src/mi_parse.h src/process.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/debugger.c -o $@

$(BUILD)/stl_render.o: src/stl_render.c src/stl_render.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/stl_render.c -o $@

$(BUILD)/debug_ui.o: src/debug_ui.c src/debug_ui.h src/debugger.h src/stl_render.h src/i18n.h src/i18n_keys.inl src/single_file.h $(CUI)/cui.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -pthread -c src/debug_ui.c -o $@

$(BUILD)/libvterm/%.o: $(LV)/src/%.c | $(BUILD)
	mkdir -p $(BUILD)/libvterm
	$(CC) -std=c99 -O2 -w -I$(LV)/include -I$(LV)/src -c $< -o $@

$(BUILD)/terminal.o: src/terminal.c src/terminal.h $(LV)/include/vterm.h src/single_file.h src/process.h | $(BUILD)
	$(CC) $(CFLAGS) -I$(CUI) -I$(LV)/include -pthread -c src/terminal.c -o $@

$(BUILD)/edition.o: src/edition.c src/edition.h src/toolkit.h src/single_file.h src/sha256.h third_party/cjson/cJSON.h | $(BUILD)
	$(CC) $(CFLAGS) -Ithird_party/cjson -c src/edition.c -o $@

$(BUILD)/sha256.o: src/sha256.c src/sha256.h src/process.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/sha256.c -o $@

$(BUILD)/cJSON.o: third_party/cjson/cJSON.c third_party/cjson/cJSON.h third_party/cjson/LICENSE | $(BUILD)
	$(CC) $(CFLAGS) -Ithird_party/cjson -c third_party/cjson/cJSON.c -o $@

$(BUILD)/agent.o: src/log.h src/agent.c src/agent.h src/single_file.h third_party/cjson/cJSON.h | $(BUILD)
	$(CC) $(CFLAGS) $(CUIFLAGS) -Ithird_party/cjson -pthread -c src/agent.c -o $@

# Adam 后端适配层＋vendor 对象（AGENT_BACKEND=adam）
$(BUILD)/agent_adam.o: src/agent_adam.c src/agent.h src/single_file.h $(ADAM)/src/adam.h $(ADAM)/src/arena.h | $(BUILD)
	$(CC) $(ADAM_CFLAGS) $(ADAM_INC) -Wall -Wextra -Isrc -Ithird_party/cjson -c src/agent_adam.c -o $@

$(BUILD)/adam/%.o: $(ADAM)/src/%.c | $(BUILD)
	mkdir -p $(BUILD)/adam
	$(CC) $(ADAM_CFLAGS) $(ADAMW) $(ADAM_INC) -c $< -o $@

$(BUILD)/adam/%.o: $(ADAM)/src/%.m | $(BUILD)
	mkdir -p $(BUILD)/adam
	$(CC) $(ADAM_CFLAGS) $(ADAMW) $(ADAM_INC) -c $< -o $@

$(BUILD)/adam/sqlite3.o: $(ADAM)/modules/sqlite/sqlite3.c | $(BUILD)
	mkdir -p $(BUILD)/adam
	$(CC) -O2 $(ADAMW) -I$(ADAM)/modules/sqlite -c $< -o $@

$(BUILD)/adam/vec_%.o: $(ADAM)/modules/sqlite-vector/src/%.c | $(BUILD)
	mkdir -p $(BUILD)/adam
	$(CC) $(ADAM_CFLAGS) $(ADAM_EXT) $(ADAMW) $(ADAM_INC) -c $< -o $@

$(BUILD)/adam/mem_%.o: $(ADAM)/modules/sqlite-memory/src/%.c | $(BUILD)
	mkdir -p $(BUILD)/adam
	$(CC) $(ADAM_CFLAGS) $(ADAM_EXT) $(ADAMW) $(ADAM_INC) -c $< -o $@

$(BUILD)/git.o: src/log.h src/git.c src/git.h src/process.h src/single_file.h | $(BUILD)
	$(CC) $(CFLAGS) -pthread -c src/git.c -o $@

$(BUILD)/workspace_state.o: src/workspace_state.c src/workspace_state.h src/single_file.h third_party/cjson/cJSON.h | $(BUILD)
	$(CC) $(CFLAGS) -Ithird_party/cjson -c src/workspace_state.c -o $@

$(BUILD)/workspace_files.o: src/workspace_files.c src/workspace_files.h src/single_file.h src/process.h src/log.h | $(BUILD)
	$(CC) $(CFLAGS) -c src/workspace_files.c -o $@

$(BUILD)/fangcun$(if $(CROSS),.exe): $(BUILD)/main.o $(BUILD)/single_file.o $(BUILD)/process.o $(BUILD)/log.o $(BUILD)/project.o $(BUILD)/ui_settings.o $(BUILD)/i18n.o $(BUILD)/i18n_zh.o $(BUILD)/i18n_en.o $(BUILD)/font_support.o $(BUILD)/shortcuts.o $(BUILD)/fc_chrome.o $(BUILD)/toolchain.o $(BUILD)/toolkit.o $(BUILD)/mi_parse.o $(BUILD)/debugger.o $(BUILD)/stl_render.o $(BUILD)/debug_ui.o $(BUILD)/terminal.o $(LV_OBJS) $(BUILD)/edition.o $(BUILD)/sha256.o $(BUILD)/git.o $(AGENT_OBJS) $(BUILD)/workspace_state.o $(BUILD)/workspace_files.o $(BUILD)/cJSON.o $(BUILD)/cui.o $(if $(CROSS),$(WIN_BRIDGE),$(MAC_BRIDGE))
	$(CC) $^ -o $@ $(LDFLAGS) $(LDLIBS) $(ADAM_LIBS)

clean:
	rm -rf build build/win

WINARCH_LABEL := $(if $(filter i686,$(WINARCH)),x86（32 位）,x86-64)

# Windows 便携包（轻量版）。输出位置固定：dist/fangcun-win-<arch>-light-<VERSION>.zip，
# 每次打包覆盖旧包；包内布局与 README 的“构建信息”段在打包时生成，不落回 build/。
package-win:
	$(MAKE) CROSS=win
	rm -rf build/pkg
	mkdir -p dist $(PKG_DIR)/assets/fonts $(PKG_DIR)/config
	cp build/win$(if $(filter i686,$(WINARCH)),-i686)/fangcun.exe $(PKG_DIR)/
	cp $(SARASA) $(PKG_DIR)/assets/fonts/
	cp $(SARASA_LICENSE) $(PKG_DIR)/assets/fonts/
	cp packaging/win/README.txt $(PKG_DIR)/README.txt
	sed 's/- 本包为 x86-64 构建，/- 本包为 $(WINARCH_LABEL) 构建，/' $(PKG_DIR)/README.txt > $(PKG_DIR)/README.txt.tmp && mv $(PKG_DIR)/README.txt.tmp $(PKG_DIR)/README.txt
	printf '\n构建信息\n--------\n版本：%s\n构建日期：%s\n提交：%s\n' "$(FC_VERSION)" "$$(date '+%Y-%m-%d %H:%M')" "$$(git describe --always --dirty)" >> $(PKG_DIR)/README.txt
	rm -f $(DIST_ZIP)
	cd build/pkg && zip -r -q -X ../../$(DIST_ZIP) fangcun
