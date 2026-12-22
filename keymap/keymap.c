/* Copyright 2025 Carlos Eduardo de Paula <carlosedp@gmail.com>
 * Copyright 2025 EPOMAKER <https://github.com/Epomaker>
 * Copyright 2023 LiWenLiu <https://github.com/LiuLiuQMK>
 * Copyright 2021 QMK <https://github.com/qmk/qmk_firmware>
 *
 * This program is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 2 of the License, or
 * (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program.  If not, see <http://www.gnu.org/licenses/>.
 */

#include QMK_KEYBOARD_H
#include "rdmctmzt_common.h"
#include "keyboard_common.h"
#include "bootloader.h"
#include "claude_led.h"
#include "atomic_util.h"
#ifdef VIA_ENABLE
#    include "via.h"
#endif

// ===========================================================================
// Persistent settings (EEPROM)
// ===========================================================================

typedef struct __attribute__((packed)) {
    uint8_t _reserved    : 1;
    uint8_t claude_leds  : 1;
    uint8_t _reserved2   : 1;
    uint8_t layer_lights : 1;
    uint8_t led_brightness;
    uint8_t saved_rgb_mode;
} user_config_t;

static user_config_t user_config;

void eeconfig_init_user(void) {
    user_config._reserved      = 0;
    user_config.claude_leds    = 1;
    user_config._reserved2     = 0;
    user_config.layer_lights   = 1;
    user_config.led_brightness = 255;
    user_config.saved_rgb_mode = RGB_MATRIX_SOLID_COLOR;
    eeconfig_update_user_datablock(&user_config, 0, sizeof(user_config));
}

static bool     cfg_dirty    = false;
static uint32_t cfg_dirty_at = 0;

static void user_config_save(void) {
    cfg_dirty    = true;
    cfg_dirty_at = timer_read32();
}

static void user_config_flush_if_due(void) {
    if (cfg_dirty && timer_elapsed32(cfg_dirty_at) > 750) {
        cfg_dirty = false;
        eeconfig_update_user_datablock(&user_config, 0, sizeof(user_config));
    }
}

void housekeeping_task_user(void) {
    user_config_flush_if_due();
}

// DYNAMIC_KEYMAP_LAYER_COUNT is 8 (fs026_eeprom.h). Four active overlays;
// spares 1, 5, 7 are empty and unreachable.
enum layers {
    _BASE = 0,
    _SPR1,  // 1  unused spare (unreachable)
    _NAV,   // 2  F-keys, arrows, navigation (hold Tab)
    _NUM,   // 3  symbols, all 32 with no Shift (hold Space L)
    _MEDIA, // 4  media, volume, brightness, lighting, Delete (hold Fn)
    _SPR2,  // 5  unused spare (unreachable)
    _DIG,   // 6  digits 1-0 + symbols + real , . (123 key left of Z)
    _SPR3,  // 7  unused spare (unreachable)
};

enum custom_keycodes {
    UC_CLEDS = SAFE_RANGE,
    UC_BRTU,
    UC_BRTD,
    UC_AURA,
    UC_RAIN,
    UC_LAYL,
};

// ===========================================================================
// Tap-hold tuning (ONLY Space L and Tab; Shift and Space R are plain native)
// ===========================================================================

static uint16_t thumb_arm_time   = THUMB_HOLD_ARM_TIME;
static uint16_t thumb_chord_hold = THUMB_CHORD_HOLD;

// The first other key pressed while a tap-hold key is down. The tap-hold settles
// thumb_chord_hold ms after it: still held means a chord, let go means a roll.
typedef struct {
    keypos_t pos;
    uint16_t down_at;
    uint16_t chord_at;
    bool     chord_seen;
} hold_key_t;

static hold_key_t space_l_hold = {.pos = {.row = 4, .col = 4}};
static hold_key_t tab_hold     = {.pos = {.row = 2, .col = 0}};

static void hold_key_track(hold_key_t *h, keyevent_t event) {
    if (event.key.row == h->pos.row && event.key.col == h->pos.col) {
        h->down_at    = event.time;
        h->chord_seen = false;
    } else if (!h->chord_seen && (matrix_get_row(h->pos.row) & ((matrix_row_t)1 << h->pos.col))) {
        h->chord_at   = event.time;
        h->chord_seen = true;
    }
}

