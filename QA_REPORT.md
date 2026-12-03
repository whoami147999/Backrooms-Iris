# QA report, version 1.6

This covers the bugs reported against 1.5 and the ones found while testing 1.6. Each entry has a severity,
how to reproduce it, what caused it, what changed and how the fix was checked. "Test" means a check in
`tests/core_tests.cpp`, which runs with `ctest` (or `./build/iris_core_tests`).

Severity: S1 breaks a run or multiplayer, S2 is a serious gameplay or visual problem, S3 is minor.

## Audio

### QA-01 Gunshots sometimes make no sound (S2)

Steps: hold the rifle and fire quickly, or watch another player shoot in multiplayer.

Cause: there was no "a shot happened" event. The client guessed a shot by watching the weapon cooldown
timer drop between frames. Fast rifle fire, or a frame landing at the wrong moment, made the drop too small
to notice. Other players' shots were never played at all.

Fix: each player now has a shot counter (with the item and whether it was a dry click), set by the host's
sim and sent over the network. The client plays one sound per step of the counter. Your own shots play at
your position and other players' shots play from where they stand, muffled by walls like other sounds.
The protocol version went from 12 to 13.

Verification: `test_16_shots` fires the pistol, shotgun, rifle and crowbar 40 times each and checks that
every shot moves the counter by exactly one, names the right item and survives a network round trip. It
also checks that an empty shotgun sends a dry click. `test_16_anim_sync` checks that a second client sees
the first client's shot count.

## Level transitions

### QA-02 Skipping levels, double transitions (S1)

Steps: walk into an exit with two players at once, stand in an exit after arriving, or touch an exit from
behind its wall.

Cause: any touch that passed the checks set the next level directly, inside the per-player update. Two
touches in one tick, or a spawn point close to a door, could fire more than once.

Fix: level changes go through a small state machine in `GameSim`: normal, requested, loading, then resumed
with a 1.5 second grace period before any exit can fire again. `request_exit` checks the player, distance,
side of the wall, the objective lock and the current state. `request_level` checks the level id. Only the
host's sim runs this; clients only send movement.

Verification: `test_16_transit` covers a junk level id, a missing player slot, the wrong side of the wall,
too far away, a locked exit (ticking for two seconds at the door without moving on), two players touching
in the same tick (one transition), a level request during a change, everyone moved to the new spawn, and
the grace period after arriving.

## Animation and held items

### QA-03 Multiplayer animation state (S2)

Steps: two players, one shooting, swinging, crouching, jumping or waving.

Cause: remote players showed walking, crouching, held items and emotes, but not shots, swings or jumps.

Fix: remote players now kick their gun up and show a muzzle flash after a shot, bring the crowbar down in
an arc after a swing and pull their knees up in a jump. All of it comes from synced state (shot timer, shot
counter, height), so a late joiner or a lost packet catches up on the next snapshot.

Verification: `test_16_anim_sync` connects two clients to a host, the second one a second late, drops every
fifth input packet and checks held item, shot count, shot item, emote and position on the second client.

### QA-04 Shoot, swing and throw only with the right item (S3)

The host already rejects a held item the player doesn't own, and attack actions are tied to the selected
item. The first-person recoil only plays for guns and the arc only for the crowbar. Nothing changed here
beyond checking it.

## Gameplay

### QA-05 Stamina drains while running into a wall (S3)

Cause: stamina drained whenever sprint was held and the stick was forward, even when the player didn't move.

Fix: stamina is worked out after collision, from how fast you actually moved. Pushing into a wall recovers
stamina instead.

Verification: `test_stamina` checks that open sprinting still drains it and that 3 seconds against a wall
leaves it above 0.97.

### QA-06 Objectives only near spawn, wrong markers and text (S2)

Cause: objectives were picked from cells close to the start, only three of them, and the text, the marker
and the model came from different tables.

Fix: 5 to 8 objectives per level, spread by distance from spawn with a minimum gap. The label ("TOKEN",
"PUMP", "SEED BAG") comes from one function that the HUD, marker and prop model all use. Optional
objectives say so. Objective props are always sent to clients, however far away they are. The Level 7
field recorder became a waterproof log. Markers have a dark backing so they read on bright levels.

## Collision

### QA-07 Mall hitboxes (S2)

Steps: walk along the mall's upper walkway above a bench, planter or kiosk.

Cause: furniture collision ignored height, so things on the ground floor blocked you on the floor above.

Fix: furniture only collides with what's at your height. The car park uses the same rule per deck.

Verification: the mall walk tool (400 random walks over all three floors, 0 stuck) and the new flight test
(both flights climbed, 0 m to 9.2 m).

## Visuals

### QA-08 Levels 3, 6, 8, 36 and 51 nearly black (S2)

Fix: higher ambient light on those levels, a small automatic lift on the darkest ones, and a brightness
setting under Graphics. Dark levels are still dark.

### QA-09 Airport floor looks missing (S2)

Cause: the window texture painted everything below the horizon black, so the apron outside looked like a
hole.

Fix: a floodlit apron with a taxi line, stop bar and blue edge lights.

