# MarketSim documentation package — owner instructions

This package contains six project-context documents plus one optional Antigravity bootstrap prompt.

## Files

- `PROJECT_OVERVIEW.md`
- `ARCHITECTURE.md`
- `CURRENT_STATE.md`
- `ROADMAP.md`
- `DECISIONS.md`
- `AI_HANDOFF.md`
- `ANTIGRAVITY_START_PROMPT.md` (additional convenience file)

## Install into the local project

1. Back up your current local `MARKET_SIM` folder or ensure it is safely recoverable.
2. Copy the six core Markdown files into the root of the actual local `MARKET_SIM` repository, alongside `README.md` and the CMake file.
3. If a `CURRENT_STATE.md` already exists, preserve a copy of it before replacing it with this updated version.
4. Do not replace source code or delete `ProjectContext/` as part of this documentation step.
5. Open the existing `MARKET_SIM` workspace in Antigravity and paste the contents of `ANTIGRAVITY_START_PROMPT.md` into a new conversation.
6. Let Antigravity perform only the safe Git status check requested by the prompt.

## Important snapshot caveat

The documents were prepared from `MARKET_SIM(2).zip`, not by directly reading the live filesystem inside your Antigravity workspace. The ZIP snapshot's Git status contained 74 modified tracked files and one untracked `ProjectContext/` directory. Your current local workspace may now differ. Check before replacing files or creating a baseline commit.
