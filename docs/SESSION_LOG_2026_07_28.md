# Session Log — 2026-07-28

**Project:** DS2 Seamless Co-op
**Agent:** Claude Fable 5
**Duration context:** Long session (project review → environment repair)
**Starting HEAD:** `f0e9e7a` (2026-04-27) — repo had been idle exactly 3 months

## What happened

Sean asked for a project assessment, then "what's next for getting DS2 Seamless Co-op going."

The assessment ran as a 20-agent workflow (5 parallel reviewers over docs/status, C++ source,
memory offsets, tooling, and repo hygiene; 15 adversarial verifiers re-deriving every
high-severity claim). Output is `docs/PROJECT_REVIEW_2026_07_27.md`.

The answer to "what's next" turned out to be: **the two-PC environment was broken in three
independent ways, none of them recorded anywhere, and every one of them would have been
misread as a mod bug during a live session.** All three are now fixed and verified end to end.

## Key findings

### 1. PC1's game folder had a stale DLL (silent)
The Apr 27 Session 2 build staged to `dist/` but was never deployed. Installed DLL was
`fd4e1b79` (Apr 27 01:15); the build with the guest-death fix was `7d443c77` (01:45). A
`grep` for the fix's log string confirmed it was absent from the installed binary.

**Consequence had this not been caught:** testing guest death would have exercised the
pre-fix DLL and looked like commit `b6269c4` failed.

### 2. Every `.bat` in the repo had LF-only line endings
`cmd.exe` seeks batch files by byte offset assuming CRLF terminators. With LF-only files,
each `goto` lands one byte late and eats the first character of the target line.
`deploylocal_host.bat` failed with:

```
'c1_var_ok' is not recognized as an internal or external command,
'EM' is not recognized as an internal or external command,
[deploylocal_host] DarkSoulsII.exe not found at
```

(`goto pc1_var_ok` → `c1_var_ok`; `REM` → `EM`.)

**Note on the diagnosis:** the first theory — "LF breaks goto, universally" — was wrong.
`verify_keys.bat` has 7 gotos, is also LF-only, and runs clean (exit 0). That contradiction
was named before proceeding rather than explained away. The conversion was then validated
empirically: convert `deploylocal_host.bat` alone → rerun → `deploy OK`, exit 0. Only after
that single-file proof were the other 18 converted. `.gitattributes` now pins `*.bat`,
`*.cmd`, `*.ps1`, `*.vbs` to `eol=crlf`; there was no `.gitattributes` before and
`core.autocrlf=true` alone was not preserving CRLF for these files.

### 3. PC1's LAN IP drifted, breaking the login chain
- PC1 is now `192.168.0.227` (was `192.168.0.16`, per commit `13d517d`)
- `dist/host/Server/Saved/default/config.json` still advertised `192.168.0.16` in both
  `ServerHostname` and `ServerPrivateHostname`
- `dist/joiner/ds2_seamless_coop.ini` still dialed `192.168.0.16`
- `Release/Server/.../config.json` still had the dead Hamachi address `25.35.223.224`

**Consequence:** login fails as the generic "DARK SOULS II service is not available" popup —
the same symptom as the Apr 6 RSA-key incident but a completely different cause. Worth
recording: that symptom is not diagnostic. It means "client could not complete login," and
both a key mismatch and an unreachable host produce it identically.

A contradiction surfaced here too and is worth keeping: `ping 192.168.0.17` (PC2's recorded
IP) returned **"Destination host unreachable"** while the SMB share to `\\BATCOMPUTER`
mounted and copied four files successfully. Resolution: PC2 is reachable by hostname via
Tailscale MagicDNS; the recorded `.17` is stale. Also note `ping` **exited 0** on those
unreachable replies — anything gating on ping's exit code would read PC2 as up.

**Decision: use Tailscale addresses, not LAN.** PC1 = `100.110.37.122`, PC2 = `100.88.45.60`.
Reasoning: the LAN address has now drifted twice and each time silently broke login;
Tailscale IPs are per-device and stable; `tailscale status` shows the two machines already
connected **directly** (`192.168.0.154:41641`), so there is no latency cost; and it keeps
working if either machine changes networks. `PC2_IP` in `local.env.bat` was left alone —
grep confirms nothing references it (only `local.env.example.bat` mentions it); everything
routes via `PC2_HOST=BATCOMPUTER`.

