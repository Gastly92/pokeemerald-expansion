# Development in this fork

Read [CLAUDE.md](CLAUDE.md) for the shared project conventions, design priorities, test expectations, and upstream-sync notes. Its Claude-specific tool names, slash commands, and session hooks describe how Claude runs that workflow. Use the corresponding tools available in your session.

- Start feature work with the [fork feature index](fork-docs/FORK.md). Scope searches to the relevant source or test directories and read large data tables in slices.
- Follow the shared branch ownership, pull request review, `FORK:` / `UPSTREAM:` tags, and `fork-docs/FORK.md` entry rules in [CLAUDE.md](CLAUDE.md).
- Target `Gastly92/pokeemerald-expansion:master` for pull requests. Upstream `rh-hideout/pokeemerald-expansion:master` is the sync source.
- For repeatable work, read the matching procedure under `.claude/skills/`, including [upstream sync](.claude/skills/sync-upstream/SKILL.md), [line review](.claude/skills/line-review/SKILL.md), and [innate flavor](.claude/skills/innate-flavor/SKILL.md). Follow it directly if the slash command is unavailable.

## Build and test

- On a local machine, follow [INSTALL.md](INSTALL.md) for your OS.
- For a fresh Debian/Ubuntu cloud checkout with package access and root or sudo, run `bash scripts/setup-dev.sh` from the repository root as the environment setup command. Claude's remote SessionStart hook calls the same script.
- Build with `make`. During development, iterate with `make check TESTS="<name>"`. Follow the CI and upstream-sync verification rules in [CLAUDE.md](CLAUDE.md).
