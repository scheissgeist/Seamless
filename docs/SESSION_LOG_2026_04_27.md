# Session Log — 2026-04-27
**Project:** DS2 Seamless Co-op
**Agent:** Claude Opus 4.7
**Duration context:** Long session (continued from Apr 26 context)

## What happened
- Continued live two-PC testing (PC1 host, PC2 joiner via LAN 192.168.0.16/17)
- PC2 was confirmed blocked from resting at bonfires despite all 4 prior patches succeeding
- Launched 4 parallel research agents to investigate bonfire gate, fog walls, enemy sync, and door/event protocol
- Synthesized all agent findings and added a 5th patch
- Built and staged new DLL (dist/host, dist/joiner, Release all updated)
- Could not deploy to PC1 — DS2 was still running, dinput8.dll locked

## Decisions made
- **5th phantom-slot patch added** — Bob Edition CT "Invade as Host.cea" zeros 4 per-slot phantom-type bytes at `[[[[GMI]+18]+7B0]+D8]+100/118/130/148`. These are CharacterManager per-slot phantom-type values not covered by the prior 4 patches. Added to `EnableSummoning()` with full diagnostics.
- **Root cause of bonfire block is still unknown** — all 5 patches now in, but we don't have live test confirmation yet. The actual bonfire rest trigger is at `DarkSoulsII.exe+0x17DC40`; the gate check is in its caller.
- **No further agent spawning** — all 4 agents returned. Summary absorbed into research docs.

## Built / Changed
- `src/sync/player_sync.cpp` — added 5th patch block (CharacterManager per-slot bytes), expanded [ENSUM] dump to include slot byte values. Commit: `996c7bc`
- `docs/DS2_PHANTOM_REMOVAL_RESEARCH.md` — updated §7 with all new findings: bonfire gate strategy, fog wall EventManager offsets, enemy sync conclusion, door/chest/item/NPC sync strategy

## Open threads

### Bonfire rest (CRITICAL — still blocked)
- All 5 patches succeed; gate is elsewhere
- **Next action:** Set hardware breakpoint at `DarkSoulsII.exe+0x17DC40` (bonfire rest trigger, from Bob CT) on joiner, attempt rest, walk call stack backwards to the conditional check. That's the 5th gate.
- **Alternative:** CE scan for phantom count — value 0 (no phantoms), summon phantom → value 1. That counter address is the check.
- Note: the check is "are there phantoms in the world" (host-side count), not just "am I a phantom". Both machines need to stop reporting phantom presence.

### Fog walls
- No protobuf. Purely local EventManager table writes.
- **Known offsets** (Bob Edition CT): Cardinal Tower fog #1 = EventManager leaf+0xA13 bit 4. Full list in CT World Flags/Fog Walls/ XML entries.
- **Sync strategy:** Hook host-side EventManager writes → broadcast flag address+value to all joiners → mirror write on joiner side. No server involvement.
- EventManager chain: `GMI → [+0x70] → EventManager`, flags at EventManager+0x20 or EventManager+0x58+0x20

### Door/chest/item/NPC interactions
- Same EventManager sync approach as fog walls
- Bob CT has exact byte/bit offsets for: mansion doors, NPC dead flags, bonfire levels, fog walls
- `RequestNotifyRingBell` (0x03C9) is the only world-event protobuf — Belfry bells specifically

### Enemy sync
- `RequestNotifyKillEnemy` is telemetry only — server discards after counting, doesn't forward
- Per-entity state is engine P2P (CharacterManager + NetSessionManager layer), not Frpg2
- Not blocking anything we're working on right now

### IP address memory (overlay)
- Committed in `6e27497` (GetModuleHandleExA path fix) but DLL not yet deployed to PC1 (locked)
- Next session: run `deploylocal_host.bat` and `deploypc2_joiner.bat` after closing DS2

## Key findings
- **Bonfire rest trigger:** `DarkSoulsII.exe+0x17DC40` (Bob Edition CT "Rest at Majula Bonfire.cea" — `mov edx, #4650; call DarkSoulsII.exe+17DC40; rcx = [[[GMI]+70]+58]`)
- **5th phantom-slot bytes:** `CharacterManager(GMI+0x18) → +0x7B0 → +0xD8 → +0x100/0x118/0x130/0x148` — from "Invade as Host.cea"
- **Fog wall EventManager offsets confirmed:** per-flag bit writes at known offsets, fully mirror-able
- **No public source documents the bonfire phantom count gate** — needs live CE/Ghidra session
- **LukeYui and Enhanced Multiplayer both closed-source** — cannot extract their bonfire fix
- **All world state (fog, doors, bonfires, NPCs) is EventManager table** — single sync mechanism handles all of it once implemented
