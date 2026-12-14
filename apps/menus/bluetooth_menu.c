/* SPDX-License-Identifier: GPL-2.0-or-later */
/* Settings > Bluetooth: power, status, the connected device and its
 * battery, scan and connect, paired devices, disconnect, auto-connect. */
#include <stdio.h>
#include <string.h>
#include "config.h"
#include "kernel.h"
#include "action.h"
#include "bluetooth.h"
#include "bluetooth_policy.h"
#include "exported_menus.h"
#include "lang.h"
#include "list.h"
#include "menu.h"
#include "misc.h"
#include "settings.h"
#include "splash.h"
#include "string-extra.h"
#include "talk.h"

#define MAX_DEVICES 8            /* entries in the scan and paired lists */

/* connect_to(): give up after CONNECT_TIMEOUT (CODE_TIMEOUT once a keyboard
 * shows a code to type), or once the stack has dropped the attempt (no
 * connected device) after CONNECT_GRACE; poll each CONNECT_POLL */
#define CONNECT_TIMEOUT (15 * HZ)
#define CODE_TIMEOUT    (30 * HZ)   /* the stack's own limit for pairing */
#define CONNECT_GRACE   HZ
#define CONNECT_POLL    (HZ / 5)
#define SCAN_REFRESH    (HZ / 2)    /* scan list redraw while results arrive */
#define DISCONNECT_WAIT (2 * HZ)
#define STACK_POLL      (HZ / 10)   /* time for the stack to act on a call */

struct device_list {
    struct bt_device dev[MAX_DEVICES];
    int count;
    int prev_count;
    bool scanning;
    bool was_scanning;
};

static void device_speak_entry(const struct bt_device *dev, bool enqueue)
{
    if (dev->name[0]) {
#ifdef HAVE_GENNY_TTS
        talk_text(dev->name, enqueue);
#else
        talk_spell(dev->name, enqueue);
#endif
    } else {
        char addr[32];
        bt_addr_format(&dev->addr, addr);
        talk_spell(addr, enqueue);
    }
}

/* List entry: the device's name, else its address */
static const char *device_name(int i, void *data, char *buf, size_t len)
{
    struct device_list *l = data;
    if (i >= l->count)
        return "";
    if (l->dev[i].name[0])
        return l->dev[i].name;
    bt_addr_format(&l->dev[i].addr, buf);   /* len >= BT_ADDR_STR in lists */
    (void)len;
    return buf;
}

static int device_voice(int i, void *data)
{
    struct device_list *l = data;
    if (i < 0 || i >= l->count)
        return 0;
    device_speak_entry(&l->dev[i], false);
    return 0;
}

/* Wait until the headset's audio stream or the input device is up (paging
 * and pairing take a few seconds) or the attempt failed, showing the code
 * that a keyboard wants typed; a key stops waiting, not the attempt */
static void connect_to(const bt_addr_t *addr)
{
    struct bt_device dev;
    char code[BT_CODE_MAX], shown[BT_CODE_MAX] = "";
    int timeout = CONNECT_TIMEOUT;
    if (!bt_connect(addr)) {
        splash(HZ * 2, ID2P(LANG_BLUETOOTH_CONNECT_FAILED));
        return;
    }
    splash(0, ID2P(LANG_BLUETOOTH_CONNECTING));
    for (int t = 0; t < timeout; t += CONNECT_POLL) {
        int action = get_action(CONTEXT_STD, CONNECT_POLL);
        /* SYS_BT_AUDIO_CONNECTED among them: routed now, not at the
         * stack's next repeat after this screen */
        default_event_handler(action);
        if (bt_status() >= BT_STATUS_CONNECTED) {
            if (global_settings.talk_menu)
                talk_id(LANG_BLUETOOTH_CONNECTED, false);
            return;
        }
        if (action == ACTION_STD_CANCEL) {
            if (global_settings.talk_menu)
                talk_id(LANG_CANCEL, false);
            return;
        }
        if (t >= CONNECT_GRACE && !bt_connected_device(&dev))
            break;
        if (bt_pairing_code(code) && strcmp(code, shown)) {
            strcpy(shown, code);
            splashf(0, str(LANG_BLUETOOTH_TYPE_CODE), code);
#ifdef HAVE_GENNY_TTS
            if (global_settings.talk_menu) {
                char msg[64];
                int pos = snprintf(msg, sizeof msg, "Código ");
                for (int i = 0; code[i] && pos + 2 < (int)sizeof msg; i++) {
                    msg[pos++] = code[i];
                    msg[pos++] = ' ';
                }
                msg[pos] = '\0';
                talk_text(msg, false);
            }
#endif
            timeout = t + CODE_TIMEOUT;
        }
    }
    splash(HZ * 2, ID2P(LANG_BLUETOOTH_CONNECT_FAILED));
}

