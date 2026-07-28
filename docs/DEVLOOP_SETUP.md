# Two-PC Dev Loop — Cold Start

How to get from a fresh clone to `devloop.bat` cycling both machines. Written because the
only record of this was `echo` output at the end of `installpc2_agent.bat`, which you can
only read *after* already knowing to run it.

Terminology used throughout: **PC1** is the development machine — it builds, runs the
server, and hosts. **PC2** is the second test machine running the joiner.

---

## What the loop actually does

`devloop.bat` is one command that: kills DS2 on both machines → (optionally) builds →
deploys the DLL, ini and key to both game folders → truncates both logs → verifies the RSA
keys → starts the server → launches both games → waits for both mods to report ready.

```
devloop.bat                 kill, deploy, launch, verify
devloop.bat build           the above, with a rebuild first
devloop.bat nolaunch        kill and deploy only  (safe dry run)
devloop.bat build nolaunch
```

PC2 has no interactive step. A small VBScript agent runs at PC2 startup, watches its game
folder for sentinel files (`ds2.kill`, `ds2.launch`) written over SMB by PC1, and acts on
them. WinRM is the recovery channel used to hot-swap that agent without touching PC2.

---

## Prerequisites

**PC1**
- Visual Studio 2022 with the C++ Desktop workload
- CMake 3.20+
- Dark Souls II: Scholar of the First Sin (Steam)
- Python 3 (only for the maintenance scripts under `tools/`)

**PC2**
- Dark Souls II: Scholar of the First Sin (Steam)
- Its `Game` folder shared over SMB, reachable from PC1
- A local account PC1 can authenticate as

**Both**
- On the same network, or joined to the same mesh VPN. A mesh VPN (Tailscale, ZeroTier) is
  strongly preferred: its addresses are per-device and stable, whereas a DHCP lease can
  change and silently break login. That has happened to this project twice — see
  `docs/SESSION_LOG_2026_07_28.md`.

---

## 1. Machine-specific config

```
copy local.env.example.bat local.env.bat
```

Then edit `local.env.bat`. It is gitignored and must never be committed — an earlier
version of these scripts hardcoded the PC2 password and it is still sitting in the public
repo's history.

| Variable | Meaning |
|---|---|
| `PC2_HOST` | PC2's hostname. Everything resolves through this, not `PC2_IP`. |
| `PC2_IP` | Recorded for reference only — nothing reads it. |
| `PC2_USER` / `PC2_PASS` | Credentials PC1 uses for the SMB share and WinRM. |
| `PC2_GAME_SHARE` | UNC path to PC2's DS2 `Game` folder. |
| `PC1_GAME_DIR` | PC1's local DS2 `Game` folder. |

Verify the share works before going further:

```
mappc2.bat
```

## 2. Build

```
build.bat
```

Configures with `-A x64`, builds Release, and stages the DLL into `dist/host`,
`dist/joiner` and `Release`. It fails loudly if any stage copy fails — a silent stale DLL
in `dist/` is a failure mode this project has already been bitten by.

## 3. The server

The server is a DS2 fork of [ds3os](https://github.com/TLeonardUK/ds3os). Its source is
**not** built by this repo — `third_party/ds3os` is gitignored. A working binary is tracked
at `Release/Server/Server.exe`; `dist/host/Server/` is where `devloop` launches it from.

Set the address your joiner will reach PC1 on, in
`dist/host/Server/Saved/default/config.json`:

```json
"ServerHostname":        "<PC1 address>",
"ServerPrivateHostname": "<PC1 address>",
```

This must match `server_ip` in `dist/joiner/ds2_seamless_coop.ini`. If they disagree,
login fails with the generic *"DARK SOULS II service is not available"* popup, which looks
exactly like FromSoftware's servers being down.

## 4. RSA keys

The mod patches the client's embedded RSA public key so it trusts your server. **Host and
joiner must ship the identical `ds2_server_public.key`, and it must match the keypair
`Server.exe` is running.**

```
dist\host\verify_keys.bat
```

This MD5s `Server/Saved/default/public.key` and compares it against every deployed copy.
`StartServer.bat` and `devloop.bat` both gate on it. If you ever regenerate the server
keypair, redistribute the public key to every joiner.

A mismatch produces the same undifferentiated "service is not available" popup as a wrong
address. It cost a full session in April 2026 before anyone suspected the keys. When you
see that popup, check keys and address before anything else.

## 5. PC2 agent (one-time)

```
installpc2_agent.bat
```

Copies `Base/SeamlessRemoteAgent.vbs` into PC2's Startup folder and drops
`setup_winrm_pc2.ps1` at the root of PC2's Game folder. Then:

1. **On PC2**, run `setup_winrm_pc2.ps1` as administrator.
2. **On PC1**, run `setup_winrm_pc1.bat` as administrator — adds PC2 to PC1's WinRM
   TrustedHosts. Output is teed to `setup_winrm_pc1_out.txt` in case the window closes.
3. Reboot PC2, or run `Startup\SeamlessRemoteAgent.vbs` once to start the agent now.

After this, `restartpc2_agent.bat` hot-swaps the agent with no input needed on PC2.

## 6. First run

```
devloop.bat nolaunch
```

Deploys to both machines without launching anything — the safe way to confirm the whole
chain works. Expected output ends with `[devloop] done` and exit 0.

Then the real thing:

```
devloop.bat build
```

It should finish with `[verify_launch] PASS - both mods initialized`.

---

## Verifying the environment

Do this before trusting any "it was working last time". This project lost three months to
an environment that had gone stale while every record said it was fine.

| Check | How |
|---|---|
| Both game folders have the current DLL | Compare MD5 against `dist/host/dinput8.dll` — do not trust timestamps alone |
| Keys agree | `dist\host\verify_keys.bat` |
| Server listening | `Get-NetTCPConnection -State Listen` for 50000 / 50005 / 50031 |
| PC2 can reach PC1 | Run `Test-NetConnection <PC1> -Port 50031` **from PC2**, not from PC1 |
| P2P channel open | UDP 27015 must traverse **both** directions; TCP working proves nothing about it |
| PC2 agent alive | `restartpc2_agent.bat` |

---

## Watching logs

```
powershell -File tools\tail_logs.ps1 -Watch
```

Merges both machines' logs into one stream, prefixed `PC1 |` / `PC2 |`.

**Do not run this at the same time as `devloop`.** Both mount the `Z:` drive letter and
each begins by force-deleting it, so they will yank each other's mount mid-operation. Run
the loop, then start the watcher.

---

## Common failures

| Symptom | Cause |
|---|---|
| "DARK SOULS II service is not available" | Key mismatch, or server address wrong/unreachable. Check both before anything else — the message distinguishes neither. |
| A `.bat` dies with `'c1_var_ok' is not recognized` | That file has LF line endings. `cmd` seeks by byte offset assuming CRLF, so `goto` lands a byte late. `.gitattributes` pins `*.bat` to CRLF; re-check out the file. |
| PC2 deploy fails on a locked `dinput8.dll` | DS2 still running on PC2, or Steam relaunched it. The loop waits ~3s after the kill sentinel, which is not always enough. |
| PC2 launch silently does nothing | The agent ignores a sentinel it considers stale. `verify_launch` now catches this instead of the loop reporting success. |
| Mod loads but no patches applied | Check the log for `PatchRegistry: ... -> UNKNOWN build`. A game update changed the exe, and all fixed-address patches were correctly skipped. The RVAs need re-verifying against the new binary. |
