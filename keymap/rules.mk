# Minimal, fast, zero-bloat build: only core typing, layers, media, and Claude lamps.
VIA_ENABLE = yes
DYNAMIC_KEYMAP_ENABLE = yes
RGB_MATRIX_CUSTOM_USER = yes
EXTRAKEY_ENABLE = yes
LTO_ENABLE = yes

# Eager press (0 ms press latency) + 15 ms deferred release; paired with the
# per-key 45 ms chatter guard in keymap.c to block switch bounce on all 44 keys.
DEBOUNCE_TYPE = asym_eager_defer_pk

# Everything below disabled for maximum speed, lowest overhead, and native feel:
TAP_DANCE_ENABLE = no
REPEAT_KEY_ENABLE = no
CAPS_WORD_ENABLE = no
LAYER_LOCK_ENABLE = no
COMBO_ENABLE = no
KEY_OVERRIDE_ENABLE = no
SECURE_ENABLE = no
SWAP_HANDS_ENABLE = no
KEY_LOCK_ENABLE = no
DYNAMIC_MACRO_ENABLE = no
AUTO_SHIFT_ENABLE = no
AUTOCORRECT_ENABLE = no
LEADER_ENABLE = no
MOUSEKEY_ENABLE = no
MAGIC_ENABLE = no
SPACE_CADET_ENABLE = no
COMMAND_ENABLE = no
CONSOLE_ENABLE = no
