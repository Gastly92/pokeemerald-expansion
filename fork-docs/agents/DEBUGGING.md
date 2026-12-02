# Chasing a bug the maintainer saw in play

A field report beats a proof. The trainer-slide bug (PR #548) cost most of a
session because the engine code, read carefully, said the reported symptom was
*impossible* — and the symptom was real. Reproduce first; only use static reading
to explain a repro you already have, never to argue one away.

- **A scripted opponent disables whole subsystems.** `SINGLE_BATTLE_TEST` with
  `MOVE(opponent, ...)` is not a trainer battle for every purpose:
  `ShouldDoTrainerSlide()` early-returns without `BATTLE_TYPE_TRAINER`, so the
  entire trainer-slide path — and anything it stomps — is dead. Ten faithful-looking
  tests missed the bug for this reason. **For anything involving messages, battler
  attribution, or turn-loop state, reach for `AI_SINGLE_BATTLE_TEST` + `AI_FLAGS()`**,
  which drives the opponent with the real AI, the way the Frontier does.
- **Vary the environment, not just the moves.** What finally reproduced it was not a
  different species, item or gimmick but the *battle context*: a real AI trainer
  opponent. When a repro resists, enumerate what the maintainer's battle has that the
  test does not — facility, AI flags, party size, fork feature flags — and change those.
- **Instrument, then bisect.** `DebugPrintf()` works in test builds and the runner
  prints it. Trace the value at each hop (where it is set, where it is read, the
  commands in between) and narrow until two adjacent traces disagree. That found the
  exact frame in one run after days of theorising. Watch for instrumentation that
  changes behaviour: inserting a statement under a brace-less `if` silently moved the
  guarded call out of the condition and produced a misleading trace.
- **A near-miss `MESSAGE()` dumps the real text.** Assert a string that is close but
  wrong and the runner prints "Did you mean:" with the actual messages — the cheapest
  way to see what a battle really said. Conversely, an unmatched assertion proves
  nothing if the expected string is subtly wrong: "Attack sharply rose!" vs the real
  "Attack rose sharply!" wasted a round. Confirm wording with a control that *should*
  match before trusting a negative result.
- **Test the message and the state separately.** Assert the text in `SCENE` and the
  stat stages in `THEN`. This bug applied the boost to the right battler and named the
  wrong one; a test that only checked stat stages — as upstream's Gen 9 Battle Bond
  tests do — passes straight through it.
