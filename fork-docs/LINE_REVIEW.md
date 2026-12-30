# Line review — the per-line updates & enhancements playbook

A **line review** is a repeatable pass over one Pokémon evolutionary *line*
(e.g. "the Venusaur line" = Bulbasaur → Ivysaur → Venusaur, plus every form:
Mega, G-Max, regional) that looks at the three fork-owned data files that give a
species its identity in this romhack and proposes **updates and enhancements**:

1. `src/fork/innate_abilities.c` — the always-on innate abilities.
2. `src/fork/species_ability_overrides.c` — the single chosen (observable) ability.
3. `src/fork/frontier_extended_mons.c` — the Battle Factory sets (held item, moves, spread).

The goal is flavor and fun first; competitive strength is welcome but **not**
required. This doc is the rubric; the `line-review` skill is the front door that
runs it.

---

## How a review runs — three sequential steps, then one PR

> Step 1 innates → Step 2 overrides → Step 3 frontier sets (Part A audit →
> Part B new sets) → apply the edits → verify → open the PR → review feedback.

**Work the steps one at a time, in order, through to a pull request, without
stopping for approval along the way.** Settle each step before starting the next.
The files are coupled in one direction: innates determine which abilities are still
free, overrides determine which abilities a set can legally name, and sets consume
both. Out of order, the whole line has to be re-derived. Concretely:

- **An override is justified against the innates you actually settled on.** "Slot
  0 is redundant because Gluttony is innate" is only true if Gluttony's innate row
  is part of this change.
- **A set's `.ability` may only name a real slot of the species or an override row
  settled in Step 2.** CI enforces this.

**The PR is the review surface.** Flavor picks are the maintainer's call, made on
the PR after seeing the whole line, so the PR body has to carry enough to make it
(see "Wrap-up"). Expect changes to be requested. A genuine coin-flip on taste is
not a reason to stop: take one, ship it, and name it in the PR body as an open
question.

