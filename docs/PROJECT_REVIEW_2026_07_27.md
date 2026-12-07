# Project Review — 2026-07-27

**Reviewer:** Claude Fable 5 (5 parallel assessment agents + 15 adversarial verifiers)
**Repo state at review:** HEAD `f0e9e7a` (2026-04-27), working tree clean, `main` 22 commits ahead of `origin/main`
**Scope:** docs/status, C++ source, memory offsets & patch safety, dev tooling, repo hygiene

Every finding below cites a file:line that was read during the review. High-severity items were
independently re-derived by a second agent; where that verification corrected or narrowed the
original claim, the correction is noted inline.

---

## 1. Verdict

The engineering is good and the record-keeping is excellent. What is weak is everything *around*
the code: the public remote is 3 months stale and leaking a password, the user-facing docs describe
an architecture the project abandoned in April, and roughly six shipped patches have never had a
live confirmation recorded.

Specifically:

- **Code quality (src/, ~5,800 lines):** solid for a reverse-engineering mod. SEH-guarded memory
  reads, byte-verified patches that fail safe, documented deadlock-avoidance patterns, and in-code
  institutional memory (the `session_hooks.cpp` block-list history reads like a lab notebook).
- **Session logs:** commit-accurate, name exact addresses and line numbers, honest about mistakes.
  Every commit hash cross-checked against `git log` matched.
- **Remote/distribution state:** bad. See §2.
- **Top-layer docs (README, PROCESS, CODE_REVIEW, CHANGELOG):** stale to the point of being wrong.
- **Verification debt:** several patches are "deployed, unconfirmed" and have stayed that way
  across three sessions.

---

## 2. Needs Sean's hands (cannot be fixed by an agent)

### 2.1 Public repo is serving an SMB password — HIGH

`github.com/scheissgeist/Seamless` is **PUBLIC** (`gh repo view --json visibility` →
`{"isPrivate":false,"visibility":"PUBLIC"}`). At the `origin/main` tip (`2b861bd`, 2026-04-16) the
BATCOMPUTER Windows credentials (user `Batman`, password `<password>`) appear in six files:

```
deploypc2_joiner.bat
docs/SESSION_LOG_2026_04_16.md   (lines 46, 96)
mappc2.bat
tmp_probe.bat
tmp_probe2.bat
tmp_probe3.bat
```

Commit `336c412` (2026-04-26, "Extract PC2 creds to gitignored local.env.bat") fixed this locally —
its message even documents the leak — but it was never pushed. `git branch -r --contains 336c412`
is empty. So the password has been publicly readable for ~3.4 months, including ~3 months *after*
it was "fixed."

**Sequence that actually resolves it:**
1. Rotate the `Batman` password on BATCOMPUTER. The value is burned regardless of any git surgery —
   do this first and independently of everything else.
2. Decide public vs private (see §2.2 — the decision is coupled).
3. If it stays public: `git filter-repo` over those six paths + force-push. Merely pushing `336c412`
   leaves the password retrievable from `2b861bd`.

### 2.2 22 unpushed commits, and pushing as-is publishes personal health data — HIGH

`main...origin/main [ahead 22]`. Everything since 2026-04-16 exists on one disk only: the guest-death
fix (`b6269c4`), all devloop tooling (`5222d98`, `0e45420`, `a00bf6b`), the Ghidra scripts (`ccefb0a`),
and the secrets fix itself (`336c412`).

But `AGENTS.md` — added in unpushed commit `ccefb0a`, confirmed absent from `origin/main` via
`git cat-file -e origin/main:AGENTS.md` → "exists on disk, but not in origin/main" — is a copy of the
global rules file and contains, at `AGENTS.md:20-38`: SNRI medication, SIBO diagnosis, hemochromatosis
risk, and the full verified-genotype table (HNMT/DAO/PEMT/FUT2/COMT). Line 215 also carries a Hetzner
server IP.

Pushing `main` to a public repo as-is publishes all of that.

**Two coherent options:**
- **Private repo** → push immediately; 3 months of work on a single disk is the bigger risk.
- **Stays public** → strip the health/genetics section from the tracked `AGENTS.md` (keep the
  engineering rules), scrub the session logs, then push.

### 2.3 Ghidra run that unblocks guest respawn — HIGH

`tools/ghidra_respawn_finder.py` exists; `tools/ghidra_respawn_results.txt` (its hardcoded
`OUT_PATH`, line 42) does not exist in the tree or anywhere in git history. The run never happened,
so the guest-death fix is still the partial one — camera unsticks, guest goes home, no in-world
respawn. Live TODO still sits at `src/hooks/session_hooks.cpp:439-442`.