## Built / Changed

### Code — three crash paths (commit `f9abbb3`)
- **`src/network/peer_manager.cpp:139,143,432`** — `strncpy_s(dest, src, sizeof(dest))` is a
  constraint violation when the source is longer, and the release CRT fast-fails the process
  (verified empirically during review: exit `0xC0000409`). Reachable via a CJK character name
  (31 wchars → up to 93 UTF-8 bytes into a 32-byte field) or a password ≥46 chars (the field
  also carries `"|" + 17-digit steamId`). Now `_TRUNCATE`.
- **`src/core/mod.cpp`** — added a file-local `ParseU16` helper with range check and logged
  fallback; replaces three bare `std::stoi` calls on `max_players` / `port` / `server_port`.
  An ini typo previously terminated the game from `LoadConfig`.
- **`src/session/session_manager.cpp:114-126`** — the join-address port is user-typed from the
  overlay; `1.2.3.4:` or `1.2.3.4:abc` threw uncaught through the Present hook. Now guarded,
  falling back to `PeerManager::GetPort()`.
- **`include/network.h`** — added `GetPort()` accessor so the join default follows the
  configured port instead of a hardcoded 27015.
- **`src/core/dllmain.cpp` / `src/core/mod.cpp` / `src/ui/title_notifier.cpp` / `include/ui.h`** —
  `Shutdown(bool underLoaderLock)`. From `DllMain` we now signal threads and return without
  joining and without `MH_Uninitialize`: a join under the loader lock cannot complete
  (`LdrShutdownThread` needs the same lock) and freeing trampolines can crash a running game
  thread. Added `TitleScreenNotifier::SignalStop()` (detach, no join) and made `m_running`
  `std::atomic<bool>` — it was a plain bool written from two threads.

### Tooling
- **`devloop.bat`** — now calls `dist/host/verify_keys.bat` and aborts before starting
  `Server.exe` on failure. `StartServer.bat` always had this gate; devloop bypassed it, which
  is exactly how the Apr 6 key-mismatch session could have recurred.
- **`tools/tail_logs.ps1`** — resets the saved offset when a log shrinks. devloop truncates
  both logs every cycle, so the watcher was silently dropping output until the log regrew
  past its old size.
- **All 19 `.bat` files** — converted to CRLF; new `.gitattributes` pins it.

### Config
- `dist/host/Server/Saved/default/config.json` — `ServerHostname` + `ServerPrivateHostname`
  → `100.110.37.122`
- `Release/Server/Saved/default/config.json` — same (was dead Hamachi `25.35.223.224`)
- `dist/joiner/ds2_seamless_coop.ini` — `server_ip` → `100.110.37.122`, with a comment
  explaining why it is not a LAN address

### Docs
- `PROJECT_NORTH_STAR.md` — new (commit `fff0691`); ship criterion, phase, forbidden moves
- `docs/PROJECT_REVIEW_2026_07_27.md` — new; full 20-agent audit with file:line evidence

## Verification performed

Build: `build.bat` clean, no warnings or errors, staged to `dist/host`, `dist/joiner`, `Release`.

Deploy chain, by hash rather than by script exit code:
- PC1 game folder `dinput8.dll` = `5e509590c8e9de13c9e2fb258cb04767` = `dist/host` ✓
- Installed DLL contains all three fix strings (`death-triggered`, `loader lock`, `not a number`) ✓
- PC2 `dinput8.dll` md5 `5E509590C8E9DE13C9E2FB258CB04767` — identical to PC1 ✓
- PC2 `ds2_server_public.key` md5 `96dbaef0…` = server keypair ✓
- PC2 `ds2_seamless_coop.ini` → `server_ip=100.110.37.122` ✓

Server: started from `dist/host/Server`, listening `0.0.0.0` on 50000 / 50005 / 50031.