/* Menu item callbacks: hide what needs power or a connection */
static int needs_power(int action, const struct menu_item_ex *item,
                       struct gui_synclist *list)
{
    (void)item;
    (void)list;
    if (action == ACTION_REQUEST_MENUITEM && bt_status() == BT_STATUS_OFF)
        return ACTION_EXIT_MENUITEM;
    return action;
}

static int needs_device(int action, const struct menu_item_ex *item,
                        struct gui_synclist *list)
{
    struct bt_device dev;
    (void)item;
    (void)list;
    if (action == ACTION_REQUEST_MENUITEM && !bt_connected_device(&dev))
        return ACTION_EXIT_MENUITEM;
    return action;
}

/* Power */
static int power_toggle(void)
{
    bool on = bt_status() == BT_STATUS_OFF;
    if (on) {
        splash(0, ID2P(LANG_BLUETOOTH_TURNING_ON));
        yield();
    }
    if (!bluetooth_set_power(on)) {
        splash(0, ID2P(LANG_BLUETOOTH_UNAVAILABLE));
#ifdef HAVE_GENNY_TTS
        if (global_settings.talk_menu && bt_last_error()[0])
            talk_text(bt_last_error(), true);
#endif
        sleep(HZ * 2);
    }
    settings_save();
    return 0;
}

static char *power_text(int sel, void *data, char *buf, size_t len)
{
    (void)sel;
    (void)data;
    snprintf(buf, len, "%s: %s", str(LANG_BLUETOOTH),
             str(bt_status() == BT_STATUS_OFF ? LANG_OFF : LANG_ON));
    return buf;
}

static int power_voice(int sel, void *data)
{
    (void)sel;
    (void)data;
    talk_ids(false, LANG_BLUETOOTH,
             bt_status() == BT_STATUS_OFF ? LANG_OFF : LANG_ON);
    return 0;
}

/* Status line, then the device on a line of its own (a name rarely fits
 * beside the status) */
static int status_nop(void)
{
    return 0;
}

static char *status_text(int sel, void *data, char *buf, size_t len)
{
    struct bt_device dev;
    (void)sel;
    (void)data;
    (void)buf;
    (void)len;
    if (!bt_connected_device(&dev))
        return (char *)str(LANG_BLUETOOTH_NOT_CONNECTED);
    return (char *)str(bt_status() == BT_STATUS_STREAMING ?
                       LANG_BLUETOOTH_STREAMING :
                       bt_status() == BT_STATUS_CONNECTED ?
                       LANG_BLUETOOTH_CONNECTED : LANG_BLUETOOTH_CONNECTING);
}

static int status_voice(int sel, void *data)
{
    struct bt_device dev;
    (void)sel;
    (void)data;
    if (!bt_connected_device(&dev))
        talk_id(LANG_BLUETOOTH_NOT_CONNECTED, false);
    else
        talk_id(bt_status() == BT_STATUS_STREAMING ?
                LANG_BLUETOOTH_STREAMING :
                bt_status() == BT_STATUS_CONNECTED ?
                LANG_BLUETOOTH_CONNECTED : LANG_BLUETOOTH_CONNECTING, false);
    return 0;
}

static char *device_text(int sel, void *data, char *buf, size_t len)
{
    struct bt_device dev;
    (void)sel;
    (void)data;
    if (!bt_connected_device(&dev))
        return "";
    if (!dev.name[0])
        bt_addr_format(&dev.addr, dev.name);
    strlcpy(buf, dev.name, len);
    return buf;
}