Instructions are already written at `docs/SESSION_LOG_2026_04_27.md:128-133`. Triage rule: the target
function writes `[reg+0x16C]` (Section 4) **and** appears in the `exe+0x17DC40` callgraph (Section 7).

### 2.4 One two-PC session closes six open threads — MEDIUM

Six shipped-but-unconfirmed items can all be settled in a single live session:
- boss-kill phantom-dismissal NOP (`db79631`) — "untested in a real boss fight" since Apr 6
- 5th phantom-slot patch (`996c7bc`) — deployed Apr 27, no bonfire attempt was ever made with it
- boot-HTTP emulation (`582c7ef`) — Apr 16's "commit once testing confirms end-to-end" never confirmed
- the guest-death partial fix (`b6269c4`) — never live-tested at all
- sign visibility asymmetry
- whether the environment still works after 3 months idle

Before trusting any log's "deployed" claim, re-verify the environment first: DLL timestamps in both
game folders, `Server.exe` running with `verify_keys.bat` passing, WinRM agent alive. The LAN IPs
changed mid-project (`13d517d`: `25.35.223.224` → `192.168.0.16`).

---

## 3. Code — crash-capable defects

Three findings that can terminate the game process. All were independently re-verified; one was
empirically reproduced by compiling the call shape.

### 3.1 `strncpy_s` constraint violation aborts the process — HIGH

`src/network/peer_manager.cpp:139` and `:143` (and `:432` on the host side) call the 3-arg
`strncpy_s(dest, src, sizeof(dest))`. With MSVC's release CRT, a source longer than the destination
invokes the invalid-parameter handler and **fast-fails the process** — the verifier compiled this and
got exit `0xC0000409` (STATUS_STACK_BUFFER_OVERRUN) with a 40-char source into a `char[32]`.

Two live paths:
- **Password ≥46 chars.** `handshake.password` is 64 bytes (`include/network.h:61`); it receives
  `password + "|" + steamId`, where the Steam ID is 17 digits (`session_hooks.cpp:84`) and the
  overlay input buffer is 128 chars (`include/ui.h:64`) with no clamp.
- **CJK character name.** `handshake.playerName` is 32 bytes; `TryReadNameBuffer` accepts wchars up
  to `0x9FFF` (`player_sync.cpp:337`), 31 chars max, converted via CP_UTF8 → up to 93 bytes. 11+ CJK
  characters overflow. (Pure-ASCII names cannot trigger it — 31 bytes < 32.)

**Fix:** pass `_TRUNCATE` as the count argument at all three call sites; cap password length in the
overlay input.

### 3.2 Unguarded `std::stoi` on config and user input — HIGH

`src/core/mod.cpp:320,322,334` parse `max_players`/`port`/`server_port` straight from the ini.
`src/session/session_manager.cpp:119` parses the port from the user-typed join address. Neither file
contains a `try`/`catch` (grep-confirmed). A `port=abc` ini value, or joining `1.2.3.4:` with a
trailing colon, throws `std::invalid_argument` uncaught → `std::terminate`.

The join path is reachable from the Connect button (`overlay.cpp:531-534`); the only gate is
`strlen > 0` plus `CharsNoBlank`, which blocks whitespace but not letters. The exception escapes
through the Present hook — no `__try` anywhere in `renderer.cpp`, `overlay.cpp`, `session_manager.cpp`,
or `mod.cpp`.

**Fix:** wrap in try/catch with defaults, or use `strtoul` with validation.

### 3.3 Shutdown path can deadlock or crash — HIGH (narrowed)

`src/core/dllmain.cpp:92` calls `Shutdown()` from `DLL_PROCESS_DETACH`, under the loader lock.
`src/ui/title_notifier.cpp:30` then does an **unbounded** `m_thread.join()`, and
`game_state_hooks.cpp:139` calls `MH_Uninitialize()`, which frees trampolines
(`third_party/minhook/src/hook.c:540-566`) that game threads may still be executing.

**Verifier's correction to the original claim:** this does *not* stall every exit. On normal
`ExitProcess` (the usual path for a dinput8 proxy), Windows terminates other threads before
delivering `DLL_PROCESS_DETACH`, so both waits return immediately. The deadlock and the
freed-trampoline crash are real specifically on **dynamic unload** (`FreeLibrary`, `lpReserved == NULL`)
or any detach with threads still alive.

