# PROJECT NORTH STAR — DS2 Seamless Co-op

**Read this before your first edit of any session.** Last updated: 2026-07-27 (Claude Fable 5).

---

## Ship criterion

**Two people play through Dark Souls II: Scholar of the First Sin together, start to finish, without
either of them being kicked back to their own world.**

That is the whole product. Not "the DLL loads," not "the patches confirm in the log," not "the session
survives." Two humans, one playthrough, no forced separations.

Concretely, "done" means all of these hold in a live two-PC session:
- Guest can rest at a bonfire without being ejected.
- Guest dies -> respawns at the host's last bonfire, **in the host's world**.
- Boss dies -> guest stays.
- Fog walls, doors, and chests behave consistently for both players.
- Either player can place a sign and be summoned by the other.

## Current phase

**Phase: unblock core co-op loop.** Not distribution, not polish, not multi-phantom.

The mod already achieves: custom ds3os-server login (with RSA key sync), session persistence via
disconnect-blocking, host death/respawn, 6-player cap patch, overlay/soapstone/name sync, and a
one-command two-PC dev loop.

What still breaks the playthrough:
1. Guest cannot rest at bonfires (5th phantom-slot patch deployed 2026-04-27, never live-tested).
2. Guest death sends them home instead of respawning in-world (partial fix `b6269c4`).
3. Sign visibility is asymmetric (workaround: host places, guest summons).
4. World state — fog walls, doors, chests, event flags — is not synced at all.

The project has been idle since 2026-04-27. Treat every "deployed" claim in the session logs as
**unverified until re-checked against the live environment** (DLL timestamps in both game folders,
`Server.exe` up with `verify_keys.bat` passing, WinRM agent alive). LAN IPs changed mid-project.

## Forbidden moves

- **Do not push `main` to the public remote without deciding visibility first.** The repo is PUBLIC,
  `AGENTS.md` (unpushed, commit `ccefb0a`) contains Sean's medical and genetic data, and the
  `origin/main` tip already leaks an SMB password. See `docs/PROJECT_REVIEW_2026_07_27.md` section 2.
- **Do not patch a fixed RVA without verifying the full instruction bytes at that site.** There is no
  version check on `DarkSoulsII.exe` — byte verification is the only guard against a game update
  silently corrupting memory.
- **Do not write to a game memory address whose identity you have only inferred from its value.**
  "The write stuck" is not identity confirmation.
- **Do not suppress a protobuf message without checking whether a state machine is waiting on its
  ack.** This has caused three separate hangs (boss-kill respawn, sign teardown crash, death camera).
  It is the project's signature failure mode.
- **Do not claim a patch works because the log says `PATCHED`.** That line means bytes were written,
  not that the gameplay behavior changed. Confirmation requires a live two-PC session.
- **Do not commit credentials, keys, or personal data.** `local.env.bat` is the gitignored home for
  machine-specific values; it has never been committed and must stay that way.

## Approved next moves

In order — each is unblocked and needs no decision:

1. Rotate the BATCOMPUTER password; decide public-vs-private for the repo. *(Sean's hands)*
2. Fix the three crash bugs: `_TRUNCATE` on the `strncpy_s` calls, guards on `std::stoi`, and the
   detach-path thread joins. Local, testable at build time.
3. Add `verify_keys.bat` to `devloop.bat` before the server start (one line), and the truncation
   reset in `tail_logs.ps1` (two lines).
4. Run `tools/ghidra_respawn_finder.py`; triage for a function that writes `[reg+0x16C]` **and**
   appears in the `exe+0x17DC40` callgraph. *(Sean's hands — Ghidra)*
5. One two-PC live session that tests bonfire rest, guest death, and a real boss kill. Record results
   so those threads finally close.
6. Rewrite `README.md` / `PROCESS.md` to describe the custom-server architecture the code actually uses.

## Where state lives

- **This file** — the axis. Ship criterion, phase, constraints.
- `docs/PROJECT_REVIEW_2026_07_27.md` — full audit with file:line evidence for everything above.
- `docs/SESSION_LOG_YYYY_MM_DD.md` — per-session narrative. The Apr 27 log holds the most recent
  open threads.
- `docs/DS2_PHANTOM_REMOVAL_RESEARCH.md`, `docs/DS2_REVERSE_ENGINEERING_RESEARCH.md` — RE findings.
- `C:\Users\seanw\.claude\projects\e--Seamless\memory\` — durable cross-session facts (verified
  offsets, crash history, RSA key sync).

**`README.md`, `PROCESS.md`, `CODE_REVIEW.md`, and `CHANGELOG.md` are stale** (Feb 4 era) and
describe an architecture the project abandoned in April. Do not trust them until section 5 of the
review doc is addressed.