static int device_item_voice(int sel, void *data)
{
    struct bt_device dev;
    (void)sel;
    (void)data;
    if (!bt_connected_device(&dev))
        return 0;
    device_speak_entry(&dev, false);
    return 0;
}

/* The headset's battery, when it reports one */
static int needs_battery(int action, const struct menu_item_ex *item,
                         struct gui_synclist *list)
{
    (void)item;
    (void)list;
    if (action == ACTION_REQUEST_MENUITEM && bt_battery() < 0)
        return ACTION_EXIT_MENUITEM;
    return action;
}

static char *battery_text(int sel, void *data, char *buf, size_t len)
{
    (void)sel;
    (void)data;
    int percent = bt_battery();
    snprintf(buf, len, "%s: %d%%", str(LANG_BLUETOOTH_BATTERY),
             percent < 0 ? 0 : percent);
    return buf;
}

static int battery_voice(int sel, void *data)
{
    (void)sel;
    (void)data;
    int percent = bt_battery();
    talk_id(LANG_BLUETOOTH_BATTERY, false);
    talk_value(percent < 0 ? 0 : percent, UNIT_PERCENT, true);
    return 0;
}

/* Scan and connect: results appear as they come in; the title says
 * whether the scan is still running. OK on an entry not (yet) listed does
 * nothing. */
static int scan_action(int action, struct gui_synclist *list)
{
    struct device_list *l = list->data;
    if (action == ACTION_NONE || action == ACTION_REDRAW) {
        l->scanning = bt_scanning();
        l->count = bt_scan_results(l->dev, MAX_DEVICES);
        gui_synclist_set_nb_items(list, l->count);
        gui_synclist_set_title(list, str(l->scanning ? LANG_BLUETOOTH_SCANNING :
                               l->count ? LANG_BLUETOOTH_SCAN :
                               LANG_BLUETOOTH_NO_DEVICES), Icon_NOICON);
        if (global_settings.talk_menu) {
            if (l->count > l->prev_count) {
                for (int i = l->prev_count; i < l->count; i++) {
                    bool enq = is_voice_queued();
#ifdef HAVE_GENNY_TTS
                    talk_text("Encontrado", enq);
                    device_speak_entry(&l->dev[i], true);
#else
                    device_speak_entry(&l->dev[i], enq);
#endif
                }
                l->prev_count = l->count;
            }
            if (l->was_scanning && !l->scanning) {
                l->was_scanning = false;
                if (!l->count) {
                    talk_id(LANG_BLUETOOTH_NO_DEVICES, false);
                } else {
                    int sel = list->selected_item;
                    if (sel < 0 || sel >= l->count)
                        sel = 0;
#ifdef HAVE_GENNY_TTS
                    char buf[48];
                    snprintf(buf, sizeof buf,
                             l->count == 1 ? "Fin de búsqueda, un dispositivo"
                                           : "Fin de búsqueda, %d dispositivos",
                             l->count);
                    talk_text(buf, false);
                    device_speak_entry(&l->dev[sel], true);
#else
                    device_speak_entry(&l->dev[sel], false);
#endif
                }
            }
        }
        return ACTION_REDRAW;
    }
    if (action == ACTION_STD_OK && list->selected_item >= l->count) {
        if (global_settings.talk_menu)
            talk_id(l->scanning ? LANG_BLUETOOTH_SCANNING
                                : LANG_BLUETOOTH_NO_DEVICES, false);
        return ACTION_NONE;
    }
    return action;
}

static int scan_and_connect(void)
{
    struct device_list l = {
        .count = 0,
        .prev_count = 0,
        .scanning = true,
        .was_scanning = true,
    };
    struct simplelist_info info;

    if (!bt_scan(true)) {
        splash(HZ * 2, ID2P(LANG_BLUETOOTH_UNAVAILABLE));
        return 0;
    }
    simplelist_info_init(&info, str(LANG_BLUETOOTH_SCANNING), 0, &l);
    info.get_name = device_name;
    info.action_callback = scan_action;
    info.timeout = SCAN_REFRESH;
    info.speak_onshow = false;
    if (global_settings.talk_menu) {
        info.get_talk = device_voice;
        talk_id(LANG_BLUETOOTH_SCANNING, false);
    }
    simplelist_show_list(&info);
    if (bt_scanning())
        bt_scan(false);
    if (info.selection >= 0 && info.selection < l.count)
        connect_to(&l.dev[info.selection].addr);
    return 0;
}