**Fix:** skip joins when `lpReserved != nullptr`; do full cleanup only on explicit `FreeLibrary`;
leave hooks installed at process exit rather than calling `MH_Uninitialize`.

---

## 4. Patch safety — the silent-corruption vectors

### 4.1 No version check of DarkSoulsII.exe — HIGH

`src/core/mod.cpp:268-282`: `DetectGameVersion()` reads the module base and then unconditionally
does `m_gameVersion = GameVersion::SteamLatest;` with `LOG_INFO("  Assuming Steam latest version")`.
A repo-wide grep for hash/checksum/TimeDateStamp/GetFileSize found nothing — the only near-hits were
a base64 substring in the RSA key literal and packet timestamps.

Every fixed-RVA patch therefore relies entirely on per-site byte verification. A DS2 update silently
changes what gets patched.

**Fix:** fingerprint the exe once at init (PE `TimeDateStamp` + `SizeOfImage` is sufficient) and gate
`PatchPhantomDismissalLoops` and `PatchPlayerCap` on a known-good table; log-and-skip on mismatch.

### 4.2 The most active patch has the weakest guard — HIGH

`PatchPhantomDismissalLoops` (`player_sync.cpp:145-152`) checks **one byte** — `if (actual[0] != 0xe8)` —
then NOPs 5 bytes at `exe+0x191c87` and `exe+0x191d17`. The comment says so outright: *"We don't
verify the full 4-byte offset."* Any different `CALL` landing at those RVAs after an update gets
NOPed, and the only log emitted is an INFO success line.

By contrast `PatchPlayerCap` (`:184-206`) memcmps the full 7-byte instruction, and the retired
`PatchPhantomReturnOnBossKill` (`:43-64`) memcmps all 5.

**Verifier correction:** `PatchPlayerCap` is *not* retired — it is live (called at `:272`). Only
`PatchPhantomReturnOnBossKill` is dead. So of the two live patches, the dismissal-loop patch is the
weak one.

**Fix:** verify the full 5 bytes including rel32. The targets are known constants from the committed
Ghidra dump — `CALL 0x140190410` and `CALL 0x14018dea0`
(`tools/ghidra_phantom_return_results.txt:94` and `:132`).

### 4.3 TeamType heuristic writes before it knows what it hit — HIGH

`player_sync.cpp:838-864`: collect up to three candidate bases, sweep 64KB in uint16 steps, and on
the **first** halfword equal to `513`, immediately `Memory::Write<uint16_t>(addr, 0)` — before any
identity check. The acceptance test at `:856-859` is only "did the write stick," which any writable
halfword containing 513 passes identically (souls count, item quantity, a timer). The address is
then cached and re-zeroed every second (`:812-824`, throttled at `:467-472`).

The cache is invalidated on read failure but **never** on grounds of being the wrong field.

**Fix:** require the candidate to be stable across two reads before the first write, restrict the
sweep to the `Offsets::GameManager::TeamType` neighborhood, or resolve it via the CE pointer chain
already recorded in `memory/ce_teamtype_finding.md`.

### 4.4 No byte patch is ever rolled back — HIGH

`PlayerSync::Shutdown()` (`:279-283`) is three lines and restores nothing. No code anywhere saves
original bytes. Unrestored on detach: both dismissal NOPs, both player-cap bytes, the server hostname
string (`network_hooks.cpp:528-538`), and the RSA public key (`:597-601`). A repo-wide enumeration of
every `VirtualProtect` site confirmed all of them are patch-apply paths — none is a restore path.
Only MinHook trampolines are undone.

Low urgency (the DLL lives for process lifetime), but a small patch registry `(addr, len, saved bytes)`
also gives one audit point for every write into game memory.

---

## 5. Docs that are actively wrong

### 5.1 README and PROCESS describe the abandoned architecture — HIGH

`PROCESS.md:26` states verbatim: *"We don't run a custom server — we use FromSoft's server but block
disconnect messages"* (repeated at `:132`). `README.md:11-17` lists the install as dinput8.dll + ini
only — no `Server.exe`, no `ds2_server_public.key`, no TCP ports. `README.md:32` says *"Host forwards
**UDP port 27015**"*.

The code says otherwise: `network_hooks.cpp:185-193` redirects login `50031` / auth `50000` /
game `50010-50100` to the custom server; `:476-654` patch the hostname and RSA key; `include/mod.h:31-33`
defaults `use_custom_server=true`, and both shipped inis set it true. `mod.cpp:107-117` requires
`ds2_server_public.key`.

