# ReFlappy - native Linux port of Flappy Bird 1.3 (Android)

APP        := ReFlappy
BUILD_DIR  := build
SRC_DIR    := src
THIRD_DIR  := third_party

CXX        ?= c++
CC         ?= cc
PKG        ?= pkg-config

SDL_CFLAGS := $(shell $(PKG) --cflags sdl3 2>/dev/null)
SDL_LIBS   := $(shell $(PKG) --libs sdl3 2>/dev/null || echo -lSDL3)

CXXFLAGS   ?= -O2
CXXFLAGS   += -std=c++17 -Wall -Wextra -Wpedantic -I$(SRC_DIR) -I$(THIRD_DIR) $(SDL_CFLAGS)
CFLAGS     ?= -O2
CFLAGS     += -w -I$(THIRD_DIR)
LDFLAGS    +=
LDLIBS     += $(SDL_LIBS) -lm

SOURCES    := $(wildcard $(SRC_DIR)/*.cpp)
OBJECTS    := $(patsubst $(SRC_DIR)/%.cpp,$(BUILD_DIR)/%.o,$(SOURCES))
VORBIS_OBJ := $(BUILD_DIR)/stb_vorbis.o

PREFIX     ?= /usr/local
BINDIR     := $(PREFIX)/bin
DATADIR    := $(PREFIX)/share/$(APP)/assets

.PHONY: all run clean install uninstall demo

all: $(BUILD_DIR)/$(APP)

$(BUILD_DIR)/$(APP): $(OBJECTS) $(VORBIS_OBJ)
	$(CXX) $(OBJECTS) $(VORBIS_OBJ) $(LDFLAGS) $(LDLIBS) -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -MMD -MP -c $< -o $@

$(VORBIS_OBJ): $(THIRD_DIR)/stb_vorbis.c | $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

run: all
	./$(BUILD_DIR)/$(APP)

# Quick deterministic screenshots for checking the port against the original.
# Each demo gets its own data directory so high scores do not leak between runs.
demo: all
	rm -rf $(BUILD_DIR)/demo-data
	./$(BUILD_DIR)/$(APP) --demo splash --no-audio --data-dir $(BUILD_DIR)/demo-data/splash --screenshot $(BUILD_DIR)/splash.bmp
	./$(BUILD_DIR)/$(APP) --demo title --no-audio --data-dir $(BUILD_DIR)/demo-data/title --screenshot $(BUILD_DIR)/title.bmp
	./$(BUILD_DIR)/$(APP) --demo ready --no-audio --data-dir $(BUILD_DIR)/demo-data/ready --screenshot $(BUILD_DIR)/ready.bmp
	./$(BUILD_DIR)/$(APP) --demo play --no-audio --seed 3 --data-dir $(BUILD_DIR)/demo-data/play --screenshot $(BUILD_DIR)/play.bmp
	./$(BUILD_DIR)/$(APP) --demo gameover --no-audio --seed 1 --data-dir $(BUILD_DIR)/demo-data/gameover --screenshot $(BUILD_DIR)/gameover.bmp

install: all
	install -d $(DESTDIR)$(BINDIR) $(DESTDIR)$(DATADIR)
	install -m 755 $(BUILD_DIR)/$(APP) $(DESTDIR)$(BINDIR)/$(APP)
	cp -r assets/. $(DESTDIR)$(DATADIR)/

uninstall:
	rm -f $(DESTDIR)$(BINDIR)/$(APP)
	rm -rf $(DESTDIR)$(DATADIR)

clean:
	rm -rf $(BUILD_DIR)

-include $(OBJECTS:.o=.d)
