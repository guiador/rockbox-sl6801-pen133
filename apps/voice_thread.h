/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2007 Michael Sevakis
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License
 * as published by the Free Software Foundation; either version 2
 * of the License, or (at your option) any later version.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 ****************************************************************************/
#ifndef VOICE_THREAD_H
#define VOICE_THREAD_H

#include "config.h"
#include <stdint.h>

#ifndef VOICE_PLAY_CALLBACK_DEFINED
#define VOICE_PLAY_CALLBACK_DEFINED
typedef void (*voice_play_callback_t)(const void **start, size_t *size);
#endif

#ifdef HAVE_NO_VOICE
static inline void voice_play_data(const void *start, size_t size,
                                   voice_play_callback_t get_more)
    { (void)start; (void)size; (void)get_more; }
static inline void voice_play_stop(void) {}
static inline void voice_wait(void) {}
static inline bool voice_wait_tmo(long ticks) { (void)ticks; return true; }
static inline void voice_stop(void) {}
static inline void voice_thread_init(void) {}
static inline void voice_thread_kill(void) {}
static inline void voice_set_mixer_level(int percent) { (void)percent; }
#ifdef HAVE_GENNY_TTS
typedef const char *(*voice_tts_next_cb_t)(void);
static inline void voice_play_tts(const char *utf8, voice_tts_next_cb_t get_next)
    { (void)utf8; (void)get_next; }
static inline void voice_play_tone(uint16_t f1, uint16_t dur_ms, uint16_t f2)
    { (void)f1; (void)dur_ms; (void)f2; }
#endif
#ifdef HAVE_PRIORITY_SCHEDULING
static inline void voice_thread_set_priority(int priority) { (void)priority; }
#endif
#else
void voice_play_data(const void *start, size_t size,
                     voice_play_callback_t get_more);
#ifdef HAVE_GENNY_TTS
typedef const char *(*voice_tts_next_cb_t)(void);
void voice_play_tts(const char *utf8, voice_tts_next_cb_t get_next);
void voice_play_tone(uint16_t freq1_hz, uint16_t dur_ms, uint16_t freq2_hz);
#endif
void voice_play_stop(void);

void voice_wait(void);
/* Like voice_wait() but gives up after 'ticks'; false on timeout. */
bool voice_wait_tmo(long ticks);
void voice_stop(void);

void voice_thread_init(void);
void voice_thread_kill(void);

void voice_set_mixer_level(int percent);

#ifdef HAVE_PRIORITY_SCHEDULING
void voice_thread_set_priority(int priority);
#endif
#endif /* HAVE_NO_VOICE */

#endif /* VOICE_THREAD_H */
