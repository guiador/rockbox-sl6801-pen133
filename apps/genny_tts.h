/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef __GENNY_TTS_H__
#define __GENNY_TTS_H__

#include <stdbool.h>
#include <stdint.h>

#define GENNY_SAMPLE_RATE 11025
#define GENNY_FRAME_SAMPLES 128

enum genny_voice_profile {
    GENNY_VOICE_CRISP = 0,
    GENNY_VOICE_MALE,
    GENNY_VOICE_FEMALE,
    GENNY_VOICE_ROBOT,
    GENNY_VOICE_COUNT
};

struct genny_tts_cfg {
    int rate_pct;      /* 75..250 (100 = 1.0x, 125 default) */
    int pitch_hz;      /* 0 = profile default, else 70..260 Hz */
    int voice_profile; /* enum genny_voice_profile */
    bool seseo;        /* true = 's' for c+e/i, z; false = Castilian 'th' */
};

void genny_tts_init(void);
void genny_tts_set_config(const struct genny_tts_cfg *cfg);
void genny_tts_get_config(struct genny_tts_cfg *cfg);

void genny_tts_start_text(const char *utf8);
void genny_tts_start_tone(uint16_t freq1_hz, uint16_t dur_ms, uint16_t freq2_hz);
void genny_tts_stop(void);

/* Render up to `count` 16 kHz mono int16_t samples; returns samples produced, 0 when finished. */
int genny_tts_render_frame(int16_t *out, int count);
bool genny_tts_is_active(void);

#endif /* __GENNY_TTS_H__ */