static uint16_t adaptive_term(const hold_key_t *h, uint16_t pressed_at, uint16_t term) {
    if (h->chord_seen) {
        uint16_t d = TIMER_DIFF_16(h->chord_at, pressed_at);
        if (d + thumb_chord_hold < term) {
            return d + thumb_chord_hold;
        }
    }
    return term;
}

uint16_t get_tapping_term(uint16_t keycode, keyrecord_t *record) {
    if (keycode == LT(_NUM, KC_SPC)) {
        return adaptive_term(&space_l_hold, record->event.time, THUMB_TAPPING_TERM);
    }
    if (keycode == LT(_NAV, KC_TAB)) {
        return adaptive_term(&tab_hold, record->event.time, TAB_TAPPING_TERM);
    }
    return TAPPING_TERM;
}

// Tab's term is short enough that a slow tap can outlast it, so a release with
// no other key pressed still types Tab, up to TAB_RETRO_TERM. Past that it was a
// hold I changed my mind about.
bool get_retro_tapping(uint16_t keycode, keyrecord_t *record) {
    if (keycode == LT(_NAV, KC_TAB)) {
        return TIMER_DIFF_16(record->event.time, tab_hold.down_at) < TAB_RETRO_TERM;
    }
    return keycode == LT(_NUM, KC_SPC);
}

bool get_hold_on_other_key_press(uint16_t keycode, keyrecord_t *record) {
    if (keycode == LT(_NUM, KC_SPC) || keycode == LT(_NAV, KC_TAB)) {
        return timer_elapsed(record->event.time) >= thumb_arm_time;
    }
    return false;
}

// ===========================================================================
// Status bus (Claude Code + host lamp notifications)
// ===========================================================================

enum bus_pattern {
    PAT_OFF = 0,
    PAT_SOLID,
    PAT_BREATH,
    PAT_PULSE,
    PAT_CHASE,
    PAT_BLINK,
    PAT_STROBE3,
};

#define BUS_SLOTS 4
#define BUS_SLOT_CLAUDE 0

typedef struct {
    uint8_t  pattern;
    uint8_t  r, g, b;
    uint8_t  priority;
    uint16_t ttl_ms;
    uint32_t set_at;
} bus_slot_t;

static bus_slot_t bus[BUS_SLOTS];

#define GAIN_R 255
#define GAIN_G 170
#define GAIN_B 255

uint8_t claude_state = CLAUDE_OFF;
uint8_t claude_rain_kick[MATRIX_COLS] = {0};

#define CLAUDE_CMD 0xC1
#define CLAUDE_SUB_BOOTLOADER 0xB0
#define CLAUDE_SUB_SCANRATE   0xB1
#define CLAUDE_SUB_BUS_SET    0xB2
#define CLAUDE_SUB_BUS_CLEAR  0xB3
#define CLAUDE_SUB_CFG_GET    0xB4
#define CLAUDE_SUB_CFG_SET    0xB5
#define CLAUDE_SUB_UNLOCK     0xB6
#define CLAUDE_SUB_KEYLOG     0xB7
#define CLAUDE_SUB_TUNE       0xB8

#define CLAUDE_LED_A 44
#define CLAUDE_LED_B 45
#define CLAUDE_LED_C 46

#define CLAUDE_WATCHDOG_MS 1800000

static void bus_set(uint8_t slot, uint8_t pattern, uint8_t r, uint8_t g, uint8_t b, uint8_t priority, uint16_t ttl_ms) {
    if (slot >= BUS_SLOTS) return;
    bus[slot].pattern  = pattern;
    bus[slot].r        = r;
    bus[slot].g        = g;
    bus[slot].b        = b;
    bus[slot].priority = priority;
    bus[slot].ttl_ms   = ttl_ms;
    bus[slot].set_at   = timer_read32();
}

