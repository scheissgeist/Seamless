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

## What a cold reader should take from this

Three months of "deployed and ready" state was, on inspection, a stale binary, a deploy
script that could not run, and a server advertising an address nothing answered on. None of
it was visible from the session logs, the git history, or a clean `git status` — every one of
those said the work was done. **The environment is a read path too, and it had gone stale
silently while every record of it said green.** Re-verify it by hash and by reachability from
the far machine before trusting any "deployed" claim.
