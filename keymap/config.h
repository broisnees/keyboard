/* Copyright 2025 Carlos Eduardo de Paula <carlosedp@gmail.com>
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

// ---------------------------------------------------------------------------
// Matrix / anti-chatter debounce (applies to all 44 keys)
//
// asym_eager_defer_pk registers on the FIRST contact edge (0 ms press latency)
// and defers release by 8 ms. Paired with CHATTER_GUARD_MS (20 ms) in
// pre_process_record_kb() for 28 ms total same-key bounce filtering: kills
// switch chatter while NEVER blocking fast deliberate double-letters (~45-70 ms).
// ---------------------------------------------------------------------------
#undef DEBOUNCE
#define DEBOUNCE 8
#define CHATTER_GUARD_MS 20

// Wait after driving a column low, before reading its rows. 4 CPU cycles per
// loop, so 90 is about 5 us at 72 MHz. Aimed at O, P and Fn missing presses.
#define MATRIX_SETTLE_LOOPS 90

// Counts matrix scans/second. Readable via `th40 scan-rate`.
#define DEBUG_MATRIX_SCAN_RATE

// ---------------------------------------------------------------------------
// Tap-hold (ONLY Space L and Tab; Shift, Space R, Fn, 123, and all letters are
// 100% pure native keycodes with zero state machines or buffering)
// ---------------------------------------------------------------------------
#define TAPPING_TERM 130
#define TAPPING_TERM_PER_KEY
#define RETRO_TAPPING_PER_KEY
#define QUICK_TAP_TERM 0
#define THUMB_TAPPING_TERM 230
#define HOLD_ON_OTHER_KEY_PRESS_PER_KEY
#define THUMB_HOLD_ARM_TIME 80
#define THUMB_CHORD_HOLD 30
#define TAB_TAPPING_TERM 120    // Nav on by itself after this, was 180
#define TAB_RETRO_TERM 300      // a lone Tab press shorter than this still types Tab

// ---------------------------------------------------------------------------
// One-shot layer (123 key left of Z -> _DIG)
// ---------------------------------------------------------------------------
#define ONESHOT_TIMEOUT 1200    // stray brush expires after 1.2s
#define ONESHOT_TAP_TOGGLE 2    // double-tap 123 to lock Digits on; tap again to exit

// ---------------------------------------------------------------------------
// Persistent user settings (pinned at 4 bytes by keyboard config.h)
// ---------------------------------------------------------------------------
#define EECONFIG_USER_DATA_SIZE 4

#undef RGB_MATRIX_DEFAULT_MODE
#define RGB_MATRIX_DEFAULT_MODE RGB_MATRIX_CUSTOM_CLAUDE_AURA
