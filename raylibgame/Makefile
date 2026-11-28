CC ?= cc
CFLAGS ?= -O2
WARNINGS = -Wall -Wextra -Wpedantic
RAYLIB_INCLUDE = -Iinclude
RAYLIB_LIBRARY = lib/libraylib.so.6.2.0
SOURCES = src/main.c src/world.c src/player.c src/settings.c src/renderer.c src/audio.c
GAME = build/geeked-criminals
LEGACY_GAME = build/voxel-frontier
WORLD_TEST = build/test-world
SETTINGS_TEST = build/test-settings

.PHONY: all run test clean

all: $(GAME)

$(GAME): $(SOURCES) src/world.h src/player.h src/settings.h src/renderer.h src/audio.h $(RAYLIB_LIBRARY)
	mkdir -p build
	$(CC) -std=c11 $(CFLAGS) $(WARNINGS) $(RAYLIB_INCLUDE) $(SOURCES) \
		$(RAYLIB_LIBRARY) -lm -Wl,-rpath,'$$ORIGIN/../lib' -o $@

$(WORLD_TEST): tests/test_world.c src/world.c src/world.h
	mkdir -p build
	$(CC) -std=c11 $(CFLAGS) $(WARNINGS) -Isrc tests/test_world.c src/world.c \
		-lm -o $@

$(SETTINGS_TEST): tests/test_settings.c src/settings.c src/settings.h $(RAYLIB_LIBRARY)
	mkdir -p build
	$(CC) -std=c11 $(CFLAGS) $(WARNINGS) $(RAYLIB_INCLUDE) -Isrc \
		tests/test_settings.c src/settings.c $(RAYLIB_LIBRARY) -lm \
		-Wl,-rpath,'$$ORIGIN/../lib' -o $@

run: $(GAME)
	./$(GAME)

test: $(WORLD_TEST) $(SETTINGS_TEST)
	./$(WORLD_TEST)
	./$(SETTINGS_TEST)

clean:
	rm -f $(GAME) $(LEGACY_GAME) $(WORLD_TEST) $(SETTINGS_TEST)