static void bus_set_claude(uint8_t st) {
    claude_state = st;
    switch (st) {
        case CLAUDE_IDLE:       bus_set(BUS_SLOT_CLAUDE, PAT_BREATH,  0, 255,   0, 10,    0); break;
        case CLAUDE_WORKING:    bus_set(BUS_SLOT_CLAUDE, PAT_PULSE, 255, 120,   0, 20,    0); break;
        case CLAUDE_LOADING:    bus_set(BUS_SLOT_CLAUDE, PAT_CHASE, 255, 120,   0, 20,    0); break;
        case CLAUDE_PERMISSION: bus_set(BUS_SLOT_CLAUDE, PAT_BLINK, 255,   0,   0, 90,    0); break;
        case CLAUDE_DONE:       bus_set(BUS_SLOT_CLAUDE, PAT_STROBE3, 0, 255,   0, 85, 2200); break;
        case CLAUDE_ERROR:      bus_set(BUS_SLOT_CLAUDE, PAT_SOLID, 255,   0,   0, 80, 4000); break;
        default:                bus_set(BUS_SLOT_CLAUDE, PAT_OFF,     0,   0,   0,  0,    0); break;
    }
}

static bool bus_slot_live(const bus_slot_t *s) {
    if (s->pattern == PAT_OFF) return false;
    if (s->ttl_ms && timer_elapsed32(s->set_at) > s->ttl_ms) return false;
    return true;
}

#ifdef VIA_ENABLE
bool via_command_kb(uint8_t *data, uint8_t length) {
    if (data[0] != CLAUDE_CMD) {
        return false;
    }
    switch (data[1]) {
        case CLAUDE_SUB_BOOTLOADER:
            raw_hid_send(data, length);
            bootloader_jump();
            return true;
        case CLAUDE_SUB_SCANRATE: {
            uint32_t rate = get_matrix_scan_rate();
            data[2] = (uint8_t)(rate & 0xFF);
            data[3] = (uint8_t)((rate >> 8) & 0xFF);
            raw_hid_send(data, length);
            return true;
        }
        case CLAUDE_SUB_BUS_SET:
            bus_set(data[2], data[3], data[4], data[5], data[6], data[7],
                    (uint16_t)((data[8] | (data[9] << 8)) * 1000));
            raw_hid_send(data, length);
            return true;
        case CLAUDE_SUB_BUS_CLEAR:
            if (data[2] < BUS_SLOTS) bus[data[2]].pattern = PAT_OFF;
            raw_hid_send(data, length);
            return true;
        case CLAUDE_SUB_CFG_GET:
            data[2] = 0;
            data[3] = user_config.claude_leds;
            data[4] = user_config.led_brightness;
            data[5] = user_config.saved_rgb_mode;
            data[6] = 0;
            raw_hid_send(data, length);
            return true;
        case CLAUDE_SUB_CFG_SET:
            switch (data[2]) {
                case 1: user_config.claude_leds    = data[3] ? 1 : 0; break;
                case 2: user_config.led_brightness = data[3]; break;
            }
            user_config_save();
            raw_hid_send(data, length);
            return true;
        case CLAUDE_SUB_UNLOCK:
            raw_hid_send(data, length);
            return true;
        case CLAUDE_SUB_TUNE: {
            uint16_t v = data[3] | (data[4] << 8);
            if (data[2] == 2 && v <= THUMB_TAPPING_TERM) thumb_arm_time = v;
            if (data[2] == 3 && v <= THUMB_TAPPING_TERM) thumb_chord_hold = v;
            data[2] = 0;
            data[3] = 0;
            data[4] = thumb_arm_time & 0xFF;
            data[5] = thumb_arm_time >> 8;
            data[6] = thumb_chord_hold & 0xFF;
            data[7] = thumb_chord_hold >> 8;
            raw_hid_send(data, length);
            return true;
        }
        default:
            break;
    }
    if (data[1] <= CLAUDE_ERROR) {
        bus_set_claude(data[1]);
    }
    data[1] = claude_state;
    raw_hid_send(data, length);
    return true;
}
#endif

static uint8_t claude_tri(uint32_t now, uint32_t period) {
    uint32_t x    = now % period;
    uint32_t half = period / 2;
    return (x < half) ? (uint8_t)((x * 255) / half) : (uint8_t)(((period - x) * 255) / half);
}

static uint8_t claude_gamma(uint8_t v) {
    return (uint8_t)(((uint16_t)v * v) / 255);
}

static uint8_t claude_scale(uint8_t c, uint8_t v) {
    return (uint8_t)(((uint16_t)c * v) / 255);
}

