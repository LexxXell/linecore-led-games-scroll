#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

enum { LINECORE_PCM_FRAMES = 128 };
void linecore_speaker_init(void);
bool linecore_speaker_toggle(void);
void linecore_pcm_rate(unsigned sample_rate);
bool linecore_pcm_read(int16_t* stereo);
void linecore_pcm_init(void);
bool linecore_pcm_available(void);
void linecore_pcm_effect(uint8_t effect);
void linecore_pcm_music(bool enabled);
void linecore_pcm_report(void);

#ifdef __cplusplus
}
#endif
