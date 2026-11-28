#include "settings.h"

#include "raylib.h"

#include <stdio.h>

void SettingsDefaults(Settings *settings)
{
    if (settings == NULL) return;

    settings->forwardKey = KEY_W;
    settings->backwardKey = KEY_S;
    settings->leftKey = KEY_A;
    settings->rightKey = KEY_D;
    settings->jumpKey = KEY_SPACE;
    settings->crouchKey = KEY_LEFT_CONTROL;
    settings->showStats = 0;
    settings->graphicsQuality = 0;
}

static void LoadKey(const char *line, const char *name, int *key)
{
    char format[32];
    int value;
    snprintf(format, sizeof(format), "%s=%%d", name);
    if (sscanf(line, format, &value) == 1 && value >= KEY_SPACE &&
        value <= KEY_KB_MENU) {
        *key = value;
    }
}

void SettingsLoad(Settings *settings, const char *path)
{
    if (settings == NULL || path == NULL) return;

    FILE *file = fopen(path, "r");
    if (file == NULL) return;

    int configVersion = 1;
    int savedShowStats = -1;
    int savedGraphicsQuality = -1;
    char line[128];
    while (fgets(line, sizeof(line), file) != NULL) {
        int version;
        if (sscanf(line, "version=%d", &version) == 1 && version > 0) {
            configVersion = version;
        }

        LoadKey(line, "forward", &settings->forwardKey);
        LoadKey(line, "backward", &settings->backwardKey);
        LoadKey(line, "left", &settings->leftKey);
        LoadKey(line, "right", &settings->rightKey);
        LoadKey(line, "jump", &settings->jumpKey);
        LoadKey(line, "crouch", &settings->crouchKey);

        if (sscanf(line, "show_stats=%d", &savedShowStats) == 1) {
            savedShowStats = savedShowStats != 0;
        }
        if (sscanf(line, "graphics_quality=%d", &savedGraphicsQuality) == 1 &&
            (savedGraphicsQuality < 0 || savedGraphicsQuality > 2)) {
            savedGraphicsQuality = -1;
        }
    }

    fclose(file);
    if (configVersion >= 2 && savedShowStats >= 0) {
        settings->showStats = savedShowStats;
    }
    if (configVersion >= 3 && savedGraphicsQuality >= 0) {
        settings->graphicsQuality = savedGraphicsQuality;
    }
    if (configVersion < 4) settings->crouchKey = KEY_LEFT_CONTROL;
}

int SettingsSave(const Settings *settings, const char *path)
{
    if (settings == NULL || path == NULL) return 0;

    char temporaryPath[1024];
    const int pathLength = snprintf(temporaryPath, sizeof(temporaryPath),
                                    "%s.tmp", path);
    if (pathLength < 0 || (size_t)pathLength >= sizeof(temporaryPath)) {
        TraceLog(LOG_ERROR, "Settings path is too long to save");
        return 0;
    }

    FILE *file = fopen(temporaryPath, "w");
    if (file == NULL) {
        TraceLog(LOG_ERROR, "Could not save settings to %s", temporaryPath);
        return 0;
    }

    const int written = fprintf(file,
                                "version=4\nforward=%d\nbackward=%d\nleft=%d\nright=%d\n"
                                "jump=%d\ncrouch=%d\nshow_stats=%d\ngraphics_quality=%d\n",
                                settings->forwardKey, settings->backwardKey,
                                settings->leftKey, settings->rightKey,
                                settings->jumpKey, settings->crouchKey,
                                settings->showStats,
                                settings->graphicsQuality) >= 0;
    const int closed = fclose(file) == 0;
    if (!written || !closed || rename(temporaryPath, path) != 0) {
        remove(temporaryPath);
        TraceLog(LOG_ERROR, "Could not finish saving settings to %s", path);
        return 0;
    }

    return 1;
}