bool claude_current_frame(uint8_t *out_r, uint8_t *out_g, uint8_t *out_b, uint8_t v[3]) {
    v[0] = v[1] = v[2] = 0;
    *out_r = *out_g = *out_b = 0;

    if (claude_state == CLAUDE_DONE || claude_state == CLAUDE_ERROR) {
        if (!bus_slot_live(&bus[BUS_SLOT_CLAUDE])) bus_set_claude(CLAUDE_IDLE);
    } else if (claude_state != CLAUDE_OFF && timer_elapsed32(bus[BUS_SLOT_CLAUDE].set_at) > CLAUDE_WATCHDOG_MS) {
        bus_set_claude(CLAUDE_OFF);
    }

    const bus_slot_t *win = NULL;
    for (uint8_t i = 0; i < BUS_SLOTS; i++) {
        if (!bus_slot_live(&bus[i])) continue;
        if (i == BUS_SLOT_CLAUDE && !user_config.claude_leds) continue;
        if (!win || bus[i].priority > win->priority) win = &bus[i];
    }
    if (!win) return false;

    uint32_t now = timer_read32();
    switch (win->pattern) {
        case PAT_SOLID:
            v[0] = v[1] = v[2] = 255;
            break;
        case PAT_BREATH: {
            uint8_t b = 55 + claude_scale(200, claude_gamma(claude_tri(now, 4200)));
            v[0] = v[1] = v[2] = b;
            break;
        }
        case PAT_PULSE: {
            uint8_t b = 70 + claude_scale(185, claude_gamma(claude_tri(now, 1500)));
            v[0] = v[1] = v[2] = b;
            break;
        }
        case PAT_CHASE: {
            uint8_t head = (now / 260) % 3;
            v[head]           = 255;
            v[(head + 2) % 3] = 70;
            break;
        }
        case PAT_BLINK:
            if ((now / 150) % 2 == 0) v[0] = v[1] = v[2] = 255;
            break;
        case PAT_STROBE3: {
            uint32_t t = timer_elapsed32(win->set_at);
            uint8_t  b = (t < 900) ? (((t / 150) % 2) ? 0 : 255) : 230;
            v[0] = v[1] = v[2] = b;
            break;
        }
        default:
            break;
    }

    *out_r = claude_scale(win->r, GAIN_R);
    *out_g = claude_scale(win->g, GAIN_G);
    *out_b = claude_scale(win->b, GAIN_B);
    return true;
}

// ===========================================================================
// Layer lights
// ===========================================================================
#define LAYER_LIGHT_KEYS 44
#define LL(i) ((uint64_t)1 << (i))
static uint8_t  layer_light_layer = _BASE;
static uint64_t layer_light_lit   = 0;

static uint64_t layer_light_reach(uint8_t layer) {
    switch (layer) {
        case _NAV:   return LL(12); // Tab
        case _NUM:   return LL(38); // Space L
        case _MEDIA: return LL(39); // Fn
        case _DIG:   return LL(24); // 123
        default:     return 0;
    }
}

static void layer_light_colour(uint8_t layer, uint8_t *r, uint8_t *g, uint8_t *b) {
    switch (layer) {
        case _NAV:   *r = 0;   *g = 120; *b = 255; break; // blue
        case _NUM:   *r = 255; *g = 70;  *b = 0;   break; // orange
        case _MEDIA: *r = 150; *g = 0;   *b = 255; break; // violet
        case _DIG:   *r = 255; *g = 190; *b = 0;   break; // yellow
        default:     *r = 255; *g = 0;   *b = 120; break;
    }
}

static void layer_light_update(layer_state_t state) {
    layer_light_layer = get_highest_layer(state | default_layer_state);
    layer_light_lit   = 0;
    if (layer_light_layer == _BASE) {
        return;
    }
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        for (uint8_t c = 0; c < MATRIX_COLS; c++) {
            uint8_t led = g_led_config.matrix_co[r][c];
            if (led >= LAYER_LIGHT_KEYS) {
                continue;
            }
            uint16_t kc = keymap_key_to_keycode(layer_light_layer, (keypos_t){.row = r, .col = c});
            if (kc != KC_TRNS && kc != KC_NO) {
                layer_light_lit |= LL(led);
            }
        }
    }
}

