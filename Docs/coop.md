# Co-op

Dead Iron UE is co-op from the ground up: one player hosts (a listen server: their game is the
server too) and friends join. The host's game runs everything that matters (later, every truck in one
fixed-step loop, as Dead Iron does); players on foot move with Unreal's character movement, which the
owning player predicts and the host corrects. Ported from torque-shed-ue's co-op (its `Docs/coop.md`).

## Hosting and joining

1. One player picks **Host a co-op game** on the title.
2. The game asks the host's router to open UDP port **7777** by itself (UPnP) and finds the public
   address. For the first minute the top right of the screen, and after that the **Esc menu**, says
   what to tell friends: the home address for friends on the same network, and the internet address
   (or which port to forward by hand if the router wouldn't).
3. Friends type that into **Join** and press Enter: `192.168.1.20`, `81.2.3.4:7777`, a host name, or
   `[IPv6]:port`. Games on the same network are also listed on the title by themselves.
4. The first time the game hosts, Windows asks whether to let it through the firewall: tick Private
   and Public.

The router mapping is named `DeadIronUE`, has a two hour lease renewed hourly while hosting, and is
removed when hosting ends or the game closes; one left by a crash is removed at the next start-up.
It is never asked for on test runs, in the editor, or with the title's "Open my router for internet
friends" off.

**EOS friend codes** (for carrier-grade NAT, where no port can be opened): set `[DeadIronCoop]
bUseEOS=True` in `Config/DefaultGame.ini`, put the product's EOS IDs in `Config/DefaultEngine.local.ini`
(never committed), and the host also gets a six-letter code friends join with from anywhere through
Epic's relay. Until then LAN and join by address work alone.

Only the same build can join the same game: the packaging step's `Data/build.json` (version and build
number, Docs/Releases.md) goes into the network version (`Net/DINetVersion.h`).

## Menus

- **Title** (over the yard, a slow turn): your name, Play solo, Host a co-op game, Join (address),
  Join with a friend code (EOS only), co-op games on this network, Open my router for internet
  friends, Exit game.
- **Esc** (or a pad's Start): Continue, how friends join (hosting) or who's in the yard, Return to
  title (the host ending the game sends everyone to their titles), Exit game. Alone it pauses; in
  co-op the world carries on and only your own character lets go of the controls.

## On foot

WASD or the left stick to walk, Shift to run, Space to jump, Ctrl or C to crouch, mouse or the right
stick to look. Others see you as a figure in your colour with your name over you, until proper bodies.

## Checking it hands off

`Tools/coop_test.ps1` starts two copies on one PC, one hosting the estate and one joined at 127.0.0.1,
and passes when each has seen the other's character move (`Game/DIAutoTest.h`). It hosts on its own
port (17777, or the next free one) so a copy of the game left open on the PC, which holds 7777, can't
clash with it, and the guest joins once the host's log says it is up. A packaged build only has the
estate (and the baked level), so the estate is what it hosts; `-Map /Game/Maps/Yard` with `-Editor` for
the grey-box yard. A guest that walks into a wall turns a quarter and tries another way, and one still
waiting for a character logs what it has every 30 s (`DI TEST waiting`).

The host also carries a loose part (the engine's cylinder) for a few seconds and puts it down on the
floor beside it; the guest passes `coop:guest-sees-part-down` when that part lies on its floor, not in
the air. Loose parts and kit things simulate on the host only: on the others' machines they are put
where the host's last movement says (`FollowHost` in `Workshop/DILoosePart` and `Kit/DIKitItem`),
because the engine's physics replication only steers a body the client simulates too. Before that, a
part put down stayed in the air for a guest where it left the hands (0.5.2). `-DIPerf=30` on any run measures
the frame rate over 30 s and passes at 60 fps or better.

## Code

| File | What |
|---|---|
| `Net/DISession.*`, `Net/DISessionEos.cpp` | Host, join, LAN list, friend codes, join instructions |
| `Net/DIRouter.*`, `Net/Upnp.h` | Opening the router's port (Upnp.h is plain C++, tested in `SimTest/Net`) |
| `Net/DINetVersion.*` | Only the same build joins |
| `Game/DIGameMode.*` | Title or play, names, colours, spawn points |
| `Game/DIPlayerController.*`, `UI/DIMenus.*`, `UI/DIHUD.*` | Menus, the frame rate readout |
| `Game/DICharacter.*`, `Game/DIPlayerState.*` | The player on foot, their name and colour |
