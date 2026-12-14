/***************************************************************************
 *             __________               __   ___.
 *   Open      \______   \ ____   ____ |  | _\_ |__   _______  ___
 *   Source     |       _//  _ \_/ ___\|  |/ /| __ \ /  _ \  \/  /
 *   Jukebox    |    |   (  <_> )  \___|    < | \_\ (  <_> > <  <
 *   Firmware   |____|_  /\____/ \___  >__|_ \|___  /\____/__/\_ \
 *                     \/            \/     \/    \/            \/
 *
 * Copyright (C) 2002 Gilles Roux
 *               2003 Garrett Derner
 *               2010 Yoshihisa Uchida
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
#include "plugin.h"
#include "tv_bookmark.h"
#include "tv_display.h"
#include "tv_preferences.h"
#include "tv_screen_pos.h"
#include "tv_text_reader.h"
#include "tv_window.h"

static int window_width;
static int window_columns;
static int display_lines;

static int cur_window;
static int cur_column;

#ifdef HAVE_GENNY_TTS
#define TV_SPEAK_BUF_SIZE 768
static char tv_speak_buf[TV_SPEAK_BUF_SIZE];
static char tv_last_spoken[TV_SPEAK_BUF_SIZE];
static bool tv_speech_muted = false;
static bool tv_force_speak = false;
static bool tv_first_page = true;

static void tv_append_line_speech(char *dst, size_t cap, size_t *pos,
                                   const unsigned char *line)
{
    size_t len = line ? rb->strlen((const char *)line) : 0;
    while (len > 0 && (line[len - 1] == ' ' || line[len - 1] == '\t' ||
                       line[len - 1] == '\r' || line[len - 1] == '\n'))
        len--;

    if (len == 0)
    {
        if (*pos > 0 && *pos + 2 < cap)
        {
            char prev = dst[*pos - 1];
            if (prev != '.' && prev != ',' && prev != ';' &&
                prev != ':' && prev != '!' && prev != '?')
                dst[(*pos)++] = '.';
            if (dst[*pos - 1] != ' ')
                dst[(*pos)++] = ' ';
        }
        return;
    }

    if (*pos > 0 && *pos + 1 < cap && dst[*pos - 1] != ' ')
        dst[(*pos)++] = ' ';

    bool prev_space = (*pos == 0 || dst[*pos - 1] == ' ');
    for (size_t i = 0; i < len && *pos + 1 < cap; i++)
    {
        unsigned char c = line[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n')
        {
            if (!prev_space)
            {
                dst[(*pos)++] = ' ';
                prev_space = true;
            }
        }
        else
        {
            dst[(*pos)++] = (char)c;
            prev_space = false;
        }
    }
    dst[*pos] = '\0';
}

static size_t tv_utf8_count(const char *s, size_t len)
{
    size_t count = 0;
    for (size_t i = 0; i < len; i++)
        if (((unsigned char)s[i] & 0xc0u) != 0x80u)
            count++;
    return count;
}

static void tv_speak_buffer(const char *text, bool enqueue_first)
{
    if (!rb->global_settings->talk_menu || !text || !*text)
        return;

    if (!enqueue_first)
        rb->talk_force_shutup();

    const char *p = text;
    int chunk_idx = 0;
    while (*p && chunk_idx < 12)
    {
        while (*p == ' ')
            p++;
        if (!*p)
            break;

        size_t rem = rb->strlen(p);
        size_t take = rem;
        if (take > 135)
        {
            take = 135;
            while (take > 0 && (((unsigned char)p[take] & 0xc0u) == 0x80u))
                take--;
            if (take == 0)
                take = 135;

            size_t best = 0;
            for (size_t i = 24; i < take; i++)
            {
                if (p[i] == ' ')
                {
                    char prev = p[i - 1];
                    if (prev == '.' || prev == '!' || prev == '?' ||
                        prev == ';' || prev == ',')
                        best = i + 1;
                    else if (best == 0 || best < 24 ||
                             (p[best - 2] != '.' && p[best - 2] != '!' &&
                              p[best - 2] != '?'))
                        best = i;
                }
            }
            if (best >= 24)
                take = best;
        }

        while (take > 0 && p[take - 1] == ' ')
            take--;

        if (take > 0)
        {
            char chunk[140];
            if (take >= sizeof(chunk) - 1)
                take = sizeof(chunk) - 2;
            rb->memcpy(chunk, p, take);
            if (tv_utf8_count(chunk, take) == 1 && take + 1 < sizeof(chunk))
                chunk[take++] = ' ';
            chunk[take] = '\0';
            rb->talk_spell(chunk, enqueue_first || chunk_idx > 0);
            chunk_idx++;
        }

        p += take;
        while (*p == ' ')
            p++;
    }
}

void tv_toggle_speech(void)
{
    tv_speech_muted = !tv_speech_muted;
    if (tv_speech_muted)
        rb->talk_force_shutup();
    else
        tv_speak_buffer(tv_last_spoken, false);
}

void tv_stop_speech(void)
{
    rb->talk_force_shutup();
}

void tv_force_respeak(void)
{
    tv_speech_muted = false;
    tv_force_speak = true;
}
#endif

static void tv_draw_bookmarks(const struct tv_screen_pos *top_pos)
{
    struct tv_screen_pos bookmarks[TV_MAX_BOOKMARKS];
    int disp_bookmarks[TV_MAX_BOOKMARKS];
    int count = tv_get_bookmark_positions(bookmarks);
    int disp_count = 0;
    int line;

    while (count--)
    {
        line = (bookmarks[count].page - top_pos->page) * display_lines
                                      + (bookmarks[count].line - top_pos->line);
        if (line >= 0 && line < display_lines)
            disp_bookmarks[disp_count++] = line;
    }

    tv_show_bookmarks(disp_bookmarks, disp_count);
}

void tv_update_sbs_title(void)
{
    if (tv_set_sbs_title())
        rb->send_event(GUI_EVENT_ACTIONREDRAW, (void*)1);
}

void tv_draw_window(void)
{
    struct tv_screen_pos pos;
    const unsigned char *text_buf;
    int line;
    int size = 0;

    tv_copy_screen_pos(&pos);

    tv_start_display();

    tv_read_start(cur_window, (cur_column > 0));

#ifdef HAVE_GENNY_TTS
    size_t speak_pos = 0;
    tv_speak_buf[0] = '\0';
#endif

    for (line = 0; line < display_lines; line++)
    {
        if (!tv_get_next_line(&text_buf))
            break;

        tv_draw_text(line, text_buf, cur_column);
#ifdef HAVE_GENNY_TTS
        tv_append_line_speech(tv_speak_buf, sizeof(tv_speak_buf), &speak_pos,
                              text_buf);
#endif
    }

    size = tv_read_end();

    tv_draw_bookmarks(&pos);

    tv_update_extra(cur_window, cur_column, &pos, size);

    tv_end_display();

#ifdef HAVE_GENNY_TTS
    while (speak_pos > 0 && tv_speak_buf[speak_pos - 1] == ' ')
        tv_speak_buf[--speak_pos] = '\0';

    bool changed = rb->strcmp(tv_speak_buf, tv_last_spoken) != 0;
    if (changed)
    {
        rb->strlcpy(tv_last_spoken, tv_speak_buf, sizeof(tv_last_spoken));
        tv_speech_muted = false;
    }
    if (tv_speak_buf[0] && !tv_speech_muted && (changed || tv_force_speak))
    {
        bool enqueue = tv_first_page;
        tv_first_page = false;
        tv_force_speak = false;
        tv_speak_buffer(tv_speak_buf, enqueue);
    }
    else
    {
        tv_first_page = false;
    }
#endif
}

bool tv_traverse_lines(void)
{
    int i;
    bool res = true;

    tv_read_start(0, false);
    for (i = 0; i < display_lines; i++)
    {
        if (!tv_get_next_line(NULL))
        {
            res = false;
            break;
        }
    }
    tv_read_end();
    return res;
}

static int tv_change_preferences(const struct tv_preferences *oldp)
{
    bool need_scrollbar = false;

    (void)oldp;

    tv_set_layout(need_scrollbar);
    tv_get_drawarea_info(&window_width, &window_columns, &display_lines);

    if (tv_exist_scrollbar())
    {
        tv_seek_top();
        tv_set_read_conditions(preferences->windows, window_width);
        if (tv_traverse_lines() &&
            (preferences->vertical_scrollbar || preferences->horizontal_scrollbar))
        {
            need_scrollbar = true;
            tv_set_layout(need_scrollbar);
            tv_get_drawarea_info(&window_width, &window_columns, &display_lines);
        }
        tv_seek_top();
        tv_init_scrollbar(tv_get_total_text_size(), need_scrollbar);
    }

    if (cur_window >= preferences->windows)
        cur_window = 0;

    cur_column = 0;

    tv_set_read_conditions(preferences->windows, window_width);
    return TV_CALLBACK_OK;
}

bool tv_init_window(unsigned char **buf, size_t *size)
{
#ifdef HAVE_GENNY_TTS
    tv_speak_buf[0] = '\0';
    tv_last_spoken[0] = '\0';
    tv_speech_muted = false;
    tv_force_speak = false;
    tv_first_page = true;
#endif
    tv_add_preferences_change_listner(tv_change_preferences);
    return tv_init_display(buf, size) && tv_init_text_reader(buf, size);
}

void tv_finalize_window(void)
{
    tv_finalize_text_reader();
    tv_finalize_display();
}

void tv_move_window(int window_delta, int column_delta)
{
    cur_window += window_delta;
    cur_column += column_delta;

    if (cur_window < 0)
    {
        cur_window = 0;
        cur_column = 0;
    }
    else if (cur_window >= preferences->windows)
    {
        cur_window = preferences->windows - 1;
        cur_column = 0;
    }

    if (cur_column < 0)
    {
        if (cur_window == 0)
            cur_column = 0;
        else
        {
            cur_window--;
            cur_column = window_columns - 1;
        }
    }
    else
    {
        if (cur_window == preferences->windows - 1)
            cur_column = 0;
        else if (cur_column >= window_columns)
        {
            cur_window++;
            cur_column = 0;
        }
    }
}