Anyone following the current README hits the "service not available" popup that cost the Apr 6 session
hours — root cause recorded at `docs/SESSION_LOG_2026_04_06.md:194-199` (RSA key mismatch).

### 5.2 CODE_REVIEW.md and CHANGELOG.md are Feb 4 snapshots — MEDIUM

`CODE_REVIEW.md:49` lists an incoming block list (`NotifyLeaveSession`, `NotifyLeaveGuestPlayer`,
`RestAtBonfire`, `ReturnToOwnWorld`, fog-gate messages) that was deliberately trimmed on Apr 6.
Current list at `session_hooks.cpp:235-245` is `DisconnectSession`, `BanishPlayer`, `RemoveSign`,
`RejectSign`. `CHANGELOG.md:7` still ends at "[Unreleased] — February 4, 2026" with ~40 commits and
a v1.2.0 release since.

### 5.3 The handoff doc's disproven theory is still unmarked — MEDIUM

`docs/HANDOFF_2026_04_06.md:9,18` presents the "popup may be cosmetic / port-80 HTTP check" theory.
`docs/SESSION_LOG_2026_04_06.md:248` records that a later session was burned by inheriting exactly
that claim, and `:271` lists "mark the handoff doc's claim as wrong" as an open thread — never done.
This is the inherited-conclusion failure mode with a live tripwire still armed.

### 5.4 There is no current-state doc — LOW (but it's the root cause of 5.1-5.3)

A cold reader must reconstruct state from 11 session logs. `PROJECT_NORTH_STAR.md` was created
alongside this review to hold the axis; keeping its "current phase" section current makes
README/CHANGELOG staleness stop mattering for orientation.

---

## 6. Tooling

The two-PC loop is genuinely good: one command kills, builds, deploys, truncates logs, and relaunches
both machines, with a sentinel-file agent on PC2 and WinRM as recovery.

**Highest-leverage fixes:**

1. **`devloop.bat` bypasses `verify_keys.bat`** — HIGH. `devloop.bat:91` starts `Server.exe` directly
   via `Start-Process`; `dist/host/StartServer.bat:15-21` runs `verify_keys.bat` first and refuses to
   start on failure. The devloop path never compares the deployed key against
   `Server/Saved/default/public.key`, so a drifted keypair gets deployed and launched silently —
   the exact failure documented in `memory/rsa_key_sync.md` (Apr 6: client `4f37955d` vs server
   `96dbaef0`, hours lost to a popup that looked like dead Bandai servers).
   **One line fixes it:** `call "%ROOT%dist\host\verify_keys.bat" || exit /b 1` before the server start.

2. **Blind 3s sleep as the DLL-lock wait** — HIGH. `devloop.bat:50-52` is `ping -n 4 127.0.0.1`.
   `devloop.bat:47-48` calls `killpc2.bat` with output *and exit code* suppressed, then prints success
   unconditionally. The agent (`Base/SeamlessRemoteAgent.vbs:72-86`) taskkills but writes no ack.
   `deploypc2_joiner.bat:5-6` warns a locked dinput8.dll fails the copy; there is no retry.
   **Fix:** agent writes a `ds2.killed` ack sentinel, devloop polls for it; and retry the dinput8.dll
   copy every 500ms up to ~15s instead of failing on first attempt.