### QA-10 THE END grey void (S3)

Cause: a plain grey floor blending into grey fog.

Fix: carpet tiles laid in alternating directions, with seams and stains.

### QA-11 Hotbar numbers covering the icons (S3)

Fix: the key number sits on a tab above each slot and the item count has its own backing.

## Not fixed in 1.6

- Reload animations: the guns don't reload in this game, so there is nothing to animate.
- Fall damage: there isn't any in the game, so the dev menu's "no fall damage" switch does nothing yet.
- Extra floors on Level 5 and Level 188 are still not done.
- The friend's list also asked for screenshot automation, a multi-seed tester, a network sync test and a
  benchmark as separate tools. The network sync test is in the test suite; the dev flags (`--shot`, `--pos`,
  `--seed`, `--dev-menu`) cover screenshots; the other tools live in a scratch folder and aren't in the repo.

# Version 1.6.1

### QA-12 Triangles of light and dark on walls and ceilings (S2)

Steps: play any level with the PS1 look on (the default) and look at a wall or ceiling up close.

Cause: the PS1 look's chunky pixels snap the screen position the picture is read from. At every block edge
that jump looked to the graphics card like a huge zoom out, so it read a blurry mipmap level there instead of
the sharp one. Fog in the same mode was worked out per corner and blended, which is wrong across big triangles.

Fix: the picture is always read from the sharpest level (the bloom still uses the blurred ones), fog is worked
out per pixel, and the small affine texture swim is off.

Verification: screenshots of Level 52, THE END and the airport with the PS1 look on, compared with it off.

### QA-13 THE END's shelves were solid blocks (S3)

Fix: open double-sided shelving with end panels, a back, shelves and a few books.

### QA-14 Made-up level details (S2)

Every level was checked against its Wikidot and Fandom pages (see
`reports/Backrooms Iris level accuracy check.md`). Spawn tables, names, Level 6's light, Level 3's power,
Level 10's vehicles and exit, the Moon's gravity, the Poolrooms' props, Level 188's centre, Level Fun's colours
and 2Two's heat were changed to match. `test_sim_soak` now expects entities only where the tables put them.

### Still not done

- Level 188 has no extra floors. On Wikidot it's an atrium you see from the windows, so stacking floors on it
  would be another invention.
- Level 22 is still an intact car park, where Wikidot's is a collapsed ruin.
- Several wiki entities have no model in the game (Deathmoths, Death Rats, Clickers, The Thing, window
  entities), so those levels are empty instead.

# Version 1.6.2

### QA-15 Indoor decals on outdoor ground (S3)

Cause: the outdoor decal set included cracks and stains, so they were stamped on grass and snow.
Fix: outdoor levels only get leaves and litter on the ground, and streaks on walls.

### QA-16 Blurry lobby ceiling, repeating knots on wooden walls (S3)

Fix: the M.E.G. base ceiling texture is full resolution with seams; plank knots are fainter so the repeat
doesn't show.

### QA-17 README screenshots showed fixed bugs (S3)

The 1.6 screenshots were taken before the 1.6.1 fix. All of them were retaken with the current build.

# Version 1.6.3

### QA-18 Black cut-out shapes on pale surfaces, seen on a Vita (S3)

Steps: PS Vita, Level 33, look at the upper walkway's ledge and the shop shutters.

Cause (likely): decals were hard-edged and fully opaque, and stains, cracks and vent slots are drawn at 6 to
22 percent brightness. The PC's film pass softens them; the Vita has none. Not reproduced on a PC.

Fix: decals blend (stains and mould about half opaque, cracks 70 percent), and the clear texels around a decal
take the decal's own average colour so filtering can't darken the edge.

Verification: before and after screenshots on a PC in the Vita-style render path. Not tested on Vita hardware.

# Version 1.7

### QA-19 VHS filter looked like heavy scanlines (S3)

Cause: the camcorder pass was a scanline overlay and a flat blur. Fix: a recipe from how VHS works (see the
README). The Vita overlay is lighter. Verified by screenshots on a PC with the camcorder on, and in the
Vita-style path. Not tested on Vita hardware.

### QA-20 Mall hitboxes and sameness (S2)

I could not reproduce a stuck spot after the 1.6 fix: 400 random walks over all three floors end with nobody
stuck. What I found instead was that the layout repeated, so 1.7 adds seven block types and tests that every
cell is reachable on 60 seeds (`test_17_mall`). If a specific spot still snags, send the level seed and the
coordinates from the dev menu.

### QA-21 Upper floors (S3, feature)

City buildings and Level 188's hotel ring have storeys joined by a spiral stair. While building it the stair was
found to be unclimbable three times over (the ground floor was still counted under the flight, the landing
overlapped the foot of the stair, and the floor under the next turn was missing). `test_17_stairs` walks one stair
on Levels 11, 70 and 188 to the top.

### Not done in 1.7

- The Thing (Level 7) and the Level 188 window entities.
- Vita hardware testing of any of this. The Vita build is made by CI.

# Version 1.7.1

### QA-22 More Blender props (S3)

