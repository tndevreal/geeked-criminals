#include "settings.h"

#include "raylib.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    const char *path = "build/test-settings.cfg";
    Settings settings;
    SettingsDefaults(&settings);
    assert(settings.forwardKey == KEY_W);
    assert(settings.backwardKey == KEY_S);
    assert(settings.leftKey == KEY_A);
    assert(settings.rightKey == KEY_D);
    assert(settings.jumpKey == KEY_SPACE);
    assert(settings.crouchKey == KEY_LEFT_CONTROL);
    assert(settings.showStats == 0);
    assert(settings.graphicsQuality == 0);

    settings.forwardKey = KEY_UP;
    settings.jumpKey = KEY_RIGHT_SHIFT;
    settings.crouchKey = KEY_LEFT_ALT;
    settings.showStats = 1;
    settings.graphicsQuality = 2;
    assert(SettingsSave(&settings, path));

    Settings loaded;
    SettingsDefaults(&loaded);
    SettingsLoad(&loaded, path);
    assert(loaded.forwardKey == KEY_UP);
    assert(loaded.jumpKey == KEY_RIGHT_SHIFT);
    assert(loaded.crouchKey == KEY_LEFT_ALT);
    assert(loaded.showStats == 1);
    assert(loaded.graphicsQuality == 2);

    FILE *file = fopen(path, "w");
    assert(file != NULL);
    fputs("forward=9999\nshow_stats=1\ngraphics_quality=2\n", file);
    assert(fclose(file) == 0);
    SettingsDefaults(&loaded);
    SettingsLoad(&loaded, path);
    assert(loaded.forwardKey == KEY_W);
    assert(loaded.crouchKey == KEY_LEFT_CONTROL);
    assert(loaded.showStats == 0);
    assert(loaded.graphicsQuality == 0);

    assert(remove(path) == 0);
    puts("Settings tests passed.");
    return 0;
}