bool rgb_matrix_indicators_advanced_user(uint8_t led_min, uint8_t led_max) {
    uint8_t r, g, b, v[3];
    claude_current_frame(&r, &g, &b, v);

    const uint8_t bright = user_config.led_brightness;
    for (uint8_t i = 0; i < 3; i++) {
        uint8_t s   = claude_scale(v[i], bright);
        uint8_t idx = CLAUDE_LED_A + i;
        RGB_MATRIX_INDICATOR_SET_COLOR(idx, claude_scale(r, s), claude_scale(g, s), claude_scale(b, s));
    }

    if (user_config.layer_lights && layer_light_layer != _BASE) {
        uint8_t lr, lg, lb;
        layer_light_colour(layer_light_layer, &lr, &lg, &lb);
        uint8_t val = rgb_matrix_get_val();
        if (val < 96) {
            val = 96;
        }
        const uint64_t reach = layer_light_reach(layer_light_layer);
        for (uint8_t i = led_min; i < led_max && i < LAYER_LIGHT_KEYS; i++) {
            if (reach & LL(i)) {
                rgb_matrix_set_color(i, val, val, val);
            } else if (layer_light_lit & LL(i)) {
                rgb_matrix_set_color(i, claude_scale(lr, val), claude_scale(lg, val), claude_scale(lb, val));
            } else {
                rgb_matrix_set_color(i, 0, 0, 0);
            }
        }
    }

    return true;
}

layer_state_t layer_state_set_kb(layer_state_t state) {
    state = layer_state_set_user(state);
    layer_light_update(state);
    return state;
}

// ===========================================================================
// Init and key processing
// ===========================================================================

void keyboard_post_init_user(void) {
    eeconfig_read_user_datablock(&user_config, 0, sizeof(user_config));
    rgb_matrix_enable_noeeprom();
    if (rgb_matrix_get_mode() == RGB_MATRIX_NONE) {
        rgb_matrix_mode_noeeprom(RGB_MATRIX_CUSTOM_CLAUDE_AURA);
    }
    bus_set_claude(CLAUDE_IDLE);
}

// Replaces QMK's weak column scan. The vendor code stubs every matrix delay to
// nothing, so rows are read the instant a column goes low and a key with a
// high-resistance contact may not have pulled its row down yet.
void matrix_read_rows_on_col(matrix_row_t current_matrix[], uint8_t current_col, matrix_row_t row_shifter) {
    static const pin_t cols[MATRIX_COLS] = MATRIX_COL_PINS;
    static const pin_t rows[MATRIX_ROWS] = MATRIX_ROW_PINS;

    ATOMIC_BLOCK_FORCEON {
        gpio_set_pin_output(cols[current_col]);
        gpio_write_pin_low(cols[current_col]);
    }
    // Not wait_us(): this Cortex-M0 port has no realtime counter, so wait_us()
    // sleeps for whole scheduler ticks. 4 cycles per pass.
    uint32_t n = MATRIX_SETTLE_LOOPS;
    __asm__ volatile("1: sub %0, #1\n bne 1b\n" : "+l"(n) : : "cc");
    for (uint8_t r = 0; r < MATRIX_ROWS; r++) {
        if (gpio_read_pin(rows[r])) {
            current_matrix[r] &= ~row_shifter;
        } else {
            current_matrix[r] |= row_shifter;
        }
    }
    ATOMIC_BLOCK_FORCEON {
        gpio_set_pin_input_high(cols[current_col]);
    }
}

static bool tab_mod_bypass = false;

// Software per-key chatter guard: drops any physically impossible re-press
// within CHATTER_GUARD_MS after a key's own release, with zero added latency on
// real presses. A dropped press stays dropped until the key is let go, so keys
// that are held (Fn, Shift, Ctrl, Alt, Gui) are exempt: one bounce would leave
// them dead for the whole hold, and a repeated layer-on or modifier types nothing.
static bool chatter_exempt(uint16_t keycode) {
    return IS_QK_MOMENTARY(keycode) || IS_MODIFIER_KEYCODE(keycode);
}

static uint32_t chatter_rel_time[MATRIX_ROWS][MATRIX_COLS];
static bool     chatter_has_rel[MATRIX_ROWS][MATRIX_COLS];
static bool     chatter_swallow[MATRIX_ROWS][MATRIX_COLS];

