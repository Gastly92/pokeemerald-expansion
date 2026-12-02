# Map and event scripts

Two build traps in `.inc`/`.s` scripts and `.string` text. The short rules are in
[AGENTS.md](../../AGENTS.md#fork--upstream-sync).

## Using config flags in scripts (`.inc`/`.s`) — use `.if`, NOT `#if`

Reading a config flag (`B_*`/`I_*`/`P_*`/`OW_*`) inside a map/event script is a
known footgun. Scripts are built by `preproc | cpp | preproc | as`, and the cpp
pass for scripts only pulls in `constants/global.h`, **not** `gba/gba.h` — so
`TRUE`/`FALSE` are *undefined* during cpp. A value-style flag like
`#define B_FRONTIER_FORCE_LVL_100 TRUE` therefore breaks two ways:

- **`#if B_FRONTIER_FORCE_LVL_100`** → cpp expands it to `#if TRUE` → undefined
  identifier → `#if 0`. It **silently takes the `#else` branch** with no build
  error. This is the trap; don't do it.
- **`#define TRUE 1` in a header to "fix" it** → cpp then rewrites the `.set TRUE, 1`
  line that `constants/global.inc` feeds the assembler into `.set 1, 1` → build
  fails. Don't do this either.

Do one of these instead:

1. **Assembler `.if FLAG` (preferred for pure script/text branches).** `.if`
   runs *after* cpp, in the assembler, where `TRUE`/`FALSE` exist as real `.set`
   symbols (from `global.inc`). So `.if B_FRONTIER_FORCE_LVL_100` … `.else` …
   `.endif` evaluates correctly and the dead branch is eliminated. Precedent:
   `data/maps/MtChimney/scripts.inc` (`.if OW_SHOW_ITEM_DESCRIPTIONS == ...`).
2. **A `special` that returns the flag, branched on with `goto_if_eq`.** Use this
   only when C also needs to act on the flag (the decision genuinely lives in C),
   not just to swap script text — it costs a runtime branch and a registered
   special vs. compile-time elimination.

Note that flags work fine as plain script *operands* (`goto_if_eq VAR_RESULT, TRUE`,
`case FRONTIER_LVL_OPEN, ...`): those are resolved by the assembler, not cpp. Only
cpp `#if`/`#elif` on a config value is the problem.

**Special case — a flag that feeds a numeric constant scripts read as a value.**
If a `TRUE`/`FALSE` flag gates a `#define` of a *number* (e.g.
`#if B_FRONTIER_PARTY_SIZE_6V6` → `FRONTIER_PARTY_SIZE` 6 vs 3 in
`constants/global.h`) and a **map script reads that constant as an operand**
(`setvar VAR_0x8005, FRONTIER_PARTY_SIZE`), the `#if` itself runs in the script
cpp pass where `TRUE` is undefined → `#if 0` → scripts silently get the *false*
value (3) while C gets the true one (6). You can't `.if` your way out (it's a
value, not a branch), and you can't `#define TRUE` (breaks the assembler). The fix
is to **define that one flag as a literal `1`/`0`, not `TRUE`/`FALSE`**, so `#if`
evaluates identically in the C and script cpp passes (`.if FLAG` still works, it
becomes `.if 1`). This bit the 6v6 party picker — `B_FRONTIER_PARTY_SIZE_6V6` is
intentionally `1`, with a comment saying why. Flags that only ever appear in `.if`
or as operands can stay `TRUE`/`FALSE`.

## Text in `.string` — only charmap characters (no em-dash, no curly quotes you type)

Map/script text (`.string "…"` in `data/maps/**/scripts.inc`, `data/text/…`) is
encoded through `charmap.txt`, not raw UTF-8. Any character not in the charmap
fails the build with `error: unknown character U+XXXX`. The one that bites
repeatedly is the **em-dash `—` (U+2014): it is NOT in the charmap** — use a
plain hyphen `-`, or the ellipsis `…` (U+2026, which *is* mapped) for a pause.
Curly quotes `“ ” ‘ ’` and `é` (in `POKé`) are mapped and fine; the safe instinct
is "ASCII punctuation + the handful of glyphs vanilla text already uses." Quick
pre-build check for a script file you've edited:

```bash
python3 - <<'EOF'
s=open('data/maps/.../scripts.inc').read()
print(sorted({hex(ord(c)) for c in s if ord(c)>0x7f} - {hex(ord(c)) for c in '…“”‘’é'}))
EOF
```

If it prints anything, that codepoint will break `build/.../event_scripts.o`.
