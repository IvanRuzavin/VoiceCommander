/*
 * 16 kHz audio through the MIC board's DA7218 codec: two of its digital
 * microphones in, its headphone jack out.
 */
#ifndef VC_AUDIO_H
#define VC_AUDIO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define AUDIO_RATE 16000

typedef struct { int16_t left, right; } audio_frame_t;

bool audio_init(void);

/* Microphones: copies up to max captured frames, returns the count. */
size_t audio_read(audio_frame_t *frames, size_t max);
void audio_discard(void);
uint32_t audio_overruns(void);

/* Speaker: plays an 8-bit mu-law clip in the background. The clip must stay valid. */
void audio_play(const uint8_t *mulaw, size_t samples);
int16_t mulaw_decode(uint8_t ulaw);
bool audio_playing(void);
/* Headphone gain in dB, -57..+6. */
void audio_set_volume(int db);

uint8_t codec_read(uint8_t reg);
bool codec_write(uint8_t reg, uint8_t value);

#endif