**Reachability tested from PC2, not inferred from PC1** (via WinRM `Invoke-Command` to
BATCOMPUTER): TCP 50031 ✓, 50000 ✓, 50005 ✓ to `100.110.37.122`. Remote agent running.
DS2 not running on either machine.

`devloop.bat nolaunch` full pass: exit 0, PC1 + PC2 deploys OK, logs truncated.

### Post-move network verification

Sean confirmed after the above that **he has moved to a new place since the last test**, which
is the actual cause of the IP drift in finding 3 and retroactively validates choosing Tailscale
over LAN addresses — per-device Tailscale IPs survive a physical move, DHCP leases do not.

That prompted checking the leg the TCP tests did not cover. The mod's peer-to-peer sync runs on
**UDP 27015**; login working over TCP says nothing about it. Both directions were tested with
real datagrams rather than inferred:

- PC2 → PC1: `UDP_RECEIVED from 100.88.45.60:63903 -> 'DS2C-PROBE-FROM-PC2'` ✓
- PC1 → PC2: `PC2_RECEIVED from 100.110.37.122 -> 'DS2C-PROBE-FROM-PC1'` ✓

Other post-move facts:
- **PC1's Ethernet is classified `Public`** by the new network (`Network 5`), the standard
  post-move reclassification. The Tailscale adapter is `Private`.
- **This currently does not block anything, because the Public and Private firewall profiles
  are both disabled** (`Get-NetFirewallProfile` → Domain=True, Private=False, Public=False).
  That is *why* PC2 can reach 50031 and 27015.
- **Latent risk, deliberately not "fixed":** if the firewall is ever re-enabled, inbound 50031
  and 27015 break and the symptom will be the same undifferentiated "service is not available"
  popup. No allow rules were added, because the evidence does not support the action today —
  the firewall is off, nothing is being blocked, and adding inert rules is a system-state change
  with no current effect. If the firewall gets turned on, add inbound allow rules for TCP
  50000/50005/50031 and UDP 27015 scoped to the Tailscale interface.
- `Advertise = False` in the server config, so the server is **not** listed on the public ds3os
  master server (`ds3os-master.timleonard.uk`). Sessions are private; no exposure from the move.
- Tailscale reports the two machines connected **directly** (`192.168.0.154:41641`) rather than
  via a relay, so routing is local-LAN speed despite using Tailscale addressing.

---

## Session 2 — 10:35 PDT (automog)

Sean said `2`. No `docs/AI_CHANNEL.md` exists (solo repo), tree was clean, so this went
straight to the next slices. Everything below is work that did **not** need Sean's hands;
the three items that do are unchanged and listed in Open threads.

### Patch safety — `PatchRegistry` (commit `00e7dd7`)

Four audit findings closed by one system rather than four separate patches. New
`include/patch_registry.h` + `src/utils/patch_registry.cpp` replace three open-coded
verify/protect/write routines.

- **Version gate.** `DetectGameVersion()` hardcoded `SteamLatest` with no hash, timestamp
  or size check. Now the PE `TimeDateStamp` + `SizeOfImage` are read at boot and every
  fixed-address write is refused on an unrecognised build, with a warning naming what goes
  inactive as a result.
- **Full-instruction verify.** The dismissal patch checked only the `E8` opcode before
  NOPing five bytes.
- **Rollback.** Original bytes recorded per site, restored on shutdown — skipped under the
  loader lock via the new `g_shutdownUnderLoaderLock` flag.
- **One audit point.** All exe writes funnel through `Apply()` and are enumerated in the log.

**Byte sequences are now sourced, not inherited.** The previous comments cited a Ghidra run
whose output file was never committed. All four were read out of the shipped binary via a PE
parse, then re-read **from the running process** to rule out SteamStub rewriting `.text` at
load (the `.bind` section is present, so this was a live risk — a stricter check that
mismatched would have *disabled* patches the loose check allowed):

| RVA | bytes | meaning |
|---|---|---|
| `0x191C87` | `E8 84 E7 FF FF` | `CALL 0x140190410` |
| `0x191D17` | `E8 84 C1 FF FF` | `CALL 0x14018DEA0` |
| `0x6AB0B6` | `C7 45 C3 03 00 00 00` | `MOV [RBP-0x3D], 3` |
| `0x6AB15B` | `C7 43 1C 03 00 00 00` | `MOV [RBX+0x1C], 3` |