3. **No cold-start doc** — HIGH. The only setup sequence exists as runtime `echo` output at
   `installpc2_agent.bat:77-85`. README's build section (`:61-69`) doesn't match `build.bat`'s actual
   invocation (missing `-A x64` and the `stage_dist` step) and never mentions `local.env.bat`, devloop,
   the agent, or WinRM. Grep of all `*.md` for devloop/WinRM/local.env hits only two session logs.
   **Fix:** `docs/DEVLOOP_SETUP.md` — the script comment headers already contain ~80% of the content.

   *Verifier correction to a related claim:* the review initially claimed a fresh clone has no
   `Server.exe`. False — `Release/Server/Server.exe` **is** tracked (13.7 MB blob at HEAD, SHA-256
   byte-identical to the `dist/host/Server/Server.exe` devloop launches; tracked files override
   `.gitignore`, and `Release/*.exe` doesn't match the `Server/` subdirectory). The real gap is
   smaller: no script copies it into `dist/host/Server/`, and the ds3os *source* is gitignored with
   no submodule and no in-repo build path.

4. **`Z:` drive-letter race** — MEDIUM. `tools/tail_logs.ps1` mounts/unmounts `Z:` every 2s watch poll
   (`:111`, `:126`), and every PC2 script starts with `net use Z: /delete /y`. Watching logs while
   cycling the loop — the exact intended use — yanks the other side's mount.
   **Fix:** authenticate once with no drive letter and use UNC paths, or give tail_logs `Y:`.

5. **`tail_logs.ps1` never handles log truncation** — MEDIUM. It tracks size monotonically
   (`:97-98`, `:115-116`, `-gt` only) but `devloop.bat:78,82` truncates both logs each cycle. After a
   devloop run mid-watch the watcher silently drops output until the log regrows past the old size.
   **Fix:** two lines — `if ($size -lt $lastSize) { $lastSize = 0 }`.

6. **devloop's "done" verifies nothing** — MEDIUM. `devloop.bat:94-107` fires Steam URIs and declares
   success; nothing checks that DS2 launched, the DLL loaded, or the server accepted a connection.
   **Fix:** poll both `ds2_seamless_coop.log` files for the mod's startup banner within ~60s, print
   PASS/FAIL per PC. This is what makes the loop drivable unattended via `run_devloop.ps1` — which
   itself (`:9,12`) launches a detached `cmd /K` window and returns no output or exit code.

7. **`stage_dist.bat` ignores copy failures** — MEDIUM. `:14-16` runs three copies with output
   suppressed and `:18-19` prints unconditional success, so `build.bat` reports success while `dist/`
   holds a stale DLL that then deploys to both PCs. This is precisely the stale-binary failure the
   loop exists to prevent. `deploylocal_host.bat:42-52` already shows the right pattern.

---

## 7. Smaller items worth a cleanup pass

- **Offsets are half-centralized.** `include/addresses.h` defines `PlayerPointer=0x20`,
  `PlayerName=0x234`, `PhantomType=0x1F4`, yet `session_hooks.cpp:345,349` hardcode `nsm+0x20` /
  `pp+0x234`, and `player_sync.cpp:882` hardcodes `0x1F4` three lines below using the named constant
  at `:879`. Undeclared inline chains live at `player_sync.cpp:366-367, 375-376, 415-419, 902-907,
  918-921, 967-970, 992-996`.
- **`addresses.h` has drifted.** `Offsets::GameManager::Health=0x3C` / `MaxHealth=0x40` are annotated
  "verified in Bob Edition CT" but are referenced nowhere — `ReadPlayerHealth()` uses
  `gmImp+0xD0 → +0x168/+0x170` with a comment saying HP is on PlayerCtrl, not PlayerData. The header's
  "verified" label currently marks dead constants that contradict live code.
- **Player-cap RVAs have no committed evidence.** The comment cites "Ghidra analysis (2026-04-04):
  FUN_1406ab050" for `exe+0x6ab0b6`/`0x6ab15b`, but grep of `tools/` for `6ab0b|6ab15|1406ab` returns
  nothing — unlike the phantom patches, which are fully corroborated at
  `ghidra_phantom_return_results.txt:10,94,132,163`.
- **Stale comments point at a superseded patch.** `session_hooks.cpp:210-215` still describes
  `exe+0x44ef7b` as the current NOP, and `ghidra_phantom_return_results.txt:187` labels it
  `<-- CURRENT NOP`. It was replaced by the loop NOPs. A cold-reading agent would patch the wrong site.
- **`OnPhantomLeft` removes the wrong player.** `session_hooks.cpp:373-384` removes the first
  non-local player, not the one who left — wrong with 2+ phantoms, which the cap patch
  (`player_sync.cpp:178-246`, 3→6) explicitly enables. `g_guestDiedAtMs` has the same single-global
  problem.
  **Severity downgraded 2026-07-28:** these entries are display-only — they feed the overlay
  player list and HUD count and nothing else (`player_sync` looks itself up by local ID;
  real P2P peers are removed by actual ID in `packet_handler`/`peer_manager`). The symptom is
  a wrong *name* leaving the HUD, not a desynced session. The ambiguity is now logged
  explicitly; the real fix needs the steam_id parsed from the protobuf, which requires a live
  multi-phantom session to establish.
- **`PlayerSync::Update` self-disables permanently** on the first exception
  (`player_sync.cpp:474-478`, `m_initialized = false`) — one transient bad pointer during a loading
  screen silently kills all sync for the rest of the session, with only a log line.
- **Dead code:** `ContainsSessionSteamId`, `TryReadPhantomName`, `ReadCharacterNameRaw`,
  `IsOutgoingDisconnect` (hardcoded false, making SerializeHook's blocked branch dead), the GameState
  death/boss hooks (addresses always null), `HookManager::RemoveHook`, `PeerManager::SendPacket`,
  `PatternScanner::FindPatternAll`, `g_redirectPort`. Pattern-scanning is implemented three times
  (`PatternScanner::FindPattern`, `Memory::FindPattern` living oddly in `logger.cpp:137-162`, and the
  `SearchWideString`/`SearchAsciiString` pair). Both launchers duplicate ~110 lines of `InjectDLL`.
  **Keep the history comments when trimming** — they encode crash post-mortems.
- **Port 27015 hardcoded in UI** (`overlay.cpp:433,448`, `session_manager.cpp:117`) while the real
  port comes from the ini — changing `port` gives a UI that displays the wrong one.
- ~~**Relative paths depend on CWD.**~~ **CORRECTED 2026-07-28 — this finding was wrong.**
  It was built on a comment in `overlay.cpp` claiming CWD is `C:\Program Files (x86)\Steam`
  under a Steam-URI launch. Measured: CWD is the **Game folder**. `Logger::Initialize` opens
  its relative path verbatim and the log has always landed correctly, with no stray file in
  Steam's root. The paths were never broken. They were still moved onto a shared
  `GetModuleDirectory()` helper because nothing guarantees CWD for the launcher executables,
  but the defect as reported did not exist — an inherited comment produced a phantom finding.
- **Pattern scanners walk the full image unguarded** (`pattern_scanner.cpp:44-77`,
  `network_hooks.cpp:426-431,454-459`) while every other read path is SEH-guarded, and the AOB scan
  runs exactly once at init even though `mod.cpp:128-130` acknowledges SteamStub unpacking timing.
- **`PatchRSAKey` can overrun** (`network_hooks.cpp:584-597`): `patchLen = max(copyLen, originalLen)`,
  so a PEM longer than FromSoft's 426-char original overwrites adjacent module data with no warning.
- **Tracked binaries:** `Release/Server/Server.exe` (two blobs in history ≈ 27 MB of the 30 MB `.git`),
  `Release/Server/steam_api64.dll` (Valve redistributable — licensing implications in a public repo),
  and `third_party/imgui.tar.gz` (redundant with the extracted tree beside it). Three zero-byte
  `server/*.txt` runtime logs are tracked too.
- **Passwords render unmasked** in both overlay fields (`overlay.cpp:467,519` — no
  `ImGuiInputTextFlags_Password`) while IPs are hidden by default for streamer safety.
- **Previously leaked RSA private key is handled.** `cd2df26` committed it, `8d00c62` removed it, and
  hash comparison confirms the current keys differ — rotation actually happened. The dead blob remains
  in public history; fold it into any filter-repo pass, otherwise ignore.

---

## 8. What's genuinely good — preserve these

- Byte-verified patching with already-patched detection and graceful skip on mismatch
  (`player_sync.cpp:114-167`, `:178-246`).
- In-code history explaining *why* block-lists changed (`session_hooks.cpp:210-247`).
- Explicit deadlock-avoidance with stated reasoning — drain-then-process packet loop
  (`peer_manager.cpp:206-215`), broadcast-outside-lock (`session_manager.cpp:311-330`).
- Documented DX11 hook fixes: dummy-window swapchain, ResizeBuffers RTV rebuild
  (`renderer.cpp:1-23`, `:125-158`).
- `AddressResolver`'s scan-once-then-retry-read design (`address_resolver.cpp:14-80`).
- Graceful passive-mode degradation when critical hooks fail (`mod.cpp:83-91`).
- Session logs that record their own mistakes (`SESSION_LOG_2026_04_06.md:248`) — the Apr 6 log
  naming its own inherited-conclusion error is why that failure mode is visible at all.

---

## 9. Suggested order

1. Rotate the BATCOMPUTER password. (§2.1 — independent of everything else)
2. Decide public vs private; scrub or push accordingly. (§2.2)
3. Fix the three crash bugs — `_TRUNCATE`, `stoi` guards, detach-path joins. Small, local, no live
   testing needed. (§3)
4. One-line devloop `verify_keys` guard + the two-line tail_logs truncation fix. (§6.1, §6.5)
5. Run the Ghidra respawn script. (§2.3)
6. One two-PC session that closes the six unconfirmed threads. (§2.4)
7. Rewrite README/PROCESS. (§5)
8. Exe fingerprint + full-byte verify on the dismissal patch. (§4.1, §4.2)
