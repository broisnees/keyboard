# TH40 - how to use it

A user guide, not a build guide. For firmware internals, flashing and recovery see
[`keyboard.md`](keyboard.md).

---

## The board

44 keys. Minimal, ultra-fast QMK firmware—no combos, no tap dances, no autocorrect, plain `Shift`
and `Space R`, four clean layers above Base.

```
 ┌────┬────┬────┬────┬────┬────┬────┬────┬────┬────┬────┬────┐
 │Esc │ Q  │ W  │ E  │ R  │ T  │ Y  │ U  │ I  │ O  │ P  │ ⌫  │
 ├────┼────┼────┼────┼────┼────┼────┼────┼────┼────┼────┴────┤
 │Tab │ A  │ S  │ D  │ F  │ G  │ H  │ J  │ K  │ L  │  Enter  │
 ├────┼────┼────┼────┼────┼────┼────┼────┼────┼────┼────┬────┤
 │ ⇧  │123 │ Z  │ X  │ C  │ V  │ B  │ N  │ M  │ ,  │ .  │ '  │
 ├────┼────┼────┼────┴────┴──┬─┴────┼────┴──┬─┴────┼────┼────┤
 │Ctrl│Gui │Alt │   Space L  │  Fn  │Space R│ ◆  │ ✓  │ ✕  │
 └────┴────┴────┴────────────┴──────┴───────┴────┴────┴────┘
```

- **100% pure native typing:** Every letter, punctuation key, `Shift`, and `Space R` fires directly
  on keydown with zero combos, zero tap-dance state machines, and zero extra QMK hooks.
- **`◆ ✓ ✕`** are instant Claude keys (`F21` focus, `F22` approve, `F23` interrupt).
- **`Fn`** is an instant hold for Media & Lighting.

---

## The four layers

| Layer | How to reach | Colour | Contains |
|---|---|---|---|
| **Nav** | Hold `Tab` | Blue | `F1`–`F12`, vim arrows (`H J K L`), `Home`/`PgDn`/`PgUp`/`End`/`Ins`, `Delete` (`M`), browser Back/Fwd, `PrtScr` |
| **Symbols** | Hold `Space L` | Orange | **All 32 ANSI symbols with zero Shift:** `` ` `` `! @ # $ % ^ & * ( )` on top, `~ - = ; ' \` [ ] / ?` on home, `| _ + : " { } \ < >` on bottom |
| **Digits** | `123` (left of `Z`): tap, hold, or double-tap to lock | Yellow | `` ` `` `1`–`0` on top, symbols below, and real `,` `.` for decimals (`3.14`) and IPs (`192.168.1.1`). Tap `123` again to unlock. Tap `123` then `Super + Q..P` for workspaces `1`–`10` |
| **Media** | Hold `Fn` (instant) | Violet | `Prev`/`Play`/`Next`, `Vol −`/`Vol +`/`Mute`, screen brightness, backlight/RGB/Claude lamp controls, `Fn + Backspace` = `Delete`, `Fn + A` = `Caps Lock` |

### Performance & anti-chatter

- **Debounce:** `asym_eager_defer_pk` (`8 ms`) + `20 ms` per-key chatter guard (`28 ms` total) on
  every key except `Fn` and the modifiers—**0 ms press latency**, filters switch bounce without ever blocking fast deliberate
  double-letters (`ll`, `oo`, `ss`, `tt`).
- **`Tab`:** `Alt+Tab`, `Ctrl+Tab`, and `Shift+Tab` bypass tap-hold and fire on keydown. Holding
  bare `Tab` opens Nav on both hands: 30 ms after the next key, or by itself at 120 ms. A lone press
  under 300 ms still types `Tab`.
- **`Space L`:** Tap = Space, hold = Symbols (80 ms arm for instant symbols; 30 ms release rule for
  fast chords).
- **Layer lights:** Active layer keys light up in the layer's colour; toggle with `Fn + R`.

---

## Media & lighting layer (`Fn`)

| Row | Keys |
|---|---|
| Top (`Q`–`O`, `⌫`) | `Q` Backlight on/off · `W` Aura · `E` Rain · `R` Layer lights · `T` Claude lamps · `Y`/`U` Lamp bright −/+ · `I`/`O` RGB bright −/+ · `⌫` **Delete** |
| Home (`A`–`⏎`) | `A` Caps Lock · `D`/`F` Screen bright −/+ · `G` Prev · `H` Play/Pause · `J` Next · `K`/`L` Vol −/+ · `⏎` **Mute** |
| Bottom | `Gui` reset to Base |
