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

**Environment status (2026-07-28): pre-flighted and green.** Both machines carry identical DLL
`5e509590`, matching key `96dbaef0`, and point at PC1's Tailscale address `100.110.37.122`. The
server listens on 50000/50005/50031 and PC2 was confirmed — from PC2, over WinRM — to reach all
three, plus **UDP 27015 verified in both directions** with real datagrams (that is the P2P sync
channel; the TCP login ports say nothing about it). `devloop.bat` runs clean end to end.

**Addressing is Tailscale, deliberately.** Sean moved house between the April tests and now,
which is what drifted the LAN IPs and broke login. Tailscale IPs are per-device and survive a
move; the two machines are connected directly over the local LAN anyway, so there is no latency
cost. Do not "fix" these back to `192.168.0.x`.

**Latent:** PC1's Ethernet is classified `Public` after the move, but the Public and Private
firewall profiles are currently *disabled*, which is why inbound works. If the firewall is ever
re-enabled, 50031 and 27015 will be blocked and the symptom is the same generic "service is not
available" popup. Add inbound allow rules scoped to the Tailscale interface if that happens.

Getting there required fixing three silent breakages that every record said were fine: a stale
DLL in PC1's game folder, a deploy script that could not run (LF line endings vs `cmd`'s goto),
and a host address that had drifted with DHCP. See `docs/SESSION_LOG_2026_07_28.md`. The lesson
is durable: **the environment is a read path, and it goes stale silently.** Re-verify by hash and
by reachability from the far machine before trusting any "deployed" claim in a log.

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

1. **Play it.** `devloop.bat build`, then in one sitting test bonfire rest as guest, guest death,
   and a real boss kill. Six patches have been "deployed, unconfirmed" across three sessions and
   a single live session closes all of them. This is the only thing standing between the project
   and knowing where it actually is. *(Sean's hands — two PCs)*
2. Run `tools/ghidra_respawn_finder.py`; triage for a function that writes `[reg+0x16C]` **and**
   appears in the `exe+0x17DC40` callgraph. Unblocks true in-world respawn. *(Sean's hands — Ghidra)*
3. Rotate the BATCOMPUTER password; decide public-vs-private for the repo. *(Sean's hands)*

Two things to watch in the log during that first session, because neither has executed yet:
- `PatchRegistry: '<name>' PATCHED at exe+0x...` — four lines expected on session create. A
  `MISMATCH` line means the exe changed and that patch was correctly refused.
- `TeamType resolved via CT pointer chain` — the deterministic path. If instead you see
  `TeamType accepted at ...` the sweep fallback ran, and if you see the ambiguity warning
  then nothing was written and phantom permissions are unpatched.

Done 2026-07-28: the three crash bugs (`_TRUNCATE`, `stoi` guards, loader-lock shutdown);
the environment repair; `PatchRegistry` (exe fingerprint gate, full-instruction verify,
rollback, single audit point); TeamType no longer writing to unidentified memory; devloop
`verify_keys` gate, launch verification and honest `stage_dist`; `tail_logs` truncation
reset and its own drive letter; README/PROCESS/CODE_REVIEW/HANDOFF/CHANGELOG corrections;
`docs/DEVLOOP_SETUP.md`; password masking; RSA key-slot overrun guard; transient sync
faults retried instead of disabling co-op for the session; module-relative file paths;
phantom-left ambiguity logged; overlay shows the configured port.

Two review findings were corrected rather than fixed, because checking them showed the
reports were wrong: the CWD/relative-path defect did not exist (CWD is the Game folder),
and the `OnPhantomLeft` bug is display-only, not a session desync.

## Where state lives

- **This file** — the axis. Ship criterion, phase, constraints.
- `docs/PROJECT_REVIEW_2026_07_27.md` — full audit with file:line evidence for everything above.
- `docs/DEVLOOP_SETUP.md` — cold start for the two-PC harness, plus the environment
  verification checklist and the common-failure table.
- `docs/SESSION_LOG_YYYY_MM_DD.md` — per-session narrative. The Apr 27 log holds the most recent
  open threads.
- `docs/DS2_PHANTOM_REMOVAL_RESEARCH.md`, `docs/DS2_REVERSE_ENGINEERING_RESEARCH.md` — RE findings.
- `C:\Users\seanw\.claude\projects\e--Seamless\memory\` — durable cross-session facts (verified
  offsets, crash history, RSA key sync).

**`README.md`, `PROCESS.md`, `CODE_REVIEW.md`, and `CHANGELOG.md` are stale** (Feb 4 era) and
describe an architecture the project abandoned in April. Do not trust them until section 5 of the
review doc is addressed.