Directional feedback the maintainer volunteers mid-review ("a Body Slam set would
suit the Alolan one") is a hint to spec properly **when its step comes up**, not
something to bolt onto the current step.

---

## Batch reviews — a range of lines in one pass

A review can be asked for as a **batch**: *"let's review the lines from number 0
to 25"*, *"the next ten lines"*, or **a whole generation**. A batch changes the
**packaging** (one branch, commits grouped by line, one PR) and nothing else: every
line still gets the full three-step review at the same depth.

### Generations are a range, and the natural batch size

| Gen | Range | Gen | Range |
|---|---|---|---|
| I | #1–151 | VI | #650–721 |
| II | #152–251 | VII | #722–809 |
| III | #252–386 | VIII | #810–905 |
| IV | #387–493 | IX | #906–1025 |
| V | #494–649 | | |

- **A generation pulls in earlier-generation lines through cross-evolutions**, and
  they are part of the batch (Gen 9 drags in seven, e.g. Mankey→Annihilape).
- **The line count is much lower than the number count**: Gen 9's 120 numbers were
  78 lines. Sixty to eighty lines is a long batch but a workable one.

### Resolving the range to a list of lines

Numbers are **National Dex numbers**, **both endpoints inclusive** (`0` is shorthand
for the start; there is no #0). Map each number to its evolutionary line and dedupe
within the batch.

- **The whole line comes along, including members outside the range.** #25 Pikachu
  pulls in Pichu (#172), Raichu, Alolan Raichu and the G-Max form.
- **Every line the range covers gets a pass — a previous review is NOT a skip.**
  The whole dex has had a first pass; a second one is the point, because the rubric
  has moved and innates have been wired since.
- **Review each line FRESH — do not anchor on the previous review.** Don't read the
  old PR to find out what was decided. Judge the rows in the files *today*, on
  evidence gathered today. A candidate the maintainer once rejected is **fair to
  propose again**. Only **structural** rejections still bind: the ones written into
  `fork-docs/` and enforced by CI (a transformation ability is out of scope for
  innates; an innate-capable ability can't be an override).
- **Fresh does not mean restless.** A change needs a reason of its own: a set is
  replaced because it is *worse* than the alternative. "No changes" is a legitimate
  result for a line, and still earns its PR section saying what was checked.
- **Order the batch by ascending dex**, on each line's lowest in-range number.
- **Derive the list from the repo, not from memory:**
  `python3 .claude/skills/line-review/tools/lines.py <first> <last>`. It checks its
  own output for holes and exits non-zero; if it prints `UNCOVERED`, a species is
  being parsed out of existence, and the batch does not start until that is empty.
- **Write the resolved list down and state it back to the maintainer, then start.** It
  is the batch's table of contents and the PR's section list. A range is an
  instruction, not a proposal, so don't wait for confirmation.

### Resolve the constant first — the sweep's most expensive recurring bug

Rows and sets are routinely keyed on a **form constant that a bare species name
aliases to**, so grepping the name you have in mind and finding nothing means
nothing. `SPECIES_AEGISLASH` is `_SHIELD`; `SPECIES_ZYGARDE` is `_50`;
`SPECIES_GOURGEIST` is `_AVERAGE` while the roster drafts `_SUPER`;
`SPECIES_MINIOR` chains **two** hops to `_METEOR_RED`; Ogerpon has sets under both
`SPECIES_OGERPON` and `SPECIES_OGERPON_TEAL`, which are the same species.

**Before concluding a species has no row or no set, resolve its name** and check
every constant with the same id, plus every form constant sharing its prefix:

```bash
python3 .claude/skills/line-review/tools/forms.py MINIOR AEGISLASH
```

It says `NO SUCH CONSTANT` for a name that does not exist (there is no
`SPECIES_TOXTRICITY_GMAX`; the real ones are `_AMPED_GMAX` and `_LOW_KEY_GMAX`).
Skipping this step has produced duplicate innate rows shadowing the real ones,
missed sets and many false "no row" alarms.

### The helper scripts

In `.claude/skills/line-review/tools/`. Run them from the repo root; each carries its
usage in a docstring.

| Script | What it answers |
|---|---|
| `forms.py NAME…` | every constant sharing that name's id or prefix — **run before believing a row is missing** |
| `lines.py FIRST LAST` | the evolutionary lines a dex range covers |
| `line.py NAME…` | the innate row, override rows and every frontier set for a species |
| `dex.py NAME…` | types, base stats, canon abilities and the `.description` to quote |
| `users.py ABILITY…` | the canon users of an ability — the Step 1 signature check |
| `inn.py SPECIES… ABILITY…` | add innates to existing rows, keeping them alphabetical |
| `addset.py NAME` | insert a new frontier set after that species' last one |
| `smogon.py NAME…` | Smogon's published sets for a species and its formes, every generation and format (`python3 -I`; fetched from data.pkmn.cc and cached) |
| `bulbapedia.py NAME…` | Bulbapedia's Biology section (forms included) and every anime and manga appearance — the Step 1 media pass (`python3 -I`; fetched via the MediaWiki API and cached) |

### Working the batch

- **One line at a time, start to finish.** Steps 1 → 2 → 3 for a line, then its
  commit, then the next line. Don't batch a step across lines ("all the innates first").
- **Watch cross-line coupling.** Two lines in one batch can reach for the same
  borrowed ability; spread them.
- **Commit and push after every line**, one commit per line, subject
  `Line review: <Line> line — <what changed>`. The container is ephemeral: a lost
  session should cost one line, not ten. On a long batch, adjacent lines whose changes
  land in the same files for the same reason may share a commit naming the range, with
  a body enumerating each line. The per-line section in the PR body is **not** optional.
- **Don't verify per line.** The two filtered checks are a build each; run them **early**,
  after the first two or three lines (a systematic mistake caught on line 3 costs one
  fix, on line 60 it costs sixty), and again at the end.
- **Budget context.** Grep for the line's rows and read around the hits; don't re-read
  this rubric or a whole data file once per line.

### Shipping the batch

- **Branch `claude/lines-<first>-<last>-review`; one PR for the whole batch**,
  opened when the last line is committed.
- **The PR body gets one section per line** carrying what a single-line PR body
  carries, under a short header listing the resolved lines and flagging the ones that
  came out **no changes**.
- **If the batch can't be finished**, open the PR anyway with the lines that are done
  and a **remaining** list naming the rest.
- **Review feedback is per line.** Apply it on the same branch as a new commit naming
  the line, and re-derive forward through *that* line's steps. A rejection only touches
  another line if they shared a resource (the same item, the same borrowed ability).
- **The completion criterion is the filtered checks, green:** `make check TESTS="Innate"`
  and `make check TESTS="Frontier extended roster"`. Fix whatever they name.

---

## Golden rules (read before touching anything)

- **The three files are fork-owned**, so edits never conflict on sync. Keep rows
  additive and in dex order.
- **NO explanatory comments in the three data files.** A row carries only its values
  and the `// <dex>` marker. Do **not** annotate a row with why a build works, what an
  item or flag does, or how an ability interacts, above the row or inline; a later PR
  will strip it. Reasoning goes in `fork-docs/`, the `#define`'s own comment in
  `include/config/*.h`, or the PR body.
- **Cover the WHOLE line, every form.** Innates and frontier sets are keyed by exact
  species constant (`gBattleMons[].species` becomes the form constant after a
  Mega/G-Max/forme change; there is **no** base-species fallback). Grep all of
  `BULBASAUR|IVYSAUR|VENUSAUR` (incl. `_MEGA`, `_GMAX`, `_ALOLA`, …) in each file.
- **Read mechanics and canon from source at the moment you write the claim**, not from
  memory or an earlier session's summary. Ability lists come from `.abilities` in
  `src/data/pokemon/species_info/*.h`; fork mechanics from `include/config/deterministic.h`,
  `include/config/buff.h` and the engine code the flag names. (Rivalry was twice described
  as a gender coin-flip before anyone read that the fork keys it off shared **type**.)
- **When a pick is challenged, verify before defending** (canon users, the repo's dex
  text, the engine), and say plainly which side the evidence supports.

---

## Step 1 — Innates (`src/fork/innate_abilities.c`)

For each species/form in the line:

1. **Read the existing `INNATES(...)` row.** Does the set make flavorful sense for the
   creature? Fit is about how an ability *reads on this creature*, not just a shared
   type: Natural Cure *looks* right on Venusaur but is a nurturing-healer trait
   (Celebi, Chansey), and Poison Heal is dead weight on a Poison-type that can't be
   poisoned.
2. **Aim for a GENEROUS set — but gate every pick on genuine flavor fit.** A line
   usually shouldn't sit at just its type ability (Blaze/Torrent); the fork is happy to
   stack several innates (Venusaur carries six, and its Mega adds Thick Fat). But each
   pick must read as *this* creature. Measure the ability against how it reads on its
   **established users**: Intimidate belongs to menacing-presence bruisers (Gyarados,
   Arcanine), so handing it to a creature that *overpowers* rather than cows is a miss
   even though it's a clean boon. Prefer picks that are canon, that the dex literally
   describes, or that belong to a same-typed relative. Don't pad to a number with
   reaches; a flavor-honest line may stay short.

   **Count the canon users before proposing** (`users.py`). The count tells you what
   kind of pick you are holding:
   - **1 user → it is a signature.** Berserk reads as Drampa; Dragon's Maw as
     Regidrago. Borrowing one needs a flavor case good enough to survive the
     comparison, and the PR body should name who it is borrowed from. It is **not a
     veto** (maintainer, Aug 2026): existing borrows stand, and a new one is judged on
     flavor like any other pick. Mummy is the exception the flavor test caught later
     (Oct 2026): it had spread as a generic "ghost curse", and now sits only on the
     Yamask line and the bandage-wrapped Dusclops line.
   - **Many users → read the family, then check the species belongs.** Keen Eye's 41
     are overwhelmingly birds and sharp-eyed watchers, so it misreads on Blastoise,
     whose accuracy is **ballistics, not eyesight**. The check can also *support* a
     pick that looks wrong: Swift Swim's users include Carracosta, a heavy armored
     turtle, so it is not speedster-only.

   **Legendaries and mythicals are judged exactly like anything else** (maintainer,
   Aug 2026): be as generous as the flavor honestly supports.

   **Derive the pick from the creature; never reverse-engineer it from mechanics.** Don't
   choose an ability because it is strong and then comb the dex for a justification. A
   dex line that merely contains a matching *word* is not grounding: "the flame blazes
   when it is enraged" describes a mood indicator, not a rage power-up (Berserk).

   **Quote the repo's own dex text, never recalled flavor.** `.description` in
   `src/data/pokemon/species_info/*.h` is the source of truth, and it differs from the
   wider series.

   **Check the wider media before proposing — the anime, the movies, the manga, the
   spin-offs.** This is a *required* input alongside the dex text. A `.description` is
   four lines and often supports nothing, whereas what a creature is shown *doing* is
   sharper evidence: Ninetales' dex gives only *"each of the nine tails embody an
   enchanted power,"* while its anime episode is entirely about it sealing a mansion so
   the cast cannot leave, plus a tail-curse on a character who grabs its tails, a far
   better case for Shadow Tag and Cursed Body.

   **Run `tools/bulbapedia.py <NAME>` for every species in the line** first. What it
   prints is a sourced citation, not recall: cite it as Bulbapedia with the episode or
   chapter it names. Biology prose mixes the games, the anime and Pokémon Sleep, so
   attribute an action to the medium the sentence names.
   - **Flag recall as recall.** Anything the tool did not show you (spin-off games,
     thinly summarised movies) is still admissible, but say plainly that it is
     unconfirmed. You are proposing something the maintainer can check, so flagging
     recall is the price of using media evidence, not a reason to omit it.
   - **Cite a specific action, not a vibe** or a half-remembered episode title.
   - **Use it to generate picks, not only to reject them.**
   - **Report the result either way.** *"No usable media evidence for this line"* is a
     normal line, and silence counts as having skipped the pass. The note is a
     **required field in every per-line PR section** (see "Write the PR body").

   The canon-user count still applies: it tells you when the pick is a signature. Strong
   evidence from the dex or a cited media action may justify borrowing one, as long as the
   PR body names the canon owner. Structural exclusions still bind.
3. **A line with NO row has a signature.** The cause is structural: **the species'
   only canon abilities are all never-an-innate** (Kecleon, Mimikyu, Minior, Silvally
   and most others), so there was nothing to seed a row from. Build the row from
   **flavor**, not from canon.

   Those signature abilities usually *must* stay never-an-innate because they gate a
   form change (Disguise, Shields Down, Schooling, Ice Face, Hunger Switch, Zero to
   Hero, Tera Shift, Commander). Do not "fix" the gap by wiring one.

4. **When there is nothing to seed from, ask what the species is a version OF**, and
   start from that creature's row:
   - **Paradox mons echo a species** — Great Tusk and Iron Treads are Donphan, Roaring
     Moon is Salamence, Walking Wake is Suicune.
   - **Regional forms, Megas and G-Max forms have a base form** whose row they should
     carry (see the Venusaur pattern in Step 2).
   - **Fusions take from both halves** — Calyrex's riders take the half As One does
     *not* already grant.

   Trim rather than copy wholesale: no Pickup on the machine that echoes Delibird, no
   Levitate on a Ground-type Sandy Shocks.

5. **Restoration — put back what canon takes away on evolution.** The highest-yield
   check in Step 1, and almost entirely mechanical: where a **pre-evolution's** row
   carries an innate the evolution lacks, the evolution has silently lost a trait
   (Obstagoon had lost *all three* of Galarian Linoone's abilities). The same applies
   across a form split (Palafin, Eiscue, Toxtricity): **write the innate on every
   form**, or it vanishes the moment the creature transforms.

   Two limits. A trait *gained* on evolution stays gained; nothing needs pushing back
   down the line. And restoration yields to mechanics when the result is incoherent:
   Duraludon canonically has both Light Metal and Heavy Metal, but innates are
   simultaneous, so take one and say why.

   **Restoration cannot be a gate.** A missing pre-evolution trait is frequently
   deliberate (the limits above, and point 6), so this stays a judgment the reviewer
   makes; CI only checks that a species carries its *own* innate-capable abilities.

6. **Keep the line consistent by default, but differentiate by form when
   morphology/temperament justifies it.** A wingless pre-evo shouldn't carry a flight
   ability its winged final stage earns, nor a placid one its vicious evolution's rage
   ability. Escalate the list up the line where the creature changes.
7. **The pool is the implemented innates:** `sImplementedInnates[]` in
   `test/fork/innate_abilities.c`. A line review picks from that list; it does **not**
   wire brand-new abilities.
8. **Forms:**
   - A form gets innates **only if it has its own row** — add/maintain rows for
     `_MEGA`, `_GMAX`, regional forms, etc.
   - **Megas are a pure boon:** mirror the base's list, then add the Mega's own flavor
     (Mega Venusaur adds `THICK_FAT`, its canon ability). Tune the extras to how its
     Factory set plays: a Mega whose set leads with a recoil move wants `RECKLESS`
     *live*; a special attacker wants a Sp. Atk booster. When the Mega's own ability is
     itself an implemented innate, it goes here and the Mega's slots take the base's
     override (Step 2, point 4).
   - **Watch grounded forms:** a form that shouldn't float must not inherit
     `LEVITATE` (Mega Gengar, Mega Mewtwo X).

**Before Step 2:** settle the innate list; it determines which slots Step 2 may
repurpose.

---

## Step 2 — Override (`src/fork/species_ability_overrides.c`)

Each row replaces one ability *slot* of a species with a real, selectable ability so a
frontier set can run a genuine second trait alongside the innates. For the line:

1. **Read the existing override row(s), if any.** Confirm:
   - **It's a STABLE pick: an ability absent from `sImplementedInnates[]`** (Lightning
     Rod, Water Absorb, Sheer Force, Grassy Surge, Bulletproof …). An innate-*capable*
     ability is **not** a legal override, even when this species does not carry it: it
     belongs in an `INNATES(...)` row, where it costs nothing. CI-gated.
   - **It isn't reserved.** `sReservedAbilities[]` (`test/fork/innate_abilities.c`)
     lists abilities welded to one species line: **Illusion** (Zorua/Zoroark),
     **Protosynthesis** and **Quark Drive** (the Paradox mons).
   - **It adds to the species' usable pick, never displaces it.** If a vanilla slot
     holds a never-an-innate ability the species doesn't carry innately, that slot
     stays and at least one set runs it, unless the ability is on
     `sLowValueAbilities[]`. A row may fill a slot that is empty, already innate, or
     low-value. Both halves are CI-gated.

     The table is gated by `FEATURE_INNATE_ABILITIES`, so upstream `test/battle/` tests
     see vanilla slots and never constrain a slot choice; only fork tests that opt into
     the flag can.
   - **A conversion can land in a review.** Wiring a new innate can retroactively
     invalidate an override row or set that names it. Converting it is in scope: pick a
     never-an-innate replacement and repoint every set whose `.ability` named the old
     one. If that costs the line a trait it was built around (Farfetch'd's Super Luck
     feeding its Leek crits), say so plainly. Settle the affected sets' `.ability` here
     and leave the rest of each set to Part A.

   **Never take an ability's `.description` as its behavior — read the effect site**
   (`src/battle_util.c`). `ABILITY_POISON_POINT` and `ABILITY_POISON_TOUCH` ship the
   identical description `"Poisons foe on contact."` yet fire in opposite directions:
   Poison Point poisons whoever hits the holder, Poison Touch what the holder hits.

2. **Consider adding a row** if the line lacks one and a species' chosen slot is a
   redundant innate (or empty) — pick a stable, flavorful non-innate ability.

   **Check the pick is not inert under the fork's flags**, and verify that at the effect
   site, not from a flag name. Victory Star was once written off because
   `DETERMINISTIC_ACCURACY_EVASION` had "removed accuracy"; in fact it was repurposed to
   ignore the target's evasion stages (`GetAccEvasionStageDelta()`). These flags convert;
   they rarely delete.

   Also watch for an override that is live in principle but dead on *this line's sets*:
   Solar Power with no sun, Poison Touch with no contact move, Storm Drain's Special
   Attack boost on a purely physical set. A set can be added to use it, but it belongs
   in the PR body either way.

   **The structural bind.** Often the ability the dex actually describes is
   innate-capable, so it goes on the innate row and the observable slot has to take
   whatever never-an-innate ability is left. Absol's dex is Forewarn exactly, so
   Forewarn is its innate and the slot holds No Guard. Say so in the PR body rather than
   reaching for a worse pick.

   **Dark Aura is legends-only** (`TIER_LEGENDARY` or `TIER_MYTHICAL` in
   `src/fork/species_tiers.c`; CI-gated): it boosts every Dark move on the field,
   partners included, and reads as broken on ordinary Dark mons.
3. **Don't override a base form to hand it its Mega's ability.** Under
   `FEATURE_FREE_GIMMICKS` a base set that Mega Evolves gains the Mega's real ability
   automatically. Overrides are for traits that must be observable *without*
   transforming.
4. **DO carry the base's override through a Mega (or G-Max) form when the form's own
   ability is already an innate.** Otherwise the form's slot lands on the now-innate
   ability and the base's observable trait vanishes on transformation. The Venusaur
   pattern: base Venusaur overrides to `GRASSY_SURGE`; Mega Venusaur adds `THICK_FAT` as
   an innate (Step 1) **and** overrides slots 0/1/2 to `GRASSY_SURGE`. When a
   never-an-innate Mega ability **contradicts** a fork innate, drop the innate from the
   Mega rather than override the vanilla ability away: Mega Staraptor keeps `CONTRARY`
   and loses the line's Moxie. Otherwise a Mega keeps its own never-an-innate ability
   (Pixilate, Aerilate, Parental Bond).
5. **Overrides go where sets are:** the stages that get drafted (normally the final one,
   plus the niche Eviolite pre-evos). Innates still cover the whole line.
6. **Slot/dex ordering:** rows are sorted by National Dex number with a trailing
   `// <dex>` comment; forms share the base number and follow it.

**Before Step 3:** settle the override rows.

---

## Step 3 — Frontier sets (`src/fork/frontier_extended_mons.c`)

**Flavor is the ONLY test — do not gate a move on the learnset.** *Any* move is fair
game if it reads as this creature: a signature move, a coverage move, a lore gimmick.
Don't check `all_learnables.json`, the level-up tables or the teachable sets to validate
a pick; a miss there is **not** a reason to drop it. (Browsing them for ideas is fine.)
Sets need not be competitive. Step 1 differs: there the canon-user count is a required check.

**The failure that actually happens is at GENERATION, not veto:** you never *think* of
the moves outside the learnset. The tell is a proposal that reads like the species'
in-game moveset, followed by the conclusion that the species has a shallow kit. **A
species' kit is never narrow — the whole move list is available to every set.**

**Generate from the creature, not from its moveset.** Read the dex `.description`, the
design and the wider media, ask *what does this thing actually do*, and only then look
for moves that match, including **other species' signature moves**, which are often the
best-written expression of a concept (the signature check applies to abilities only).
From the Beedrill pass, none of it in Beedrill's learnset: *"if angered, they will attack
in a swarm"* is **Attack Order**; *"extremely territorial… no one should ever approach its
nest"* is an ambusher's **First Impression**.

**Smogon is a legitimate input — read it after drafting from the creature, for
ideas and for evaluation.** Run `tools/smogon.py` rather than citing it from memory, and
name the generation and format of any set you cite. It is a good second opinion on
whether a move earns its slot, whether a spread reaches anything, and whether you would
really draft a set. **Inspiration, never set-defining; flavor decides.** Two limits:

- **It knows nothing of this fork.** Re-check any Smogon-derived claim against
  `include/config/deterministic.h`, `include/config/buff.h` and the innate row:
  - **Innates.** A Smogon plan can work against an innate on the row.
  - **`DETERMINISTIC_*` mechanics** (see the regime section). When pricing a move, quote
    the in-battle PP: scaled by accuracy, then raised by the facility's max PP Ups
    (`B_FRONTIER_MAX_PP`).
  - **`BUFF_*` changes.** Several items and moves behave differently here.
  - **Free gimmicks.** A Smogon Mega set spends its item slot on a stone this fork gives
    back, and the Mega it assumes is not guaranteed.
  - **The Factory format.** Drafting, no team preview, AI opponents.
- **It is learnset-constrained, and this step is not.** Building *from* a Smogon set
  re-imports the gate above. Generate first, *then* let Smogon critique. Never let it
  bound the move pool.

**Step 3 runs in two parts, in order.** Finish Part A before starting Part B: what Part B
should add depends on which existing sets survive, and in what shape.

1. **PART A — audit the existing set(s) before proposing anything new.** Go through each
   existing set field by field and give a verdict: *keep as-is*, *change X*, or
   *replace*. **"Keep as-is" is a fine verdict**; the point is to have checked.

   a. **Tera type — what is it actually FOR?** Three legitimate jobs, roughly best to
      worst: (i) a **tactical immunity or resistance flip** (Tera Flying to blank an
      Earthquake); (ii) **STAB for a move the set actually carries** — a Tera type
      matching no move does nothing offensively; (iii) **doubling an existing type** for
      2× STAB, which gives up the resistance and immunity options.

      **The trap: Terastallizing OVERWRITES ALL THREE type slots**, so it breaks anything
      keyed on the original type. **Black Sludge** heals only Poison-types and *damages*
      everything else, so a non-Poison Tera turns it into chip damage. Same class: losing
      an immunity the set was built around, or switching off a type-gated ability. Check
      the Tera type against the **item, the ability and every move**.

      **STAB is the ONE thing the overwrite does NOT break — do not "fix" a set over
      it.** `GetTeraMultiplier()` (`src/battle_terastal.c`) keys off
      `IS_BATTLER_OF_BASE_TYPE`: a move matching the Tera type **and** an original type
      gets **2.0×**; only the Tera type, **1.5×**; only an *original* type, still **1.5×**.
      Terastallizing never costs a set offense; its costs are **defensive and type-gated
      only**.

      **Tera is a gimmick**, so it is upside: a set that *needs* to Tera is unreliable
      (see the free-gimmicks section below).

   b. **Moves — is each of the four earning its slot?** Look for redundant coverage, a
      move strictly outclassed by another, a secondary that can never fire under the
      deterministic gate, missing STAB, no answer to a common immunity, or four attacks
      where one utility slot would do more.

      Also check for **moves that fight each other inside one set**: Rock Polish beside
      Hammer Arm (which lowers the Speed just raised); Calm Mind beside Draco Meteor
      (which belongs on a Choice set); Knock Off beside Poltergeist (it removes the item
      Poltergeist needs); Sunny Day on a Solar Power staller, which then drains 1/8 HP a
      turn.

      **Two format-specific move facts.** `Poltergeist` is close to unconditional,
      because practically every set holds an item. And a rental's friendship is
      `MAX_FRIENDSHIP`, so `Return` is always 102 BP; write `Return`, never
      `Frustration` (`B_FRONTIER_PREFER_RETURN` converts it anyway).
   c. **Held item — is it still doing anything?** Re-check it against the set's moves and
      ability, and against `BUFF_*` and `DETERMINISTIC_HOLD_EFFECTS`.
      **Berries follow a placement convention, not a gate:** every berry except Sitrus and
      Lum goes on a holder with **Harvest, Ripen or Cheek Pouch** (chosen ability or
      innate), apart from a set built around eating it (Endure, Belly Drum, Recycle, Rest
      + Chesto). No test checks this, so the review is the check: don't put a niche berry
      on an ineligible species, and don't take one off an eligible one without a reason.
      Rules and exceptions: `HELD_ITEMS.md`, "Decisions already settled".
   d. **Nature, EVs, IVs — does the spread match what the set actually does?** Three
      recurring shapes: (i) a **damaging move on the category the set did not build**;
      (ii) a **nature boosting a stat with 4 EVs in it**; (iii) **252 Speed on a species
      that cannot use it** — below roughly base 60 it reaches nothing, and a set carrying
      priority has already conceded it moves second, so those EVs belong in HP. Speed *is*
      earned when a move or innate doubles it (Dragon Dance, Rock Polish, Agility,
      Autotomize, Shell Smash, a Swift Swim / Chlorophyll the set turns on itself).

      Leaving `.iv` unset means "facility default" and is normal; the usual reason to set
      it is minimum Speed for Trick Room. **Footgun:**
      `TRAINER_PARTY_IVS(hp, atk, def, speed, spatk, spdef)` takes **Speed as its 4th
      argument**, whereas `EVS()` uses named fields (`hp/atk/def/spa/spd/spe`).

   e. **Ability — still the right pick** given the species' innates.
   f. **Format tag** — does a `FORMAT_BOTH` set genuinely hold up in both, and is the
      line's coverage across singles/doubles balanced?

      **A doubles set must spare its partner** (CI-gated). When an ally-hitting spread
      move has to go, the usual repairs are **Earthquake → a single-target Ground move
      that fits the species**, **Surf → Muddy Water**, **Sludge Wave → Sludge Bomb**,
      **Discharge → Thunderbolt**, **Boomburst → Hyper Voice**; on a *special* set the
      Ground slot usually wants **Earth Power**. Retagging to `FORMAT_SINGLES` is
      legitimate but shrinks the doubles pool, so prefer the move swap.
      **Earthquake's replacement is a flavor call, not a default.** High Horsepower is for
      hoofed or charging animals (Mudsdale, Tauros, Donphan, Copperajah, Revavroom's
      engine). Elsewhere: **Drill Run** for drills and diggers, **Headlong Rush** for
      reckless chargers, **Land's Wrath / Thousand Waves / Thousand Arrows** (all
      `TARGET_BOTH`) where the land or sand itself is the theme (Hippowdon, Ting-Lu),
      **Stomping Tantrum** otherwise. This covers every set carrying High Horsepower, not
      only converted ones. Serpents, flyers and floaters (Gyarados, Salamence, Glalie)
      usually read best as a `FORMAT_SINGLES` Earthquake set, as long as the species keeps
      (or gets) a doubles set.
   g. **Base-form viability** — re-check the set against the base stat line per the
      free-gimmicks rule below.

   **Three defects to read for**, visible only when the set is read **as a whole**:

   1. **An item that can never trigger.** Ask what makes it fire and find that on the set.
   2. **An ability that can never fire.** Flapple's Hustle on a special set; Sheer Force
      with no secondary to trade away; Magician on a set that holds an item. Sometimes the
      species has only one legal observable, but then **say so in the PR body**.
   3. **Two sets that play the same**, which waste a Factory draw. Repurpose one, usually
      into the format the line is missing. The test is whether you would draft them
      differently: Dracovish's Scarf and Band sets share three moves but are different
      plans, so both stay.

   Note what niche each surviving set fills, so Part B adds variety.

2. **PART B — write the new sets. Aim for at least 2 quality sets per species** — a bar,
   not a quota, meaning **two sets a drafter would play differently**. Each should occupy a
   distinct niche: a signature-move set, a gimmick (Trick Room, weather, Baton Pass, status
   spreader), a lore set, a staller, a sweeper. More is welcome when each set earns its
   place; two excellent sets beat five where three are filler. CI requires two
   **singles-draftable** sets per profile (`FORMAT_SINGLES` or `FORMAT_BOTH`); a doubles
   set is worth writing only where the species has a real job in doubles.

   **"Narrow kit" is the most-abused reason to stop.** Before invoking it, name the
   creature's concept and show the whole move list has nothing left to express it. "I
   can't think of more moves it learns" is the learnset gate in disguise.

   **Every set must be one you would actually want to draft.** The Factory draws among a
   species' sets, so a strictly worse set has *negative* value, even in an empty niche: a
   physical Venusaur swings 100 Atk with the Mega (82 without) against the special sets'
   122 SpA, so it does not belong in the pool.

   **"No changes" is a legitimate result** for a species already at two or more coherent,
   format-covering, base-form-viable sets.

   **Pre-evolutions don't get sets** unless something like Eviolite makes one genuinely
   better at a job than its evolution (Chansey, Porygon2, Dusclops); the two-set bar is
   per species that gets sets at all.
3. **Cover both battle formats across the line's sets.** The Factory draws from the pool
   matching the current format, so a line whose sets are all one format starves the other.
   Let the *format* shape the set: doubles sets can lean on partner-facing tools
   (redirection, Helping Hand, Fake Out, spread moves, Trick Room support), singles sets
   want self-sufficiency. Don't tag a doubles-support set `FORMAT_BOTH`.
4. **Consider the held item as one lens among several.** Iterating through the items and
   asking what would be *fun* here is a good technique, but a set can just as well start
   from a move, an ability or a gimmick. Pick the item the set wants; **roster-wide item
   distribution is not a line-review concern**.
5. **Account for this fork's mechanics when picking moves and items:**
   - **`DETERMINISTIC_*` flags** replace RNG with fixed, *state-based* outcomes.
     "Deterministic" does **not** mean "always happens". Read
     ["The `DETERMINISTIC_*` regime"](#the-deterministic_-regime--what-actually-changes-for-set-building)
     below before proposing any move or item.
   - **`BUFF_*` improvements** (`include/config/buff.h`): Shell Bell heals 1/4 of damage
     dealt, and Leech Seed stacks across seeders and re-drains instead of failing, so both
     are live build-arounds. **Gems are +60%** (`BUFF_GEMS`), still one-shot: a Gem beats a
     type item (a permanent +40%) only on a move the set clicks **once**, so put it on a
     coverage slot, never on a set's main STAB.
6. **Fields of `struct TrainerMon`** (authoring helpers in
   `include/fork/frontier_extended_mons.h`):
   - `.species` — the exact species/form constant.
   - `.tags` — **required**: `FORMAT_SINGLES`, `FORMAT_DOUBLES`, or `FORMAT_BOTH`
     (0/unset stalls the selector).
   - `.heldItem` — any item.
   - `.moves` — up to 4; **no legality restriction**.
   - `.ability` — the chosen ability: a real slot for the species (through the
     override table) that is not one of its innates. Always name one.
   - `.nature` — `NATURE(DEF_UP, ATK_DOWN)` style (boosted, lowered).
   - `.ev` — `EVS(.hp = 252, .def = 252, .spd = 4)` (names: hp/atk/def/spa/spd/spe).
   - `.teraType` — optional Tera type.
   - Optional: `.dynamaxLevel`, `.gender`, `.isShiny`, etc. (gmax mons get the
     Gigantamax Factor + max Dynamax Level automatically at draft).
7. **Keep dex order** (rows are grouped by generation with `{ // NNNN` dex markers).

`EVS()`, `NATURE()` and the dex markers are readability-only, so a set can be read and
edited on a phone without counting argument positions; use them. For the same reason
`include/fork/species_shorthand.h` aliases the few upstream species constants too long to
type (e.g. `SPECIES_ZYGARDE_50_PC`). Use the alias at every fork call site, and only add
one for a name over ~30 characters that a hand-edited fork table actually uses.

### Easy to get backwards — check these before writing the reasoning

| Claim that feels right | What is actually true |
|---|---|
| "High-crit moves are dead under `DETERMINISTIC_CRITICAL_HITS`" | **Live, and better than in vanilla:** a move with any high crit ratio always crits through the strong-hit gate. The dead route is crit *stage stacking*. |
| "Terastallizing into your own type is a no-op" | It changes no typing, but it **upgrades that type's STAB from 1.5x to 2.0x**. Weigh that against what a different Tera would buy. |
| "Moody is random, or inert" | It is a **fixed swing**: every stat stage is *set* at each end of turn to -1, +1, -2, +2, -3, +3, -6, +6, then alternating -6/+6, restarting when the holder switches in (`src/fork/deterministic_moody.c`). |
| "Tangled Feet / Sand Veil / Snow Cloak are dead, evasion is gone" | An evasion source on the target becomes a **+1 PP tax on the attacker** (`GetDeterministicMoveTargetPPTax`). |
| "Harvest recovers a berry half the time outside sun" | **It always recovers one.** A Sitrus Berry on a Harvest species is renewable healing, which beats Leftovers on any large-HP body. |
| "Serene Grace doubles a secondary's odds" | It **bypasses the strong-hit gate entirely**, so the effect is *certain*: Jirachi's innate makes Iron Head's flinch and Ice Punch's freeze land every time. |
| "Sheer Force means always take the stronger move" | It cancels **Life Orb recoil** on any move it boosts, so a *weaker* move with a secondary can win: Ancient Power at 60 BP x1.3 and no recoil roughly ties an 80 BP Power Gem that pays it. |
| "Sheer Force only trades away *chance-based* secondaries" | `MoveIsAffectedBySheerForce` tests `chance > 0`, so it **strips 100% effects too**: Fake Out's flinch, Chilling Water's Attack drop. Never put Fake Out on a set that names Sheer Force. |
| "Surf hits both foes" | Surf is `TARGET_FOES_AND_ALLY` here: it hits your **own partner**. The source has `TARGET_BOTH` in a ternary, so grepping misses it. |
| "Wide Lens / Zoom Lens are inert" | `BUFF_ACCURACY_ITEMS` gave both a job on the *attacker's* side of the PP economy: Wide Lens cancels the flat evasion taxes, Zoom Lens those **plus** the whole stat-stage half while it moves second. Both also feed the INFO viewer. A roster test fails a set holding a lens its own ability makes redundant. BrightPowder is live too: it taxes attackers a PP. |
| "This species has no innate row / no sets" | See "Resolve the constant first" in Batch reviews. |
| "A form's ability slot is free to override if the ability is redundant" | Check `form_change_tables.h` first. Cherrim's Overcast ↔ Sunshine change is gated on `ABILITY_FLOWER_GIFT`, so overriding that slot would strand it in one form. |
| "No Guard is inert — every move hits anyway" | **Live, and good.** It hits through Fly, Dig, Dive, Bounce and Phantom Force (for either side), zeroes the evasion PP tax, and under `BUFF_NO_GUARD` turns lost accuracy into power. |
| "This canon ability is missing from the row, so it is a gap" | **Another innate may make its trigger impossible.** Inner Focus never flinches, so an innate Steadfast can never fire (Riolu line); Own Tempo is never confused, so it kills Tangled Feet (Spinda). Both omissions are deliberate and pinned by tests, but an added innate only invalidates such a test's `ASSUME`, turning a pass into `ASSUMPTIONS_FAILED`, so watch the passed count too. |

### The `DETERMINISTIC_*` regime — what actually changes for set-building

`include/config/deterministic.h` is the **source of truth**: every flag's `#define`
carries a comment describing its exact rule. Read the relevant one before claiming a
move or item behaves a certain way, and cite it (or the effect site it names) where a
proposal turns on a mechanic. This section is a map.

**The general rule: `DETERMINISTIC_*` flags CONVERT probabilistic mechanics into
deterministic ones. They rarely delete them.** Before concluding anything is dead under
one, look for what it was rebuilt into: Blunder Policy was rearmed onto Protect and
immunities, Focus Band became a Sash, Quick Claw a consumed one-shot that turns on
Unburden.

**The "strong hit" gate** is one shared condition behind several flags
(`DeterministicAdditionalEffectApplies()` in `src/fork/deterministic_moves.c`):

> the hit was **super effective** — or, for a move type that can *never* be super
> effective (Normal), the move is **STAB**.

It governs **secondary effects**, **flinch**, and **high-crit-ratio moves** alike.

**The four traps:**

1. **Secondary effects are GATED, not guaranteed.** A chance-based additional effect
   lands only through the strong-hit gate: Fire Punch burns only a Fire-weak target, Body
   Slam paralyzes only from a Normal-type user. Effects at ≥100% are unchanged, and Serene
   Grace / the Pledge Rainbow bypass the gate. **Never build a set around a secondary
   landing on a neutral target.**
2. **Crits have three separate routes, and the crit *stage* is the dead one.** The odds
   table only reaches 1/1 at **crit stage 3**, so stacking +1s never gets there. What
   *does* fire:
   - **The strong-hit gate.** A move with any high crit ratio
     (`GetMoveCriticalHitStage(move) > 0`: Slash, Night Slash, Leaf Blade, Cross Poison,
     Attack Order, Stone Edge …) **always crits on a super-effective hit**, or from a STAB
     user for Normal-type moves.
   - **Crit items**, via `DETERMINISTIC_HOLD_EFFECTS`: first landed attack crits, item
     consumed.
   - **Guaranteed sources**: always-crit moves, Laser Focus, Focus Energy / Dragon
     Cheer (one-shot), Super Luck on its first turn, and **Merciless vs. a poisoned
     target**.

   The AI deliberately does *not* foresee high-crit crits (`!ctx->aiCalc`), so those moves
   are quietly better against it than it expects.
3. **Accuracy and evasion were TRANSFORMED, not deleted — they are a PP economy now.**
   Every move that reaches the accuracy roll hits, but max PP is scaled by base accuracy
   (`CalculatePPWithBonus`, `src/pokemon.c`), and accuracy/evasion *stages* shift the PP
   each use costs. So **everything keyed on accuracy is still live**: No Guard, Keen Eye /
   Compound Eyes / Illuminate (which ignore an evasive foe's tax), evasion items, and
   Effect Spore.

   **Picking between the strong-but-short move and the reliable one** (power / in-battle
   PP). Look at sets on both sides of every pair; each side has some in the wrong place.

   | Pair | Default |
   |---|---|
   | Thunder 110/11 vs Thunderbolt 90/24; Fire Blast 110/**6** vs Flamethrower 90/24; Hydro Pump 110/**6** vs Surf 90/24 (or Muddy Water 90/12 in doubles) | The short one on offence-first sets (Choice, Life Orb, Magnet, gems, Sash, Booster) and as coverage. The reliable one on sets built to last (Leftovers, Assault Vest, healing berries, Black Sludge, recovery, Substitute) and support sets. Pressure, a common innate, doubles the cost per use. |
   | Blizzard 110/**4** vs Ice Beam 90/16 | **Ice Beam.** Four shots is too few for coverage, and Ice coverage mostly hits types whose legendaries carry Pressure. Blizzard only on an Ice-type offence set, preferably beside Freeze-Dry. |
   | Focus Blast 120/4 vs Aura Sphere 80/32 | **Focus Blast**: 50% stronger, drops Sp. Def on every super-effective hit, and Sheer Force boosts it. Aura Sphere where the set fires its Fighting move repeatedly (Virizion's Assault Vest set, Reuniclus's Calm Mind set), with Mega Launcher (120 power), and on Lucario, whose signature it is. |
   | Hurricane 110/11 vs Air Slash 75/22 | **Hurricane**, on bulky sets too. Air Slash with Serene Grace or Sharpness, and on Rotom-Fan, whose form move it is. |
   | Gunk Shot 120/6 vs Poison Jab 80/32 | **Gunk Shot**, but flavor decides most sets: Gunk Shot is hurling filth, Poison Jab a stinger, horn or arm. Poison Jab also with Tough Claws; it makes contact, for better or worse. |
   | Stone Edge 100/6 vs Rock Slide | Stone Edge on singles-only sets (super-effective, it always crits); Rock Slide, a spread move, on doubles-capable ones. |
   | Leaf Blade 90/24 vs Power Whip 120/12 | **Leaf Blade**: its crit wins on Grass's super-effective targets. |
   | Megahorn, Power Whip, Poltergeist 110/6 | Mostly gated by flavor: a horn, vines, a ghost. Sharpness X-Scissor (120/24) beats Megahorn. |
   | Head Smash 150/6 vs Stone Edge; Brave Bird 120/24 vs Dual Wingbeat 80/14 | The recoil move on a **Rock Head** species, where it reads right (not Marowak's bone club). Without Rock Head, Dual Wingbeat stays on non-birds and on Defeatist Archeops. |
4. **Deterministic ≠ the same.** A paralyzed mon keeps its Speed and never freezes up,
   but moves later in its priority bracket and burns PP faster. Check the direction of
   each change before leaning on it.

| Flag | What it means for a set |
|---|---|
| `DETERMINISTIC_ADDITIONAL_EFFECTS` | Secondaries (flinch included) land **only through the strong-hit gate**. ≥100% effects unchanged; Serene Grace / Pledge Rainbow bypass it. |
| `DETERMINISTIC_FLINCH` | Anti-lock cap: a gated flinch can't be re-applied to a target that flinched last turn. Fake Out and ≥100% flinches are exempt. Inner Focus / Shield Dust / Covert Cloak unchanged. |
| `DETERMINISTIC_CRITICAL_HITS` | Crits only when guaranteed (trap 2). Battle/Shell Armor and Lucky Chant still block. |
| `DETERMINISTIC_HOLD_EFFECTS` | Chance items become guaranteed **one-shots**, then are consumed. Crit items (Scope Lens/Razor Claw, Lucky Punch, Leek) → first landed attack crits. Focus Band → a Sash that works from **any** HP, entry turn only. Quick Claw → first in bracket, entry turn. King's Rock/Razor Fang → one guaranteed flinch (bypasses the anti-lock cap). Lansat → next attack crits. Blunder Policy arms on Protect/immunity/semi-invulnerable "blunders". Starf raises the highest stat. |
| `DETERMINISTIC_ABILITIES` | Contact-status abilities **always attempt**: Poison Point, Poison Touch, Static, Flame Body, Cute Charm (gender requirement dropped), Toxic Chain, Cursed Body. Effect Spore instead lowers the **contact attacker's accuracy** by one stage (no status). Shed Skin always cures; Harvest always recovers. Stench and Quick Draw always fire, but only on the first turn on the field. Rivalry keys off shared **type**, not gender. Moody is a fixed swing. |
| `DETERMINISTIC_MOVE_RESULTS` | 2–5 hit moves always hit **3** times — **5** with Loaded Dice or Skill Link (Population Bomb: 5, or 10). **Protect-family always fails on consecutive turns.** Binding moves last 4 turns, 7 with Grip Claw. Rampage 2 turns. Speed ties resolve on a fixed ladder. Roar/Whirlwind/Dragon Tail drag the next party member **in slot order**. |
| `DETERMINISTIC_STATUS` | Sleep is a fixed `DETERMINISTIC_SLEEP_TURNS` (3), but the wake-up turn is an acting turn, so it costs the target **2** actions. Rest is exempt. Confusion = one 60-BP self-hit (`BUFF_CONFUSION_SELF_DAMAGE`) on the battler's next action of any kind, which still happens; it then lingers and snaps out on the action after. Infatuation lasts 2 actions and halves damage instead of blocking it. |
| `DETERMINISTIC_PARALYSIS` | **No full-paralysis and no Speed drop.** Paralysis costs +1 PP per move and −1 priority. Quick Feet is exempt from both. |
| `DETERMINISTIC_ACCURACY_EVASION` | The PP economy (trap 3). OHKO moves deal 40% max HP and keep their immunities. Formerly-50% moves (Zap Cannon, Inferno) gained a recharge turn. |
| `DETERMINISTIC_DAMAGE` | Damage roll is fixed at 92% on turn 1 and **+1% per turn, uncapped**, so it passes 100% from turn 10. Rewards sets that survive to snowball. |

### Signature type items — locked to one species (`BUFF_SIGNATURE_TYPE_ITEMS`)

These boost their type by `BUFF_TYPE_BOOST_PERCENT` (+40%) **only for the species they
belong to**. Off that species they do *nothing at all*, and CI fails the set.

| Item class | Only works on |
| --- | --- |
| The 17 Plates | Arceus |
| The 17 Memories | Silvally |
| The 4 Drives | Genesect |
| Soul Dew | Latias, Latios |
| Adamant Orb / Crystal, Lustrous Orb / Globe, Griseous Orb / Core | Dialga, Palkia, Giratina |

- **Never give one to another species**, even when competitive analysis suggests it.
- **Do give it to the species it belongs to**: a two-type item beats a generic type item
  on any set splitting its damage across both boosted types (both Lati@s Calm Mind sets
  hold Soul Dew).
- **A Drive does not re-type Genesect**, only Techno Blast, so it is +40% *off*-STAB. A
  Memory and a Plate re-type their holder, so those are +40% *on top of* STAB.

### Free gimmicks — a set *may* use a gimmick, but is NOT guaranteed to (`FEATURE_FREE_GIMMICKS`)

Battle transformations need no held item here, so any eligible set _may_ Mega Evolve,
Dynamax or Terastallize from turn one via the gimmick picker. **But each gimmick type is
once per trainer per battle, and each mon gets one** (`HasTrainerUsedGimmick()` and
`monGimmickUsed`, `src/battle_gimmick.c`). So every Mega-capable teammate competes for the
one Mega, and a mon that Dynamaxes or Terastallizes cannot also Mega Evolve. Regular
Battle Factory opponents get no gimmicks at all; they are reserved for the bosses
(`B_FRONTIER_BOSS_ONLY_GIMMICKS`, see [`FREE_GIMMICKS.md`](FREE_GIMMICKS.md)). Regular
Battle Tower opponents use them all.

> **Therefore: build the set for the BASE form, and treat every gimmick as upside.**
> A set must hold up in a battle where it uses no gimmick at all. Check every set
> against the base stat line first: a physical Venusaur set reads fine off Mega's 100
> Atk and is *unplayable* off base Venusaur's 82.
>
> A corollary: **do not "fix" several of a species' sets sharing one spread.** Three
> Venusaur sets running Bold 252 HP / 252 Def is a deliberate hedge.

Three further consequences:

1. **A "Mega" set is authored on the *base* species** (`SPECIES_CHARIZARD`, not
   `_MEGA_X/_Y`) holding a real competitive item. Don't "fix" a base set that looks like
   it lacks its Mega's tools; check what it Megas into first.
2. **For a multi-Mega species, the form is chosen by Attack vs Sp. Atk** (physical →
   **X**, special → **Y**, tie → **X**; see `test/fork/free_gimmicks.c`), so the EV spread
   and nature *steer* it. A special Charizard becomes Mega Y, whose **Drought** sets its
   own sun.
3. **After Mega Evolution the Mega form's rows are what's live**: `gBattleMons[].species`
   is the `_MEGA_*` constant, so the **innate row and ability come from that form**. Tune
   the Mega's innates (Step 1) to how its steered set plays.

---

## Wrap-up — apply, open the PR, then act on the review

### 1. Apply and verify

- Apply the edits for all three steps, then run `make check TESTS="Frontier extended
  roster"` and `make check TESTS="Innate"`, and let CI run the full suite. Any new/changed
  config-gated code also needs both flag states built, per `AGENTS.md`.
- **Update `fork-docs/FORK.md`** only if the change is worth indexing; a per-line data
  tweak rarely is.
- **One line per branch/PR** unless the maintainer says otherwise: branch
  `claude/<line>-line-review`, PR against the fork's `master`. A **batch** is the standing
  exception (see "Shipping the batch").

### 2. Write the PR body — it is the review surface

This is where the maintainer sees the reasoning for the first time, so it has to stand on
its own. **Every per-line section carries these four fields.** *"Nothing"* is a legal
value for any of them; leaving one out is not, because an absent field and one never
considered look identical:

```
## #NNN–NNN <Line name>
Innates:  <what changed, or "no changes" and why the row stands>
Override: <what changed, or "no changes">
Sets:     <Part A verdicts incl. keep-as-is, then Part B additions>
Media:    <medium + specific action, flagged as recall — or "no usable media evidence">
```

- **For each pick, the flavor evidence that carries it:** the repo's `.description`
  quoted verbatim, the canon-user count for an ability, and any wider-media evidence
  (sourced, or **flagged as recall**). A reviewer should be able to reject a pick without
  opening the source files.
- **Part A verdicts**, including the *keep as-is* ones.
- **Record what you rejected, and why.** It is a **record, not a veto**: a later pass may
  raise a dropped candidate again. A rejection on a durable *structural* ground (e.g. a
  transformation ability; see the "Identity / form / type-transform" bucket in
  `INNATE_ABILITIES.md`) goes in the relevant doc instead, where it binds future passes.
- **Open questions** — the coin-flip picks you resolved yourself.
- **On a long batch, collapse the "no changes" lines into a table**, one row per line
  saying what was checked and why it stands, and **open with the numbers**: lines changed
  vs. unchanged, and a count of each defect class found (missing rows, restorations,
  ally-hitting moves, duplicate sets, one-set species).
- **Note the save-index cost when adding frontier sets.** Sets are inserted at the
  species' dex position and saved rentals reference entries by array *index*, so any
  insertion invalidates an in-progress rented team in an existing save.

### 3. Act on the review

Expect rejections; flavor is subjective and most first-pass picks don't survive.

- **Apply requested changes on the same branch and push** — don't open a second PR
  for the same line.
- **Respect the step coupling when reworking.** A rejected innate can invalidate the
  override that assumed it and the set that named that override; re-derive forward
  rather than patching the one row that was commented on.
- **A rejected candidate goes into the PR body's rejected list**; a *structural* one goes
  in the relevant `fork-docs/` doc.