Twelve furniture pieces (table, cabinet, fridge, car, counter, sofa, toilet, bathtub, sink, stove, TV, bookcase) come
from the Blender pipeline instead of the old box models. Triangle counts are 140 to 920 each; the car is the
heaviest. Per-chunk vertex counts rose by about 20 percent on Level 11 and TSG 4F0UR (average 17k to 22k on
Level 11) and were unchanged elsewhere. Checked with a chunk budget tool and screenshots. Not checked on a Vita.

# Version 1.8.0

### QA-23 Level 52 from Blender tiles (S2, feature)

The rooms inside Level 52's school blocks come from `tools/blender/tiles/L52_school.blend` (seven tiles, any of four
turns). The bake checks each tile on its own: walls on the grid, solid furniture within a cell of its owner cell, and
every cell reachable from a doorway. It caught one rule break while the tiles were being written, a rug too big for
its cell, and the rule was then limited to solid pieces. `test_18_tiles` floods 36 blocks per seed over 40 seeds
with walls and furniture counted. Every room is reachable, allowing up to two cells per room boxed in by furniture,
and every tile shows up in all four turns. Lockers in the halls now read the room's walls, so they no longer stand
across a doorway when a room is turned. The protocol version went to 14, because Level 52's layout changed.

Chunk budget at PC detail, average vertices per chunk (worst in brackets), before and after this release:

| Level | 1.7.1 | 1.8.0 |
|---|---|---|
| L0 | 10.3k (12.4k) | 20.1k (23.5k) |
| L4 | not recorded | 20.5k (23.9k) |
| L52 | 44.5k (45.8k) | 53.5k (67.2k) |

The ceiling grid is about half of that growth, and it's left out at Vita detail. Not measured on a Vita.

### QA-24 Lighting and the dressing kit (S3)

Lighting changed in the mesher for every level. Each light gets a brighter core inside 42% of its radius, wall bases
are darker (0.80 to 0.66), and wall tops darker where they meet the ceiling (0.84). Floor corner darkening went from
0.82 to 0.70. Levels 0, 4, FUN and 52 also get the Blender dressing kit (ceiling grid, troffer frames, vents,
baseboards; baseboards skip exit doors). Checked by screenshot comparison on Levels 0, 4 and 52 only. Other levels
got the same lighting change but weren't looked at one by one.

### Not done in 1.8

- Vita hardware testing.
- Other levels as tiles. The research report puts Level 290 next, then the other grid levels.

# Version 1.9.0

### QA-25 Searched containers (S2, user report)

Opening a locker or anything else that isn't a door drew the same wooden drawer sliding out of the side, whatever the
piece was. Now each kind opens its own way: lockers, wardrobes, fridges and cabinets over 1.2 m swing a door about 110
degrees, crates and boxes show a dark open top with the lid leaning against the side, and only the rest pull out a
drawer sized to the piece. Two bugs turned up while checking by screenshot. The crate's open top sat 1 cm inside the
model, so it couldn't be seen, and the lid was rotated into the floor. A box stack could be drawn shorter than its
hitbox, so the open top floated above it. The stack now always reaches its hitbox. Checked by screenshot on lockers,
a dresser, a crate and boxes.

### QA-26 Mirror z-fighting, and a z-fight check (S2, user report)

The mirror glass was in the same plane as the front of its frame, so the two flickered. The glass now stands 6 mm
proud. `bake_tiles.py` now refuses two faces that face the same way, lie within 1.5 mm of each other and overlap by
more than 2 mm. A face lying flat against a wall and facing into it is skipped, because nobody can see it. On the
school tiles it found about 30 pairs. Most were trim and chair rails, but some were real layout mistakes: a banner, the READ
sign and a radiator hung across doorways, the piano stood across a door, and the chalkboard ran into a door casing.
All of them are fixed. The check runs on every bake, so new tiles get it too.

### QA-27 Level 290 from Blender tiles (S2, feature)

The multiplex rooms are five tiles in `tools/blender/tiles/L290_multiplex.blend`. The tile code was made general: a
tiled level is a grid of blocks with halls along two sides, and Level 52 (8-cell blocks) and Level 290 (10-cell
blocks) both use it. Level 290's blocks don't line up with the 8-cell chunks, so the mesher draws every block that
overlaps a chunk and keeps the triangles whose middle is inside it. `test_18_tiles` now runs on both levels (36
blocks per seed over 40 seeds, walls and furniture counted), and passes. The protocol version went to 15.

| Level | 1.8.0 | 1.9.0 |
|---|---|---|
| L52 | 53.6k (67.4k) | 53.6k (67.4k) |
| L290 | 36.9k (58.6k) | 28.5k (48.4k) |

Average vertices per chunk at PC detail, worst in brackets. Level 290 got lighter, because the seat rows are one
model per cell and the old screens and wall strips are gone.

### Not done in 1.9

- Vita hardware testing.
- Tiles for the other levels. Level 4's cubicles decide where items spawn (desks are solid cells), the mall and the
  hotels have several floors, and the rest are open floors, terrain or outdoors, which tiles don't suit.