Live bytes matched on-disk bytes at every site. This is also the **first committed evidence
for the two player-cap RVAs**, which review §7 flagged as having none.

Known-good fingerprint: `TimeDateStamp 0x6322EF1D`, `SizeOfImage 0x1D76000`, sha256
`0045931b8914504531b7864a9488d396dc50cbaf524964016e1d69c3d1173131`.

Retired `PatchPhantomReturnOnBossKill` deleted, replaced by a note on why it must not be
reinstated and a flag that `tools/ghidra_phantom_return_results.txt:187` still mislabels
`0x44EF7B` as "CURRENT NOP".

### TeamType no longer writes to unidentified memory (commit `9a175bf`)

The sweep wrote 0 to the **first** halfword holding 513 and accepted the address if the
write stuck — a test any writable halfword holding 513 passes identically (a soul count, an
item quantity, a timer), with the write landing before anything knew what it hit.

- Primary path is now the Bob Edition CT pointer chain from
  `memory/ce_teamtype_finding.md`: `NetSessionManager → [+0x20] → [+0x1E8] → [+0xB0] → +0x4D`.
- Accepted only on a **non-host** value. Zero is a valid team value but zero halfwords are
  everywhere; accepting one would let a mis-resolved chain get cached and permanently stop
  the sweep from finding the real field. A host needs no patch, so nothing is lost waiting.
- The sweep fallback is observe-only until confident: a candidate must hold 513 on two
  consecutive passes **and** be the only such halfword in the window. Multiple hits are
  logged as ambiguous and **nothing is written**.

**Not verified** — both paths need a live phantom session. The chain is transcribed from a
117-day-old note that itself says to re-verify. Failure mode is now "no patch applied"
rather than "unknown memory corrupted", so it is strictly safer either way.

### Dev loop reports failure instead of assuming success (commit `6ac03a3`)

- `stage_dist.bat` suppressed all three copy results and printed unconditional success, so a
  locked destination left a stale DLL in `dist/` that then went to both PCs. Now checks each
  copy, names failures, exits non-zero, and prints the staged DLL's timestamp and size.
  Failure path proven by injecting a bad destination → `FAILED to stage: joiner`, exit 1.
- New `verify_launch.bat`, called at the end of `devloop`: polls both logs for the mod's own
  completion banner and reports PASS/FAIL per machine. `devloop` previously fired two Steam
  URIs and declared success.

**Caught during testing:** `verify_launch` reported "PC1 mod ready" while the game was not
running — it matched a banner left in the log by an earlier session. That is the same
stale-read failure this whole session has been unwinding, in a checker written to detect it.
PC1 is now cross-checked against the live process. Both paths driven: FAIL with nothing
running, PASS at 6s once DS2 was actually up.

Also worth recording: a `stage_dist` failure test initially showed an empty failure label,
and the cause was **my test harness**, not the script — the injected path contained `\nope`
which became a line break and truncated the argument. Rule 22 in practice.

### Docs corrected (commit `9224081`)

- **README rewritten.** It told users to drop two files and forward UDP 27015, and said the
  mod uses FromSoftware's servers. Now documents the ds3os server, the shared
  `ds2_server_public.key`, separate host/joiner installs, the real ports (TCP
  50000/50005/50031 + UDP 27015), a not-release-ready status banner, and the
  unknown-exe-build behaviour. Recommends a mesh VPN because a DHCP lease has silently
  broken login twice.
- `PROCESS.md` — "we don't run a custom server" marked superseded at both occurrences.
- `CODE_REVIEW.md` — banner noting its block list is the wide one that broke death/respawn.
- `HANDOFF_2026_04_06.md` — finally got the correction its own session log requested in
  April: the port-80 theory was wrong, the cause was an RSA key mismatch.
- `CHANGELOG.md` — covers everything since February.

### Smaller safety fixes (commit `d27a3fd`)

- Both overlay password fields were rendering in cleartext while IPs beside them are hidden
  for streamer safety. Now `ImGuiInputTextFlags_Password`.