bool pre_process_record_kb(uint16_t keycode, keyrecord_t *record) {
    if (record->event.type == KEY_EVENT) {
        keypos_t k = record->event.key;
        if (k.row < MATRIX_ROWS && k.col < MATRIX_COLS) {
            if (record->event.pressed) {
                if (!chatter_exempt(keycode) && chatter_has_rel[k.row][k.col] && timer_elapsed32(chatter_rel_time[k.row][k.col]) < CHATTER_GUARD_MS) {
                    chatter_swallow[k.row][k.col] = true;
                    return false;
                }
            } else {
                chatter_rel_time[k.row][k.col] = timer_read32();
                chatter_has_rel[k.row][k.col]  = true;
                if (chatter_swallow[k.row][k.col]) {
                    chatter_swallow[k.row][k.col] = false;
                    return false;
                }
            }
        }
        if (record->event.pressed) {
            hold_key_track(&space_l_hold, record->event);
            hold_key_track(&tab_hold, record->event);
        }
    }
    if (keycode == LT(_NAV, KC_TAB)) {
        if (record->event.pressed) {
            if (get_mods()) {
                tab_mod_bypass = true;
                register_code(KC_TAB);
                return false;
            }
        } else if (tab_mod_bypass) {
            tab_mod_bypass = false;
            unregister_code(KC_TAB);
            return false;
        }
    }
    return pre_process_record_user(keycode, record);
}

bool process_record_user(uint16_t keycode, keyrecord_t *record) {
    if (record->event.pressed && record->event.key.col < MATRIX_COLS) {
        claude_rain_kick[record->event.key.col] = record->event.key.row + 1;
    }

    if (record->event.pressed) {
        switch (keycode) {
            case RM_TOGG:
                if (rgb_matrix_get_mode() != RGB_MATRIX_CUSTOM_CLAUDE_BLACKOUT) {
                    uint8_t cur = rgb_matrix_get_mode();
                    user_config.saved_rgb_mode = cur ? cur : RGB_MATRIX_SOLID_COLOR;
                    user_config_save();
                    rgb_matrix_mode_noeeprom(RGB_MATRIX_CUSTOM_CLAUDE_BLACKOUT);
                } else {
                    rgb_matrix_mode_noeeprom(user_config.saved_rgb_mode ? user_config.saved_rgb_mode : RGB_MATRIX_SOLID_COLOR);
                }
                return false;
            case UC_AURA:
                rgb_matrix_mode(RGB_MATRIX_CUSTOM_CLAUDE_AURA);
                return false;
            case UC_RAIN:
                rgb_matrix_mode(RGB_MATRIX_CUSTOM_CLAUDE_RAIN);
                return false;
            case UC_LAYL:
                user_config.layer_lights = !user_config.layer_lights;
                user_config_save();
                return false;
            case UC_CLEDS:
                user_config.claude_leds = !user_config.claude_leds;
                user_config_save();
                return false;
            case UC_BRTU:
                user_config.led_brightness = (user_config.led_brightness > 223) ? 255 : user_config.led_brightness + 32;
                user_config_save();
                return false;
            case UC_BRTD:
                user_config.led_brightness = (user_config.led_brightness < 48) ? 16 : user_config.led_brightness - 32;
                user_config_save();
                return false;
        }
    }
    return true;
}

