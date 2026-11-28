# Multiplayer bugs: audit and plan (owner, 22 Nov 2026)

The owner's playtest with a second player turned up four bugs. This is what the code says about
each (read on the live branch as of change set 176, "less smoke"), how sure the cause is, and a
plan to fix them in testable pieces. Nothing here is built yet.

**How a shared game works now** (for reading the causes): the host's machine runs the one
simulation. A joined player's machine runs none: it sends what its hands do (intents) to the
host, receives the whole world 20 times a second (`CONFIG.net.rate`), and draws it about 0.12 s
in the past (`CONFIG.net.interpDelay`), between the last two worlds it was sent
(`net/clientSession.ts`, `App.frame` step 2). Anything a joined player sees change because of
their own hands has therefore been to the host and back, plus that 0.12 s.

## The four bugs

### 1. Only one person at a time can use a tool

**Cause (certain).** There is one set of backpack tools for the whole game, not one per player:
`newItems()` in `sim/items.ts` makes one spanner, one screwdriver, one of each gauge and so on,
with fixed names (`spanner`, `tester`...). While one player holds the spanner it is `held` by
them, and nobody else can take it. This was a choice made when the game had one player (the
CLAUDE.md note "the backpack's tools are one set for the game"), never revisited for sharing.

**Fix.** Each player gets their own backpack set when they join (`addPlayer`), named for them
(`spanner#player-2`), with an `owner`; it goes when they leave (`removePlayer`). The toolkit
takes your own; the simulation's rules that look a tool up by its kind (about nine places, e.g.
the foot pump in `simulation.ts`, the screwdriver in `items.ts`) look up the one in that
player's hand instead. The bench's and shelves' things stay shared, as real ones would be.

**Size:** medium. **Test:** two players each take a spanner and undo bolts on the same truck at
once.

### 2. The bonnet goes up and down for the joined player

**Likely cause (fairly sure).** A click on a bonnet panel opens it on your own screen at once,
then waits for the world to agree (`HingedPanel.pressStart`, `Control.markPending`). It waits
only 0.6 s (`CONFIG.interaction.pendingMs`). For a joined player the round trip is: the next
frame, the host's next tick, its next send (up to 0.05 s), the network both ways, and the 0.12 s
drawing delay. Over the internet that can pass 0.6 s; the panel then falls back to what the
(late) world still says, shut, and swings open again when the world catches up: up, down, up.
A second click while it is swinging is read against the panel's own idea, not the world's, and
can shut it again. (A cab that tips, the Drover's, is worse: its intent TOGGLES on the host,
`cabTilt` in `simulation.ts`, so a repeated press tips it twice.)

**Fix.** A joined player's controls wait for the world to agree for as long as the measured
round trip says, not a fixed 0.6 s (the client session already estimates the host's clock; add
the round trip). The cab tilt sends "tip" or "let down", never "change it", like every other
control. Check the doors and the Scout's lid the same way.

**Size:** small. **Test:** a joined player opens and shuts each bonnet and door; nothing swings
back. (Can be checked here with an added delay on the link: see the harness below.)

### 3. The truck vanished for the joined player in mud

**Cause not yet found.** What the code allows:
- **She is drawn under the ground.** A truck sunk in a bog is drawn where the host says, and the
  ground round her is drawn from the joined player's copy of the ground's memory of the wheels
  (the dig map, sent as presses with each world). If that copy falls behind, the ruts she is in
  are not there on that screen and the ground covers her. The link is the reliable kind, so a
  press should not be lost, but a press made while the joined player was still loading is the
  one to check (the welcome sends the whole map, then presses; a press between the two could be
  missed).
- **She is swapped for her far shape and that goes wrong.** A truck standing with nobody aboard
  is drawn as one baked shape beyond 28 m (`TruckView.setFar`). A stuck, muddy truck with the
  engine off and the driver out counts as parked.
- **She is not in a world she was sent** (`rig.view.group.visible = !!tr`).

**Plan.** Reproduce it with the harness (below), with a truck driven into the proving ground's
bog by one player and watched by the other; log, on the joined side, her drawn place against
the ground under her, whether she is baked, and whether she was in each world. Then fix what
that shows.

**Size:** small to medium once found. **Test:** the same bog, both players watching.

### 4. Right-clicking on a truck crashed the game

**Cause of the freeze (certain); what threw (not yet found).** The right button puts down what
you carry where you look (on a truck: onto her bed or into her lockers). Some error during that
was thrown, and **any error during a frame stops the game for good**: the frame is not guarded
(`App.frame`, run by `renderer.setAnimationLoop`, which does not carry on after an error). The
host's simulation does not guard each intent either (`Simulation.step` checks numbers are
numbers, the owner's foot-pump crash of 19 Nov, but an intent that throws for any other reason
stops the host, and so everyone's game).

**Fix, in two parts.**
- **The safety net (first, small):** on the host, each intent applied inside its own guard: one
  that throws is dropped and logged, the game goes on. Every machine's frame guarded the same
  way, with a small notice on screen ("Something went wrong: ...") so the owner can report the
  words instead of a frozen screen. This turns every crash of this kind into a report.
- **The fault itself:** reproduce with the harness (carry each kind of thing, right-click each
  part of each kind of truck, as host and as joined player) and fix what throws.

**Open question for the owner:** whose game froze: the player who right-clicked, the host, or
both? And what were you carrying?

## A two-player test harness (needed for 2, 3 and 4)

These bugs can't be seen with one player, and the shared game's link goes through PeerJS's
server on the internet, which a session's sandbox can't reach. So first: a **local link** for
testing (`?net=local`), two browsers joined through a small relay on this machine instead of
PeerJS, with an optional added delay (`?lag=300`) to stand in for the internet. It is for
testing only and changes nothing in a real game.

## Fixed since: the host's game in the background

The owner also found the shared game lagged badly while the host's browser was out of focus: the host's world was stepped only in drawn frames, which a hidden page does not get. Fixed in change set 189 (a worker's clock steps and sends the host's world while no frames are drawn).

## Order

| | Piece | Size | What the owner can test |
|---|---|---|---|
| M1 | **The safety net**: no frozen games; any error shown on screen and logged (**built, change set 190**) | small | Play as before; if anything goes wrong you see words, not a freeze. Send them. |
| M2 | **The harness**: two local browsers, a link with a set delay (**built, change set 191**: `?net=local`, `?lag=`) | small | Nothing to test (for the sessions) |
| M3 | **The bonnet and doors**: wait for the world as long as the round trip; the cab tilt says what it wants (**built, change set 191**) | small | Open and shut bonnets and doors as the joined player |
| M4 | **The right-click crash** found and fixed; **the vanishing truck** found and fixed (**looked for, change set 192: neither reproduced; ruts shown to match; both now report in words**) | medium | Right-click on trucks carrying things; drive into a bog with the other player watching |
| M5 | **A set of tools each** (**built, change set 193**) | medium | Both players use the spanner at once |

M1 first: it is small, and it turns the next crash into a message instead of a lost game.
