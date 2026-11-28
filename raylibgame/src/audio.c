#include "audio.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#define SOUND_SAMPLE_RATE 22050u

static float SampleEnvelope(GameSound sound, float time)
{
    switch (sound) {
        case GAME_SOUND_FOOTSTEP: return expf(-time * 26.0f);
        case GAME_SOUND_PUNCH: return expf(-time * 15.0f);
        case GAME_SOUND_BUY: return time < 0.18f ? 1.0f - time * 4.0f : 0.0f;
        case GAME_SOUND_VAPE: return expf(-time * 5.0f);
        case GAME_SOUND_COUGH:
            return (time < 0.18f ? expf(-time * 18.0f) :
                    time > 0.26f && time < 0.48f ?
                    expf(-(time - 0.26f) * 18.0f) : 0.0f);
        case GAME_SOUND_CAR: return sinf(3.14159265f * time / 1.1f);
        case GAME_SOUND_RAIN: return 0.35f;
        case GAME_SOUND_SIREN: return 0.65f;
        default: return 0.0f;
    }
}

static float SampleTone(GameSound sound, float time)
{
    if (sound == GAME_SOUND_BUY) {
        const float frequency = time < 0.08f ? 660.0f : 880.0f;
        return sinf(2.0f * 3.14159265f * frequency * time);
    }
    if (sound == GAME_SOUND_SIREN) {
        const float frequency = 620.0f + 280.0f *
            (0.5f + 0.5f * sinf(2.0f * 3.14159265f * 1.1f * time));
        return sinf(2.0f * 3.14159265f * frequency * time);
    }
    if (sound == GAME_SOUND_CAR) {
        const float frequency = 95.0f + 130.0f * time;
        return sinf(2.0f * 3.14159265f * frequency * time);
    }
    const float frequency = sound == GAME_SOUND_VAPE ? 540.0f :
                            sound == GAME_SOUND_PUNCH ? 92.0f : 115.0f;
    return sinf(2.0f * 3.14159265f * frequency * time);
}

static unsigned int NoiseNext(unsigned int *state)
{
    *state = *state * 1664525u + 1013904223u;
    return *state;
}

static Sound MakeSound(GameSound sound, float duration)
{
    const unsigned int frameCount = (unsigned int)(SOUND_SAMPLE_RATE * duration);
    short *samples = malloc((size_t)frameCount * sizeof(*samples));
    if (samples == NULL) return (Sound){ 0 };

    unsigned int random = 0x7f4a7c15u + (unsigned int)sound * 101u;
    float filteredNoise = 0.0f;
    for (unsigned int frame = 0; frame < frameCount; frame++) {
        const float time = (float)frame / (float)SOUND_SAMPLE_RATE;
        const float white = (float)(NoiseNext(&random) >> 16) / 32767.5f - 1.0f;
        filteredNoise += (white - filteredNoise) *
                         (sound == GAME_SOUND_RAIN ? 0.12f : 0.48f);
        const float envelope = SampleEnvelope(sound, time);
        float sample = SampleTone(sound, time);
        if (sound == GAME_SOUND_FOOTSTEP || sound == GAME_SOUND_PUNCH ||
            sound == GAME_SOUND_CAR || sound == GAME_SOUND_RAIN ||
            sound == GAME_SOUND_COUGH || sound == GAME_SOUND_VAPE) {
            sample = sample * 0.28f + filteredNoise * 0.72f;
        }
        if (sound == GAME_SOUND_RAIN) sample = white * 0.72f + filteredNoise;
        sample *= envelope * 0.48f;
        if (sample > 1.0f) sample = 1.0f;
        if (sample < -1.0f) sample = -1.0f;
        samples[frame] = (short)(sample * 32767.0f);
    }

    Wave wave = { frameCount, SOUND_SAMPLE_RATE, 16, 1, samples };
    const Sound result = LoadSoundFromWave(wave);
    free(samples);
    return result;
}

bool GameAudioInit(GameAudio *audio)
{
    if (audio == NULL) return false;
    memset(audio, 0, sizeof(*audio));
    InitAudioDevice();
    if (!IsAudioDeviceReady()) return false;

    static const float durations[GAME_SOUND_COUNT] = {
        0.22f, 0.42f, 0.22f, 0.55f, 0.55f, 1.1f, 2.4f, 1.8f
    };
    for (int sound = 0; sound < GAME_SOUND_COUNT; sound++) {
        audio->sounds[sound] = MakeSound((GameSound)sound, durations[sound]);
        if (audio->sounds[sound].frameCount == 0) {
            GameAudioUnload(audio);
            return false;
        }
    }
    audio->ready = true;
    return true;
}

void GameAudioPlay(GameAudio *audio, GameSound sound, float volume,
                   float pitch)
{
    if (audio == NULL || !audio->ready ||
        sound < GAME_SOUND_FOOTSTEP || sound >= GAME_SOUND_COUNT) return;
    SetSoundVolume(audio->sounds[sound], volume);
    SetSoundPitch(audio->sounds[sound], pitch);
    PlaySound(audio->sounds[sound]);
}

void GameAudioUpdateAmbience(GameAudio *audio, bool raining, bool policeActive)
{
    if (audio == NULL || !audio->ready) return;
    const Sound rain = audio->sounds[GAME_SOUND_RAIN];
    const Sound siren = audio->sounds[GAME_SOUND_SIREN];
    if (raining) {
        SetSoundVolume(rain, 0.16f);
        if (!IsSoundPlaying(rain)) PlaySound(rain);
    }
    if (policeActive) {
        SetSoundVolume(siren, 0.22f);
        if (!IsSoundPlaying(siren)) PlaySound(siren);
    } else if (IsSoundPlaying(siren)) {
        StopSound(siren);
    }
}

void GameAudioUnload(GameAudio *audio)
{
    if (audio == NULL) return;
    for (int sound = 0; sound < GAME_SOUND_COUNT; sound++) {
        if (audio->sounds[sound].frameCount > 0) {
            UnloadSound(audio->sounds[sound]);
            audio->sounds[sound] = (Sound){ 0 };
        }
    }
    audio->ready = false;
    if (IsAudioDeviceReady()) CloseAudioDevice();
}
