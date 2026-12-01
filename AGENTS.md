# Development in this fork

Read [CLAUDE.md](CLAUDE.md) for the shared project conventions, design priorities, test expectations, and upstream-sync notes. Its Claude-specific tool names, slash commands, and session hooks describe how Claude runs that workflow. Use the corresponding tools available in your session.

- Start feature work with the [fork feature index](fork-docs/FORK.md). Scope searches to the relevant source or test directories and read large data tables in slices.
- Prioritize flavor and fun for single-player battles while keeping fights against the AI interesting and winnable.
- Target `Gastly92/pokeemerald-expansion:master` for pull requests. Upstream `rh-hideout/pokeemerald-expansion:master` is the sync source. For an upstream sync, read the [sync procedure](.claude/skills/sync-upstream/SKILL.md) directly if its slash command is unavailable.

## Build and test

- On a local machine, follow [INSTALL.md](INSTALL.md) for your OS.
- For a fresh Debian/Ubuntu cloud checkout with sudo and package access, run `bash scripts/setup-dev.sh` from the repository root as the environment setup command. Claude's remote SessionStart hook calls the same script.
- Build with `make`. During development, iterate with `make check TESTS="<name>"`. Run `make check` before pushing code changes and follow the full build and test checklist after an upstream sync.