- `PatchRSAKey` used `patchLen = max(copyLen, originalLen)`, so a PEM longer than the
  426-char original overwrote adjacent module data. Now refuses and logs. Verified the guard
  does **not** fire on the real key — "RSA key patching complete" still appears.

### Verification performed this session

- `build.bat` clean on every iteration; final build staged 843,776 bytes at 11:11.
- Game launched four times to drive changes rather than read them. Confirmed in-log:
  `PatchRegistry: DarkSoulsII.exe TimeDateStamp=0x6322EF1D SizeOfImage=0x1D76000 -> KNOWN build`,
  hostname patching complete, RSA key patching complete.
- Live-process memory read confirmed all four patch sites match expectations at runtime.
- `devloop.bat nolaunch` full pass, exit 0, both machines deployed.
- All 19 `.bat` files confirmed still pure CRLF after editing (`.gitattributes` holding).
- `verify_launch` and `stage_dist` failure paths both driven, not assumed.

### Still not verified

`PatchRegistry::Apply()` runs on session create, so it has not executed yet — only
`IdentifyModule()` has. The TeamType paths need a live phantom. Both will first exercise
during the two-PC session, and both log clearly when they do.

---

## Session 3 — 11:39 PDT (automog, continued)

Second `2`. Continued down the review's remaining non-blocked items.

### Sync no longer dies permanently on one fault (commit `1a44210`)

`PlayerSync::Update` set `m_initialized = false` on its **first** exception, killing
position, state, phantom-timer and permission sync for the rest of the session with only a
log line. Every memory read inside it is already SEH-guarded and returns false on failure,
so an exception reaching that handler is transient — a pointer chain torn down mid-read
during a load or area transition, which is routine across a full playthrough. It now backs
off and re-arms, giving up only after 10 faults inside 10 seconds, and logs only the first
of a burst so a per-frame fault cannot flood the log.

This one mattered most for the ship criterion: a single loading-screen hiccup silently
ending co-op sync is exactly the kind of thing that would have been blamed on the mod being
flaky.

### A wrong comment that an audit had inherited (same commit)

`overlay.cpp` claimed the process CWD is `C:\Program Files (x86)\Steam` under a Steam URI
launch, and review §7 repeated that as a real defect affecting the logger, ini and key probe.

**Measured: it is false.** `Logger::Initialize` opens its path verbatim, that path is
relative, and the log has always landed in the Game folder — with no stray file in Steam's
root. CWD is the Game folder.

Building paths from the module directory is still correct, because nothing guarantees CWD
for the launcher executables or a manual run, so the four call sites now share a
`GetModuleDirectory()` helper rather than one open-coded copy. But the justification is now
accurate, and the review's claim is corrected rather than left to mislead again. Verified by
driving: log in the game folder, "Configuration loaded from file", key resolved — and it now
logs its full absolute path, a better diagnostic than the bare filename.

### Cold-start documentation (commit `725b8b0`)

`docs/DEVLOOP_SETUP.md`. The only record of how to stand this up was `echo` output at the
end of `installpc2_agent.bat` — readable only after you already knew to run it. Nothing
described `local.env.bat`, the agent, WinRM, where `Server.exe` comes from, or the key
requirement. A fresh clone on a new machine was not recoverable from the repo.

Two sections earned by this session: an environment verification checklist that insists on
comparing MD5s rather than timestamps and on testing reachability **from PC2**, and a
common-failure table covering the service-not-available ambiguity, the LF/`goto` breakage,
the `Z:` race, and what an `UNKNOWN build` line means.

### `Z:` drive race fixed rather than documented around (commit `ff6115d`)

`tail_logs -Watch` remounted `Z:` every 2s while all eight deploy/sentinel scripts also use
`Z:` and each force-deletes it first — so watching logs while cycling the loop, the exact
intended use, had the two sides yanking each other's mount. The watcher now uses `Y:`.

Verified by running `tail_logs -Watch` as a background job through a full
`devloop nolaunch`: devloop exit 0, watcher still `Running` afterwards, no leftover mappings
on either letter. Chose this over converting eight scripts to letterless UNC paths — one
line, no behaviour change elsewhere. UNC remains the tidier end state (review §6.4).

