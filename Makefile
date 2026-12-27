TARGET ?= native

ifeq ($(TARGET),win64)
  CXX ?= g++
  WINDRES ?= windres
  PKG_CONFIG ?= pkg-config
  CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -MMD -MP
  WIN_SDL2_DIR := third_party/sdl2-mingw/x86_64-w64-mingw32
  ifneq ($(wildcard $(WIN_SDL2_DIR)/include/SDL2/SDL.h),)
    SDL2_CFLAGS := -I$(WIN_SDL2_DIR)/include -I$(WIN_SDL2_DIR)/include/SDL2 -Dmain=SDL_main
    SDL2_LIBS := -L$(WIN_SDL2_DIR)/lib -lmingw32 -lSDL2main -lSDL2
  else
    SDL2_CFLAGS := $(shell $(PKG_CONFIG) --cflags sdl2 2>/dev/null || echo "-Dmain=SDL_main")
    SDL2_LIBS := $(shell $(PKG_CONFIG) --libs sdl2 2>/dev/null || echo "-lmingw32 -lSDL2main -lSDL2")
  endif
  PNG_CFLAGS := $(shell $(PKG_CONFIG) --cflags libpng16 2>/dev/null)
  PNG_LIBS := $(shell $(PKG_CONFIG) --libs libpng16 2>/dev/null || echo "-lpng16")
  INCLUDES := -Iinclude -Ithird_party/libretro -Ithird_party/imgui -Ithird_party/imgui/backends -Ithird_party/audio $(SDL2_CFLAGS) $(PNG_CFLAGS)
  LDFLAGS := $(SDL2_LIBS) $(PNG_LIBS) -lz -lopengl32 -lcomdlg32 -lole32 -luuid -lshell32 -lwinmm -mwindows
  BUILD_DIR := build/win64
  OUT_TARGET := BlueEmulator.exe
  RES_OBJ := $(BUILD_DIR)/assets/blue_emulator_res.o
else
  CXX ?= g++
  CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wno-unused-parameter -MMD -MP

  IMGUI_DIR := third_party/imgui
  LIBRETRO_INC := third_party/libretro

  # Use system sdl2 via pkg-config when available, otherwise use local vendored headers + runtime lib.
  HAS_SYS_SDL2 := $(shell pkg-config --exists sdl2 2>/dev/null && echo 1 || echo 0)
  ifeq ($(HAS_SYS_SDL2),1)
    SDL2_CFLAGS := $(shell pkg-config --cflags sdl2)
    SDL2_LIBS := $(shell pkg-config --libs sdl2)
  else
    SDL2_CFLAGS := -Ithird_party/sdl2/include -Ithird_party/sdl2/include/SDL2
    SDL2_LIBS := -Lthird_party/sdl2/lib -Wl,-rpath,'$$ORIGIN/third_party/sdl2/lib' -lSDL2
  endif

  HAS_PNG16 := $(shell pkg-config --exists libpng16 2>/dev/null && echo 1 || echo 0)
  ifeq ($(HAS_PNG16),1)
    PNG_CFLAGS := $(shell pkg-config --cflags libpng16)
    PNG_LIBS := $(shell pkg-config --libs libpng16)
  else
    PNG_CFLAGS := -I/usr/include/libpng16
    PNG_LIBS := -lpng16
  endif

  INCLUDES := -Iinclude -I$(LIBRETRO_INC) -I$(IMGUI_DIR) -I$(IMGUI_DIR)/backends -Ithird_party/audio $(SDL2_CFLAGS) $(PNG_CFLAGS)
  LDFLAGS := $(SDL2_LIBS) $(PNG_LIBS) -lz -lGL -ldl -lpthread
  BUILD_DIR := build
  OUT_TARGET := blue_emulator
  RES_OBJ :=
endif

IMGUI_DIR := third_party/imgui

APP_SRCS := \
	src/main.cpp \
	src/config.cpp \
	src/gl_renderer.cpp \
	src/libretro_host.cpp \
	src/input_audio.cpp \
	src/psp_iso_reader.cpp \
	src/overlay_ui.cpp \
	src/launcher_ui.cpp

IMGUI_SRCS := \
	$(IMGUI_DIR)/imgui.cpp \
	$(IMGUI_DIR)/imgui_draw.cpp \
	$(IMGUI_DIR)/imgui_tables.cpp \
	$(IMGUI_DIR)/imgui_widgets.cpp \
	$(IMGUI_DIR)/backends/imgui_impl_sdl2.cpp \
	$(IMGUI_DIR)/backends/imgui_impl_opengl3.cpp

OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(APP_SRCS) $(IMGUI_SRCS))
DEPS := $(OBJS:.o=.d)

all: $(OUT_TARGET)

$(OUT_TARGET): $(OBJS) $(RES_OBJ)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/assets/blue_emulator_res.o: assets/blue_emulator.rc assets/icon.ico
	@mkdir -p $(dir $@)
	$(WINDRES) $< -O coff -o $@

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

-include $(DEPS)

clean:
	rm -rf build $(OUT_TARGET) BlueEmulator.exe

deb:
	$(MAKE) TARGET=native all
	./scripts/build_deb.sh

appimage:
	$(MAKE) TARGET=native all
	./scripts/build_appimage.sh

win64:
	./scripts/build_win64.sh

docs:
	./scripts/build_docs.sh

.PHONY: all clean deb appimage win64 docs