/* Paired devices: connect or forget */
enum { PAIRED_CONNECT, PAIRED_FORGET };     /* paired_actions entries */
MENUITEM_STRINGLIST(paired_actions, ID2P(LANG_BLUETOOTH_PAIRED), NULL,
                    ID2P(LANG_BLUETOOTH_CONNECT), ID2P(LANG_BLUETOOTH_FORGET));

/* Pick a paired device, then connect to it or forget it (and pick again) */
static int paired_devices(void)
{
    struct device_list l;
    struct simplelist_info info;

    for (;;) {
        l.count = bt_paired_devices(l.dev, MAX_DEVICES);
        if (!l.count) {
            splash(HZ, ID2P(LANG_BLUETOOTH_NO_DEVICES));
            return 0;
        }
        simplelist_info_init(&info, str(LANG_BLUETOOTH_PAIRED), l.count, &l);
        info.get_name = device_name;
        if (global_settings.talk_menu)
            info.get_talk = device_voice;
        simplelist_show_list(&info);
        if (info.selection < 0)
            return 0;
        switch (do_menu(&paired_actions, NULL, NULL, false)) {
        case PAIRED_CONNECT:
            connect_to(&l.dev[info.selection].addr);
            return 0;
        case PAIRED_FORGET:
            bt_forget(&l.dev[info.selection].addr);
#ifdef HAVE_GENNY_TTS
            if (global_settings.talk_menu)
                talk_text("Dispositivo olvidado", false);
#endif
            sleep(STACK_POLL);  /* the stack updates its list */
            break;
        default:
            return 0;
        }
    }
}

/* Disconnect, then wait up to DISCONNECT_WAIT for the device to go (the
 * menu hides the entries that need one) */
static int disconnect(void)
{
    struct bt_device dev;
#ifdef HAVE_GENNY_TTS
    if (global_settings.talk_menu)
        talk_text("Desconectando", false);
#endif
    bt_disconnect();
    for (int t = 0; t < DISCONNECT_WAIT && bt_connected_device(&dev);
         t += STACK_POLL)
        sleep(STACK_POLL);
    if (global_settings.talk_menu)
        talk_id(LANG_BLUETOOTH_NOT_CONNECTED, false);
    return 0;
}

MENUITEM_FUNCTION_DYNTEXT(bt_power_item, 0, power_toggle, power_text,
                          power_voice, NULL, NULL, Icon_NOICON);
MENUITEM_FUNCTION_DYNTEXT(bt_status_item, 0, status_nop, status_text,
                          status_voice, NULL, needs_power, Icon_NOICON);
MENUITEM_FUNCTION_DYNTEXT(bt_device_item, 0, status_nop, device_text,
                          device_item_voice, NULL, needs_device, Icon_NOICON);
MENUITEM_FUNCTION_DYNTEXT(bt_battery_item, 0, status_nop, battery_text,
                          battery_voice, NULL, needs_battery, Icon_NOICON);
MENUITEM_FUNCTION(bt_scan_item, 0, ID2P(LANG_BLUETOOTH_SCAN),
                  scan_and_connect, needs_power, Icon_NOICON);
MENUITEM_FUNCTION(bt_paired_item, 0, ID2P(LANG_BLUETOOTH_PAIRED),
                  paired_devices, needs_power, Icon_NOICON);
MENUITEM_FUNCTION(bt_disconnect_item, 0, ID2P(LANG_BLUETOOTH_DISCONNECT),
                  disconnect, needs_device, Icon_NOICON);
MENUITEM_SETTING(bt_autoconnect_item, &global_settings.bt_autoconnect, NULL);

MAKE_MENU(bluetooth_menu, ID2P(LANG_BLUETOOTH), NULL, Icon_Menu_setting,
          &bt_power_item, &bt_status_item, &bt_device_item, &bt_battery_item,
          &bt_scan_item,
          &bt_paired_item, &bt_disconnect_item, &bt_autoconnect_item);
