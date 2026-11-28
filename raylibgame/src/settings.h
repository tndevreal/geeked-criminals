#ifndef SETTINGS_H
#define SETTINGS_H

typedef struct Settings {
    int forwardKey;
    int backwardKey;
    int leftKey;
    int rightKey;
    int jumpKey;
    int crouchKey;
    int showStats;
    int graphicsQuality;
} Settings;

void SettingsDefaults(Settings *settings);
void SettingsLoad(Settings *settings, const char *path);
int SettingsSave(const Settings *settings, const char *path);

#endif