### Phantom-left ambiguity surfaced, and the review corrected (commit `4f3fefc`)

`OnPhantomLeft` drops the first non-local player because the message does not say which
phantom left. **Checked the blast radius before touching it**, because the review rated this
a correctness debt: the entries are display-only. They feed the overlay player list and the
HUD count and nothing else — `player_sync` only ever looks itself up by local ID, and
genuinely P2P-connected peers are removed by their real ID via `packet_handler` and
`peer_manager`. So the symptom is a wrong **name** vanishing from the HUD, not a desynced
session. Downgraded in the notes rather than left recorded as worse than it is.

Behaviour unchanged; it now names the phantom removed and warns explicitly when more than
one was connected. **Deliberately did not invent a fix** — correlating the leave needs the
steam_id parsed out of the protobuf, and that layout has to be established against a live
multi-phantom session. Guessing a field offset would be worse than the current behaviour.

### Overlay shows the real port (commit below)

The host menu printed `27015` in three places while the bound port comes from the ini, so
changing `port` produced a menu telling friends the wrong number. Now reads
`PeerManager::GetPort()`.

### Final state

- `build.bat` clean; final DLL 847,872 bytes staged 11:59.
- `devloop.bat nolaunch` exit 0; both machines deployed with identical binaries.
- Full boot smoke test: `Configuration loaded from file`, `PatchRegistry: ... -> KNOWN
  build`, `RSA key patching complete`, `MOD INITIALIZED SUCCESSFULLY`, and **zero ERROR or
  WARNING lines** in the whole log.

## Open threads

### Ready to run — needs both PCs and a human at the controls
Everything below is now pre-flighted. Launch with `devloop.bat build` (or `devloop.bat` to
skip the rebuild) and test, in one sitting, the six items that have been "deployed,
unconfirmed" across three sessions:
1. **Bonfire rest as guest** — 5th phantom-slot patch (`996c7bc`) has never had a single
   bonfire attempt made with it.
2. **Guest death** — partial fix `b6269c4` has never been live-tested at all. Expect: camera
   unfreezes, guest returns to own world, re-summon needed. Not yet in-world respawn.
3. **Real boss kill** — phantom-dismissal NOP (`db79631`) untested in an actual boss fight
   since Apr 6.
4. **Boot HTTP emulation** (`582c7ef`) — watch the boot sequence in the log.
5. **Sign visibility** — confirm the asymmetry still holds (workaround: PC1 places, PC2 summons).
6. **Whether any of it survived 3 months idle.**

### Guest in-world respawn — still blocked on a Ghidra run
`tools/ghidra_respawn_finder.py` exists; `tools/ghidra_respawn_results.txt` has never been
produced (absent from tree and from all git history). Run it in Ghidra's CodeBrowser
(`execfile(r"E:\Seamless\tools\ghidra_respawn_finder.py")`), then look for a function that
both writes `[reg+0x16C]` (Section 4) and appears in the `exe+0x17DC40` callgraph (Section 7).
Live TODO marker at `src/hooks/session_hooks.cpp:439-442`.

### Public repo still leaking — unchanged from the review
`origin/main` serves the BATCOMPUTER SMB password in 6 files. `main` is now 24 commits ahead
and pushing as-is would publish `AGENTS.md`'s health/genetics data. Nothing was pushed this
session. Rotate the password first; the visibility decision is Sean's. Details in
`docs/PROJECT_REVIEW_2026_07_27.md` §2 and memory `public_repo_push_hazard.md`.

### Not addressed this session (from the review, still open)
- No `DarkSoulsII.exe` version check before patching fixed RVAs (review §4.1)
- `PatchPhantomDismissalLoops` verifies 1 of 5 bytes (§4.2)
- TeamType heuristic writes before confirming identity (§4.3)
- No byte-patch rollback (§4.4)
- README/PROCESS still describe the pre-April no-custom-server architecture (§5.1)
- devloop still declares success without verifying either game launched (§6.6)
- `stage_dist.bat` still ignores copy failures (§6.7)

