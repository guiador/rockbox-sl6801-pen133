/* SPDX-License-Identifier: GPL-2.0-or-later */
#ifndef YP3_BUTTON_TARGET_H
#define YP3_BUTTON_TARGET_H
#include <stdbool.h>
#define BUTTON_UP       0x001
#define BUTTON_DOWN     0x002
#define BUTTON_LEFT     0x004
#define BUTTON_RIGHT    0x008
#define BUTTON_SELECT   0x010
#define BUTTON_VOL_UP   0x020
#define BUTTON_VOL_DOWN 0x040
#define BUTTON_REC      0x080
#define BUTTON_BACK     0x100
#define BUTTON_MAIN     0x1ff
/* Centre held 3 s powers off; plugins turn that off while they run. */
void button_set_power_hold(bool enable);
#endif
