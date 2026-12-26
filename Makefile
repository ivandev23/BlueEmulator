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

BUILD_DIR := build
OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(APP_SRCS) $(IMGUI_SRCS))
DEPS := $(OBJS:.o=.d)
TARGET := blue_emulator

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CXX) $(CXXFLAGS) -o $@ $^ $(LDFLAGS)

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

-include $(DEPS)

clean:
	rm -rf $(BUILD_DIR) $(TARGET)

deb: $(TARGET)
	./scripts/build_deb.sh

.PHONY: all clean deb
