#ifndef AUDIO_H
#define AUDIO_H

#include "raylib.h"

#include <stdbool.h>

typedef enum GameSound {
    GAME_SOUND_FOOTSTEP,
    GAME_SOUND_PUNCH,
    GAME_SOUND_BUY,
    GAME_SOUND_VAPE,
    GAME_SOUND_COUGH,
    GAME_SOUND_CAR,
    GAME_SOUND_RAIN,
    GAME_SOUND_SIREN,
    GAME_SOUND_COUNT
} GameSound;

typedef struct GameAudio {
    Sound sounds[GAME_SOUND_COUNT];
    bool ready;
} GameAudio;

bool GameAudioInit(GameAudio *audio);
void GameAudioPlay(GameAudio *audio, GameSound sound, float volume,
                   float pitch);
void GameAudioUpdateAmbience(GameAudio *audio, bool raining, bool policeActive);
void GameAudioUnload(GameAudio *audio);

#endif
