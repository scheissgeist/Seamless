# Dark Souls 2: Seamless Co-op

Play through the entirety of Dark Souls 2: Scholar of the First Sin with friends. Boss kills, deaths, bonfires, fog gates — nothing disconnects you. One summon, the whole game.

> **Status:** in development, not release-ready. Phantoms currently cannot rest at bonfires, a phantom who dies is sent back to their own world instead of respawning at the host's bonfire, and world state (fog walls, doors, chests) is not synced. See [PROJECT_NORTH_STAR.md](PROJECT_NORTH_STAR.md) for what works today.

## How it works

One player **hosts a small private server** on their machine; everyone's game is redirected to it instead of FromSoftware's. The mod does two things:

1. **Server redirect.** It patches the game's server hostname and its embedded RSA public key so the client trusts your server, and redirects the login (50031), auth (50000) and game (50010+) ports to the host.
2. **Disconnect blocking.** It hooks the game's protobuf serialization layer and drops the messages that would end a co-op session — so a boss kill, death or area transition no longer sends the phantom home.

The server is a DS2 fork of [ds3os](https://github.com/TLeonardUK/ds3os). The disconnect-blocking technique is the same one used by ds3os and by LukeYui's Seamless Co-op for Elden Ring.

Because the client is patched to trust a specific key, **the host and every joiner must use the same `ds2_server_public.key`**, and it must match the keypair the server is running. A mismatch does not produce a useful error — the game reports the generic *"DARK SOULS II service is not available"*, which looks exactly like FromSoftware's servers being down. `verify_keys.bat` exists to catch this before it wastes your evening.

## Install — host

The host runs both the game and the server.

1. Extract the host zip. You get:
   ```
   dinput8.dll              -> game folder
   ds2_seamless_coop.ini    -> game folder
   ds2_server_public.key    -> game folder
   Server\                  -> keep where it is
   StartServer.bat
   verify_keys.bat
   ```
2. Copy `dinput8.dll`, `ds2_seamless_coop.ini` and `ds2_server_public.key` into:
   ```
   Steam\steamapps\common\Dark Souls II Scholar of the First Sin\Game\
   ```
3. Leave `server_ip=127.0.0.1` in the ini — the host's game talks to its own server.
4. Set `ServerHostname` and `ServerPrivateHostname` in `Server\Saved\default\config.json` to **the address your friends will reach you on** (see [Connecting](#connecting-to-friends)).
5. Run `StartServer.bat`. It verifies the keys first and refuses to start on a mismatch.
6. Launch Dark Souls 2 through Steam.

## Install — joiner

1. Extract the joiner zip: `dinput8.dll`, `ds2_seamless_coop.ini`, `ds2_server_public.key`.
2. Copy all three into your `...\Game\` folder.
3. Set `server_ip` in `ds2_seamless_coop.ini` to the host's address.
4. Launch Dark Souls 2 through Steam.

The joiner's `ds2_server_public.key` **must be the exact file from the host's zip.** If the host regenerates their keypair, redistribute it.

To uninstall, delete `dinput8.dll` from the game folder.

## How to play

1. Press **INSERT** to open the co-op menu
2. **Host:** set a password, click Start Hosting
3. **Join:** enter the host's IP and password, click Connect
4. Use the White Sign Soapstone to summon each other (click "Grant Soapstones" if you don't have one)
5. Play through the game together

Sign visibility is currently one-way: have the **host place the sign** and the joiner summon them.

## Connecting to friends

The host must be reachable on **TCP 50000, 50005 and 50031** (the server) and **UDP 27015** (peer-to-peer sync).

| Setup | What to do |
|-------|-----------|
| Same network | Use the host's LAN IP everywhere |
| Over the internet | Host forwards TCP 50000/50005/50031 and UDP 27015, friends use the public IP |
| No port forwarding | Everyone installs [Tailscale](https://tailscale.com), [ZeroTier](https://zerotier.com) or Hamachi and uses the VPN address |

A mesh VPN is the recommended option even on a LAN: its addresses are per-device and stable, whereas a DHCP lease can change and silently break login. That has happened to this project twice.

Whatever address you pick, it must be set in **both** places — the joiner's `server_ip` and the server's `ServerHostname` / `ServerPrivateHostname`.

IPs are hidden by default in the menu for streamer safety. Click to reveal.

## Features

- Sessions survive boss kills, player deaths and area transitions
- In-game overlay menu (no alt-tabbing, no config editing)
- Password-protected sessions
- Real character names shown in player list
- Player count displayed in the HUD
- Join/leave notifications
- Soapstone granting (uses the game's own ItemGive function)
- Phantom timer automatically maxed (summons never expire)
- Hollowing automatically cleared (summon signs always visible)
- Player cap raised from 3 to 6
- Auto-loads on game start (dinput8 proxy)

## Compatibility

- Dark Souls 2: Scholar of the First Sin (Steam), build `TimeDateStamp 0x6322EF1D`
- Windows 10 / 11

The mod identifies the exe by its PE headers at startup and **skips every fixed-address patch on a build it does not recognise**, logging a warning. If Steam ships an update, co-op features go inactive rather than patching arbitrary memory. Check `ds2_seamless_coop.log` for `PatchRegistry: ... -> UNKNOWN build`.

## Building from source

Requires Visual Studio 2022 (C++ Desktop workload) and CMake 3.20+.

```
build.bat
```

That configures with `-A x64`, builds Release, and stages the DLL into `dist/host`, `dist/joiner` and `Release`. The equivalent by hand:

```
cmake -B build -A x64
cmake --build build --config Release
```

The server is not built from this repo — see `third_party/ds3os`.

For the two-machine development setup (the `devloop` harness, the PC2 agent, WinRM, key
management), see **[docs/DEVLOOP_SETUP.md](docs/DEVLOOP_SETUP.md)**.

## Credits

- [ds3os](https://github.com/TLeonardUK/ds3os) by TLeonardUK — server and protobuf interception technique
- [Dear ImGui](https://github.com/ocornut/imgui) — in-game UI
- [MinHook](https://github.com/TsudaKagewortu/minhook) — function hooking

## License

MIT