// clang-format off
const uint16_t PROGMEM keymaps[][MATRIX_ROWS][MATRIX_COLS] = {
    // 0: Base. Pure native typing: plain Shift, plain Space R, zero combos/dances.
    [_BASE] = LAYOUT_tkl_ansi(
        QK_GESC        , KC_Q     , KC_W    , KC_E           , KC_R      , KC_T   , KC_Y  , KC_U  , KC_I   , KC_O   , KC_P   , KC_BSPC,
        LT(_NAV,KC_TAB), KC_A     , KC_S    , KC_D           , KC_F      , KC_G   , KC_H  , KC_J  , KC_K   , KC_L   , KC_ENT,
        KC_LSFT        , OSL(_DIG), KC_Z    , KC_X           , KC_C      , KC_V   , KC_B  , KC_N  , KC_M   , KC_COMM, KC_DOT , KC_QUOT,
        KC_LCTL        , KC_LGUI  , KC_LALT , LT(_NUM,KC_SPC), MO(_MEDIA), KC_SPC , KC_F21, KC_F22, KC_F23
    ),
    // 1: Unused spare (unreachable; keeps layer indices fixed).
    [_SPR1] = LAYOUT_tkl_ansi(
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______
    ),
    // 2: Nav / F-keys (hold Tab; works on both hands, Backspace stays Backspace).
    [_NAV] = LAYOUT_tkl_ansi(
        QK_GESC, KC_F1  , KC_F2  , KC_F3  , KC_F4  , KC_F5  , KC_F6  , KC_F7  , KC_F8  , KC_F9  , KC_F10 , KC_BSPC,
        _______, KC_HOME, KC_PGDN, KC_PGUP, KC_END , KC_INS , KC_LEFT, KC_DOWN, KC_UP  , KC_RGHT, KC_ENT,
        KC_LSFT, _______, KC_PSCR, XXXXXXX, KC_WBAK, KC_WFWD, XXXXXXX, XXXXXXX, KC_DEL , KC_F11 , KC_F12 , XXXXXXX,
        _______, _______, _______, _______, _______, _______, _______, _______, _______
    ),
    // 3: Symbols (hold Space L). All 32 ANSI symbols with zero Shift needed.
    [_NUM] = LAYOUT_tkl_ansi(
        KC_GRV , KC_EXLM, KC_AT  , KC_HASH, KC_DLR , KC_PERC, KC_CIRC, KC_AMPR, KC_ASTR, KC_LPRN, KC_RPRN, KC_BSPC,
        KC_TILD, KC_MINS, KC_EQL , KC_SCLN, KC_QUOT, KC_GRV , KC_LBRC, KC_RBRC, KC_SLSH, S(KC_SLSH), KC_ENT,
        KC_LSFT, KC_PIPE, KC_UNDS, KC_PLUS, KC_COLN, KC_DQUO, KC_LCBR, KC_RCBR, KC_BSLS, KC_LT  , KC_GT  , XXXXXXX,
        _______, _______, _______, _______, _______, _______, _______, _______, _______
    ),
    // 4: Media, volume, brightness, lighting, Delete, Caps Lock (hold Fn - instant).
    [_MEDIA] = LAYOUT_tkl_ansi(
        _______, RM_TOGG  , UC_AURA, UC_RAIN, UC_LAYL, UC_CLEDS, UC_BRTD, UC_BRTU, RM_VALD, RM_VALU, XXXXXXX, KC_DEL,
        _______, KC_CAPS  , XXXXXXX, KC_BRID, KC_BRIU, KC_MPRV , KC_MPLY, KC_MNXT, KC_VOLD, KC_VOLU, KC_MUTE,
        _______, XXXXXXX  , XXXXXXX, XXXXXXX, XXXXXXX, XXXXXXX , XXXXXXX, XXXXXXX, XXXXXXX, XXXXXXX, XXXXXXX, XXXXXXX,
        _______, TO(_BASE), _______, _______, _______, _______ , _______, _______, _______
    ),
    // 5: Unused spare (unreachable).
    [_SPR2] = LAYOUT_tkl_ansi(
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______
    ),
    // 6: Digits + Symbols (123 key left of Z: tap, hold, or double-tap to lock).
    [_DIG] = LAYOUT_tkl_ansi(
        KC_GRV , KC_1   , KC_2   , KC_3   , KC_4   , KC_5   , KC_6   , KC_7   , KC_8   , KC_9   , KC_0   , _______,
        KC_TILD, KC_MINS, KC_EQL , KC_SCLN, KC_QUOT, KC_GRV , KC_LBRC, KC_RBRC, KC_SLSH, S(KC_SLSH), _______,
        KC_LSFT, _______, KC_UNDS, KC_PLUS, KC_COLN, KC_DQUO, KC_LCBR, KC_RCBR, KC_BSLS, KC_COMM, KC_DOT , XXXXXXX,
        _______, _______, _______, _______, _______, _______, _______, _______, _______
    ),
    // 7: Unused spare (unreachable).
    [_SPR3] = LAYOUT_tkl_ansi(
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______, _______,
        _______, _______, _______, _______, _______, _______, _______, _______, _______
    )
};
// clang-format on