## Self-audit (Rule §19)

- **Generalize?** Three `std::stoi` sites collapsed into one `ParseU16` helper rather than
  three try/catch blocks. The `Shutdown(bool)` flag is a second path through one function
  rather than a duplicate shutdown routine.
- **Trim?** The crash fixes are ~40 net lines. The CRLF conversion touched 19 files but
  changed zero bytes of content — verified by asserting content equality modulo terminators.
- **Hot path?** Nothing added to a per-frame or per-message path. `ParseU16` runs once per
  ini line at load; the join-port guard runs once per join.
- **Move branches to data?** Not applicable to these changes.
- **Scale?** `Shutdown(underLoaderLock)` is a bool because there are exactly two callers. If a
  third shutdown context appears it should become an enum.
- **Surrounding audit:** noted but deliberately not fixed inline (Rule §1) — `OnPhantomLeft`
  removing the first non-local player, `g_guestDiedAtMs` being a single global, and
  `PlayerSync::Update` self-disabling permanently on first exception. All are listed in the
  review doc.

---

## Session close — 15:24 PDT

Sean called stop. State at close: **working tree clean, 15 commits, `main` 37 ahead of
`origin/main`, nothing pushed.** Server.exe was left running on PC1; DS2 is not.

### Every commit, in order

| Commit | What |
|---|---|
| `fff0691` | `PROJECT_NORTH_STAR.md` + `docs/PROJECT_REVIEW_2026_07_27.md` (20-agent audit) |
| `f9abbb3` | Three crash paths, CRLF batch endings, stale host address |
| `2282905` | Session log; north star to green environment |
| `2210d2a` | Post-move network verification; UDP 27015 proof both directions |
| `00e7dd7` | `PatchRegistry` — version gate, full-instruction verify, rollback, audit point |
| `9a175bf` | TeamType stops writing to unidentified memory |
| `6ac03a3` | `stage_dist` fails loudly; `verify_launch.bat` added to devloop |
| `9224081` | README/PROCESS/CODE_REVIEW/HANDOFF/CHANGELOG corrected |
| `d27a3fd` | Password masking; `PatchRSAKey` key-slot overrun guard |
| `c50a475` | Session log + north star for the first automog pass |
| `1a44210` | Transient sync faults retried; module-relative file paths |
| `725b8b0` | `docs/DEVLOOP_SETUP.md` cold-start guide |
| `ff6115d` | `tail_logs` moved to `Y:` to end the drive-letter race |
| `4f3fefc` | Phantom-left ambiguity logged; review severity corrected |
| `e4fb3bc` | Overlay shows configured port; review corrections recorded |

### The single next action

**Play it.** `devloop.bat build`, then in one sitting test bonfire rest as guest, guest
death, and a real boss kill. Six patches have been "deployed, unconfirmed" across four
sessions and one live session closes all of them. Everything else is downstream of knowing
those results.

Two log lines to watch, because neither code path has ever executed:
- `PatchRegistry: '<name>' PATCHED at exe+0x...` — four expected on session create. A
  `MISMATCH` line means the exe changed and the patch was correctly refused.
- `TeamType resolved via CT pointer chain` — the deterministic path. `TeamType accepted at
  ...` means the sweep fallback ran instead; the ambiguity warning means nothing was
  written and phantom permissions are unpatched.

### What this session actually was

It started as "how are we doing" and became an environment excavation. The headline is not
any single fix — it is that **three months of state that every record called green was
silently broken in three independent ways**: a stale DLL in PC1's game folder, a deploy
script that could not run at all, and a host address that had drifted out from under both
the server config and the joiner ini. `git status` was clean. The session logs said
deployed. The commits were all there. None of it was true on disk.

## What a cold reader should take from this

Three months of "deployed and ready" state was, on inspection, a stale binary, a deploy
script that could not run, and a server advertising an address nothing answered on. None of
it was visible from the session logs, the git history, or a clean `git status` — every one of
those said the work was done. **The environment is a read path too, and it had gone stale
silently while every record of it said green.** Re-verify it by hash and by reachability from
the far machine before trusting any "deployed" claim.
