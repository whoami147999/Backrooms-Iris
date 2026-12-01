# Backrooms Iris builds canon rooms, invents monsters

Backrooms Iris gets the *places* mostly right and the *inhabitants* mostly wrong. Checked on 2026-12-01 against the full current text of every relevant Wikidot and Fandom page, the game's settings match at least one wiki's concept for 33 of its 38 levels. Only Level 52 (built from a retired "School Halls" page that neither main wiki still has), Level 22 (an intact underground car park where Wikidot has a collapsed multi-storey ruin and Fandom no longer has a car park at all) and the invented layouts of TSG's 2 F4R, L0ST H0P3 and TH3 3ND stand outside current canon. The entity rosters in `src/core/sim.cpp` are the weak spot. **Only 11 of 38 levels field a roster that the wiki they follow fully supports. 19 field no supported entity at all.** "Bacteria", which spawns on 13 levels, does not exist as an entity on either wiki. Smilers spawn on 13 levels where canon does not put them, and Partygoers on four. Naming is a patchwork: Wikidot is the right reference for 29 levels, but "The Lobby", "Pipe Dreams", "Cave System", "The Warehouse" and Level !'s whole design come from Fandom, and "The Endless City", "Infinite Apartments", "The Attic" and "The Car Park" match no current page. Five design choices contradict canon outright rather than just leaving things out: Level 6's working flashlight in recoloured Level 0 rooms, Level 3's "restore power" objective, Level 24's low gravity, Level 10's tractor and lone exit door, and THE END as a true escape. Canon is also moving. Pages behind at least ten of these levels carry rewrite, outdated or deletion banners, so the practical fix is to pick one wiki per level, record the page and access date in the level data, and change the entity tables first.

## Wikidot carries 29 levels, Fandom 7, and Bacteria appears on neither

Each Backrooms level number means different things on the two wikis, and for 10 of the numbers checked here (13, 19, 20, 22, 24, 51, 52, 70, 94 and 290) the two pages describe unrelated places: Fandom's Level 13 is a floating greenhouse, its 19 a 1990s hotel, its 24 an alien landscape, its 51 a Japanese island, its 70 a radioactive garden, its 94 a patchwork of landmarks and its 290 a tropical beach ([Fandom L13](https://backrooms.fandom.com/wiki/Level_13); [Fandom L19](https://backrooms.fandom.com/wiki/Level_19); [Fandom L24](https://backrooms.fandom.com/wiki/Level_24); [Fandom L51](https://backrooms.fandom.com/wiki/Level_51); [Fandom L70](https://backrooms.fandom.com/wiki/Level_70); [Fandom L94](https://backrooms.fandom.com/wiki/Level_94); [Fandom L290](https://backrooms.fandom.com/wiki/Level_290)). "Following a wiki" therefore means choosing one page per level and not blending the two. The table records what the game uses today (names from `src/core/world.cpp`), each wiki's current title, and the wiki each level should follow.

| Level | Game name | Wikidot title (now) | Fandom title (now) | Follow | Setting | Entities |
|---|---|---|---|---|---|---|
| 0 | The Lobby | Threshold | The Lobby (rewrite started 2026-12-01) | Fandom (name) / both (look) | Strong | Wrong |
| 1 | Habitable Zone | Habitable Zone | The Parking Lot | Wikidot | Partial | Partial |
| 2 | Pipe Dreams | Abandoned Utility Halls | Pipe Dreams | Wikidot | Partial | Partial |
| 3 | Electrical Station | Electrical Station | The Electrical Station (rewrite 90%) | Wikidot | Partial | Match (WD) |
| 4 | Abandoned Office | Abandoned Office (in rewrite) | The Abandoned Office | Fandom | Partial | Wrong |
| 5 | Terror Hotel | Terror Hotel | Antiquity | Wikidot | Partial | Wrong |
| 6 | Lights Out | Lights Out (outdated) | Lights Out | Wikidot | Wrong | Wrong |
| 7 | Thalassophobia | Thalassophobia (outdated) | Thalassophobia | Wikidot | Partial | Wrong |
| 8 | Cave System | Cave Systems | Cave System (rewrite ~50%) | Wikidot | Partial | Partial |
| 9 | The Suburbs | The Suburbs | Darkened Suburbs | Wikidot | Strong | Match |
| 10 | Bumper Crop | Bumper Crop | The Bumper Crop (rewrite) | Wikidot | Partial | Wrong |
| 11 | The Endless City | The City That Never Sleeps | Concrete Jungle | Wikidot | Partial | Wrong |
| 13 | Infinite Apartments | The Boiling Frogs | Vitrum Madness | Wikidot | Strong | Wrong |
| 19 | The Attic | Attic Floorboards (in rewrite) | Abyss Inn | Wikidot | Partial | Wrong |
| 20 | The Warehouse | Boreas Structure ("Fun Zone") | The Warehouse (rewrite + deletion candidate) | Fandom | Partial | Wrong |
| 21 | Numbered Doors | Numbered Doors (outdated) | Numbered Doors | Fandom | Partial | Wrong |
| 22 | The Car Park | Ruins Left Behind (in rewrite) | carousel poem (old page deleted 2026-07-27) | Wikidot | Wrong | Wrong |
| 24 | The Moon | The Moon | Extraterrestre | Wikidot | Partial | Wrong |
| 33 | The Infinite Mall | The Infinite Mall (outdated) | Dead Mall | Wikidot (+ Fandom neon) | Partial | Partial |
| 36 | Airport | Timeless Airport | Desolate Terminal | Fandom | Strong | Partial |
| 37 | Sublimity | Sublimity | Sublimity | Either (identical) | Partial | Match |
| 51 | The Forgotten City | The Forgotten City (in rewrite) | The White Kanji | Wikidot | Partial | Wrong |
| 52 | School Halls | DESTINATION REACHED | The Greenfield Campus | Legacy "School Halls" (or Fandom) | Off-canon | Wrong |
| 70 | Froidetown | Froidetown | Gamma Garden | Wikidot | Partial | Match |
| 94 | Motion | Motion | Haphazard Remnants | Wikidot | Strong | Match |
| 188 | Courtyard of Windows | The Courtyard of Windows | The Windows (rewrite due 2027-01-05) | Wikidot | Wrong | Partial |
| 290 | Multiplex | Multiplex (outdated) | Surreal Relaxation | Wikidot | Strong | Wrong |
| Fun | Level Fun "=)" | Level 26 "The SS Fun =)" | Level Fun | Wikidot | Partial | Match (WD) |
| ! | Run For Your Life | "A Long Forgotten Exclamation..." | Level ! | Fandom | Partial | Partial |
| TSG ×8 | TH3 SH4DY GR3Y layers | TH3 SH4DY GR3Y | none (deleted 2024) | Wikidot | Mixed | Mixed |
| THE END | The Last Level | none (404) | The End | Fandom | Strong | Match |

Sources for titles and banners: each level's Wikidot page (`backrooms-wiki.wikidot.com/level-N`) and Fandom page (`backrooms.fandom.com/wiki/Level_N`), cited per level below.

### The entity table is the single biggest accuracy lever

The game has nine hostile entity types (Bacteria, Hound, Smiler, Skin Stealer, Partygoer, Landlord, Faceling, Mangled, Animation) plus the friendly Fallen Angel, and `population()` in `src/core/sim.cpp` assigns them per level. Checked against canon, **Bacteria is unsupported everywhere**. The Wikidot entity index has no entity of that name, a Fandom search returns no such page ([Wikidot Entities](https://backrooms-wiki.wikidot.com/entities); [Fandom search](https://backrooms.fandom.com/api.php?action=query&list=search&srsearch=Bacteria%20entity)), and the only "bacteria" in canon is real Legionella and E. coli in Fandom's Level 37 water ([Fandom L37](https://backrooms.fandom.com/wiki/Level_37)). Its origin was not traced; it may come from fan games, but that is unconfirmed. Partygoers are canon only for Wikidot's Level Fun ship and Fandom's Level ! ([Wikidot Level 26](https://backrooms-wiki.wikidot.com/level-26); [Fandom Level !](https://backrooms.fandom.com/wiki/Level_!)). On Fandom, "Partygoers" now redirects to the Sanguine Festivus virus ([Fandom API](https://backrooms.fandom.com/api.php?action=query&titles=Partygoers&redirects=1&format=json)).

| Level | Game roster (`sim.cpp`) | Canon roster for the wiki to follow | Unsupported in game |
|---|---|---|---|
| 0 | Bacteria, Smiler ×2, Hound | none (WD "unknown", FD "devoid") | all |
| 1 | Hound ×4, Bacteria | WD: Smilers, Hounds, Dullers, Clumps, Skin-Stealer, others | Bacteria |
| 2 | Hound ×3, Bacteria, Smiler ×2 | WD: Smilers (main), Clumps, Deathmoths, Hounds (rare now) | Bacteria |
| 3 | Hound ×3, Smiler ×2 | WD: Hounds, Facelings, Wretches, Deathmoths, Smilers, Skin-Stealers | none |
| 4 | Bacteria, Smiler | FD: no hostile life (WD: Hounds, Dullers) | all |
| 5 | Partygoer ×4, Smiler ×2 | WD: Deathmoths (hive), Hounds, Skin-Stealers, Watchers | all |
| 6 | Smiler ×5, Bacteria | none (WD), mold only (FD) | all |
| 7 | Smiler ×2 | WD: The Thing, "Tiny" | all |
| 8 | Smiler ×5, Hound ×2 | WD: spiders, wranglers, deathmoths; Smilers only in Handyland | Hound (Smiler partial) |
| 9 | Skin Stealer ×3, Hound ×2 | both wikis list both | none |
| 10 | Hound ×3, Skin Stealer | none ("No Hostile Entities") | all |
| 11 | Skin Stealer | WD: no natives; Facelings and Hounds most numerous | Skin Stealer |
| 13 | Skin Stealer ×2, Partygoer, Smiler | none (lethargy hazard) | all |
| 19 | Smiler ×3, Hound | none | all |
| 20 | Hound ×2, Smiler ×2 | FD: none named (toppling shelves) | all |
| 21 | Bacteria, Skin Stealer | FD: devoid (WD: Clickers) | all |
| 22 | Hound ×3, Skin Stealer | WD: none named | all |
| 24 | Hound ×2 | WD: harmless Moon Mites, "Beauford" | all |
| 33 | Skin Stealer ×2, Smiler, Partygoer ×2 | WD: Hound, Duller, Death Rats, Skin-Stealer; Smiler when corroded | Partygoer |
| 36 | Bacteria, Smiler ×2, Hound | FD: Smilers, Hounds, Deathmoths (uncommon) | Bacteria |
| 37 | none | none | none |
| 51 | Hound ×3, Smiler ×2 | WD: Deathmoths, Death Rats, Crawlers | all |
| 52 | Faceling ×2, Smiler, Bacteria | Legacy: teachers, students, The Principal | all (Facelings snippet-only) |
| 70 | Hound, Skin Stealer (more Hounds at night) | WD: both listed, plus Death Rats, Smilers, others | none |
| 94 | night: Animation ×4, Smiler, Hound | WD: Animations at night, plus Smilers, Hounds | none |
| 188 | Bacteria, Skin Stealer, Smiler | WD: window entities, pink-dress Facelings, Skin-Stealers | Bacteria, Smiler |
| 290 | Partygoer ×2, Skin Stealer, Smiler ×2 | none (one friendly wanderer) | all |
| Fun | Partygoer ×7 | WD: Partygoers (HQ), Carnivorous Balloons | none |
| ! | Partygoer ×10, Hound ×3, Bacteria, Smiler ×3 | FD: Deathmoths, Smilers, Partygoers, Hounds, Skin-Stealers | Bacteria |
| TSG 0Z3R0 | night: Bacteria ×2, Hound ×2 | undocumented night hunters | stand-ins |
| TSG 1ON3 | Landlord | Landlord | none |
| TSG 2TW0 | Fallen Angel ×3 | fallen angels | none |
| TSG 3THR33 | Skin Stealer ×2 | hostile island humans, armed M.E.G. | Skin Stealer |
| TSG 4F0UR | Faceling ×4, Mangled, Smiler | Smilers, Skin-Stealers, mugger Facelings, giant Mangled | none |
| TSG L0ST H0P3 | Smiler ×4, Bacteria | none documented | all |
| TSG 2 F4R | Bacteria ×2, Hound ×3 | none documented | all |
| TH3 3ND, THE END | none | none | none |

The cheapest pass is mechanical: delete Bacteria from every row; remove Smilers from 0, 4, 5, 6, 7, 13, 19, 20, 51, 52, 188, 290 and L0ST H0P3; and move Partygoers off 5, 13, 33 and 290. That leaves several canonically empty levels (0, 6, 10, 13, 19, 21, 22, 37, 290). In canon their danger comes from the environment itself, and the per-level notes below suggest canon hazards that can do the job monsters do now.

### Half the level-to-level hops are canon, and Level 11 can legitimise the rest

The `next` column in `src/core/world.cpp` chains the levels 0→1→…→10→19→20→21→22→33→36→37→Fun→!→51→52→70→94→188→290→24→11→13→TSG→THE END→0. The opening run follows canon closely. Every hop from 0 through 10 has a documented exit on at least one wiki: Level 0's flickering wall to 1, the Level 3 elevators to 4, the Level 5 boiler room to 6, the sound of waves from 6 to 7, the cave from 7 to 8, the 9th Road from 8 to 9 and the grass walkways from 9 to 10 ([Wikidot L0](https://backrooms-wiki.wikidot.com/level-0); [Wikidot L3](https://backrooms-wiki.wikidot.com/level-3); [Wikidot L5](https://backrooms-wiki.wikidot.com/level-5); [Wikidot L6](https://backrooms-wiki.wikidot.com/level-6); [Wikidot L7](https://backrooms-wiki.wikidot.com/level-7); [Wikidot L8](https://backrooms-wiki.wikidot.com/level-8); [Wikidot L9](https://backrooms-wiki.wikidot.com/level-9)). So do 19→20 (broken doors), 20→21 (Fandom's off-white door), 21→22 (holes in the floor), 22→33 (Wikidot's "upstairs at Level 22"), 36→37 (Fandom's overflowing sink) and the full TSG sequence ([Wikidot L19](https://backrooms-wiki.wikidot.com/level-19); [Fandom L20](https://backrooms.fandom.com/wiki/Level_20); [Wikidot L22](https://backrooms-wiki.wikidot.com/level-22); [Wikidot L33](https://backrooms-wiki.wikidot.com/level-33); [Fandom L36](https://backrooms.fandom.com/wiki/Level_36)). The hop 10→19 is not canon, because Level 10's documented exit is following a dirt road to Level 11 ([Wikidot L10](https://backrooms-wiki.wikidot.com/level-10)). Neither are the hops from 37 onward, apart from 51→52, which only Fandom's version of 51 supports ([Fandom L51](https://backrooms.fandom.com/wiki/Level_51)). Wikidot calls Level 11 "the unofficial hub of the Backrooms", with exits nearly everywhere ([Wikidot L11](https://backrooms-wiki.wikidot.com/level-11)), and its mall leads to 33 and its high-school buildings lead to 52 ([Wikidot L33](https://backrooms-wiki.wikidot.com/level-33); [Fandom L52](https://backrooms.fandom.com/wiki/Level_52)). Moving Level 11 to follow Level 10 and branching from it would make far more of the run canon-consistent than any single cosmetic change.

## Levels 0 to 6: faithful shells, crowded with the wrong monsters

### Level 0 looks right and should be empty

**Canon.** Wikidot titles it "Threshold" (nickname "The Yellow Hell"); Fandom titles it "The Lobby", and Fandom started a rewrite on 2026-12-01. Both describe yellowed wallpaper, damp carpet that Wikidot specifies as Berber-style and "closer to a brownish beige", buzzing fluorescents and a segmented room maze. Wikidot adds named variants (Arches, Pillars, Holes, Blackout Zones, Red Rooms), "Peripheral Shift" re-layouts and an "Isolation Effect" that keeps people who enter together apart. Fandom adds a ~1 m crawlspace above the drop ceiling and the **Manila Room**, which has manila wallpaper and one orange-tinted light and is an exit to 1/2. Wikidot says entities are "unknown" and reports only possibly hallucinated "dark figures"; Fandom says "Devoid of Entities". You enter by noclipping. Exits are a flickering wall to Level 1 (Wikidot) or exit doors, vents, the Manila Room and long walks into Level 1's garages (Fandom) ([Wikidot L0](https://backrooms-wiki.wikidot.com/level-0); [Fandom L0](https://backrooms.fandom.com/wiki/Level_0)).

**Game vs canon.** The wallpaper, beige carpet, fluorescents, room maze and square pillars all match. The roster of Bacteria, two Smilers and a Hound contradicts both wikis. The light-buzz spikes, Peripheral Shift, Manila Room and crawlspace are missing.

**Fix (follow Fandom for the name, both for the look).** Spawn no entities; if the opening level needs tension, use Wikidot's ambiguous dark figures that vanish when looked at. Add a Manila Room as the exit room and a Pillars variant zone.

### Level 1 needs pillars, blackouts and exit-sign corridors

**Canon.** "Habitable Zone" on Wikidot, "The Parking Lot" on Fandom. Wikidot describes wide halls with discoloured walls and occasional concrete pillars, "an endless chimera between an underground parking lot and an abandoned warehouse", with pipes leaking onto the floor. Its signature features are **Crates** that appear behind your back and vanish unobserved, **Flickering** blackouts during which entities hunt, and narrow, safer **Corridors** reached through push doors under green exit lights. Fandom has 2,000 floors, ramps, stairwells, dead cars, puddles that release fog, and warehouses behind coloured doors. Hounds and Smilers are on both wikis' lists (Fandom: Smilers hunt only in blackouts). The main exit to Level 2 is a gradual change as pipes and dials appear (Wikidot), or stairs and unlocked doors (Fandom) ([Wikidot L1](https://backrooms-wiki.wikidot.com/level-1); [Fandom L1](https://backrooms.fandom.com/wiki/Level_1)).

**Game vs canon.** Concrete, puddles, fluorescents, crates and Hounds match. The game's "long concrete partition walls" are not canon: Wikidot has open pillared halls plus separate corridors. Bacteria is not listed on either wiki.

**Fix (follow Wikidot).** Replace partition walls with a pillar grid, add level-wide Flickering blackouts that trigger Smiler spawns (both wikis support this), dress the exit door as a green-exit-light push door, and remove Bacteria.

### Level 2 is right in spirit but has the wrong lighting details

**Canon.** Wikidot's "Abandoned Utility Halls" are tight, Euclidean maintenance tunnels with strict 45° corners and hall lengths in ~5 m multiples. Walls are chalky concrete or brick, covered floor to ceiling in dead machinery and pipes, with trolleys, oil drums and boxes along the halls. Lighting is series-wired fluorescents in industrial white or orange, so one broken light blacks out a block. Doors come in many colours and mostly lock. Fandom's "Pipe Dreams" is rusting utility tunnels with steam areas at 60–100 °C and "no doors" (exits are crawlspaces). Wikidot lists Smilers as "almost becoming the main entity" plus Clumps and Deathmoths, and says Hounds are now "not noteworthy". Exits are unlocked doors to 1, 3 and 4 (Wikidot) or fire exits to 1 and 3 (Fandom) ([Wikidot L2](https://backrooms-wiki.wikidot.com/level-2); [Fandom L2](https://backrooms.fandom.com/wiki/Level_2)).

**Game vs canon.** The narrow rusty-pipe tunnels match both wikis. The "metal floor grates at junctions" and "caged bulbs" appear in neither. The name is Fandom's, but Fandom's "no doors" rule conflicts with the game's door exits, while Wikidot's coloured doors fit them. Bacteria is unsupported.

**Fix (follow Wikidot; rename to "Abandoned Utility Halls" or note the Fandom name).** Make Smilers the main threat and Hounds rare, add Clumps if an entity slot opens, swap caged bulbs for fluorescent tubes that black out in blocks, and add 45° corners, trolleys and drums. Remove Bacteria.

### Level 3's machines should be dangerously alive, not dead

**Canon.** Both wikis call it the Electrical Station. Wikidot: an "extremely dangerous old electrical facility" with inconsistent brick walls, dusty concrete floors and dim fluorescents. Walls are covered in wiring and buzzing machinery, pipes carry scalding black sludge, and **indestructible metal bars** wall off most of the level. Hall sizes vary wildly, down to 5 ft × 14 in. Machinery "appears to be able to operate autonomously" but sparks and explodes. Special rooms are Generator Rooms, Assembly Lines, Boiler Rooms and safe Sanctums. Fandom says the power comes from an unknown source. Wikidot entities hunt in coordinated brigades: Hounds, Facelings, Wretches, Deathmoth swarms, Smilers and Skin-Stealers. Exits are elevators to 4 or 5 (both wikis) ([Wikidot L3](https://backrooms-wiki.wikidot.com/level-3); [Fandom L3](https://backrooms.fandom.com/wiki/Level_3)).

**Game vs canon.** The name, machinery and dim light fit. The **"restore power" objective contradicts both wikis**: power is live and dangerous on Wikidot and runs from an unknown source on Fandom. "Two-wide concrete corridors" conflict with brick walls and wildly varied hall widths. The Hound/Smiler roster is valid on Wikidot.

**Fix (follow Wikidot).** Reframe the objective as surviving or shutting down faulty live machinery (sparking boxes, exploding generators), switch walls to brick, vary corridor widths with some crawl-tight halls, add barred-off sections and sludge pipes, and make the exit an elevator.

### Level 4 already matches Fandom's office and should be a safe breather

**Canon.** Wikidot (mid-rewrite) describes an office "almost completely devoid of furniture", with blacked-out windows (unblacked ones "are considered traps") and Almond Water coolers and vending machines, and calls it the best place to meet people. Fandom describes barren rooms and cubicles, workrooms with desks and computers, windows onto a fake rainy sky with rain as the only sound, and stairwells that loop back. Wikidot has observed only Hounds and Dullers and calls the one Smiler report unproven; Fandom says "devoid of all hostile life". Exits are office stairs to 5 and 6 (Wikidot) or classical-music doors to 5 and hatches to 6 (Fandom) ([Wikidot L4](https://backrooms-wiki.wikidot.com/level-4); [Fandom L4](https://backrooms.fandom.com/wiki/Level_4)).

**Game vs canon.** Cubicles, carpet, desks and computers match Fandom. Bacteria and Smiler contradict both wikis. Windows, rain audio, Almond Water vending and looping stairwells are missing.

**Fix (follow Fandom).** Remove all hostile spawns, add rain-streaked windows with constant rain audio and Almond Water vending machines, and dress the exit to Level 5 as a door with faint classical music behind it.

### Level 5 needs Deathmoths and jazz, not Partygoers and key cards

**Canon.** Wikidot's "Terror Hotel" (Fandom now calls it "Antiquity") is a self-cleaning 1930s hotel with 1920 furniture, where turntables play smooth jazz. The **Main Hall** has mahogany-red and gold-ornate wallpaper, walnut, marble or red-and-gold floors, gold door placards with random numbers, many locked doors and elevators numbered 1–382. **The Beverly Room** has doors on every surface and an unfinished mahjong game under a chandelier. A steamy **Boiler Room** has pipes carrying Almond Water. Wikidot entities: Deathmoths ("one of the many central hives"), Hounds, Woodlins, Skin-Stealers, Watchers and others; no Smilers or Partygoers. Fandom has Living Portraits. Exits are the elevator to 3, stairs to 4, the Boiler Room to 6 and a dark wooden door to 9 ([Wikidot L5](https://backrooms-wiki.wikidot.com/level-5); [Fandom L5](https://backrooms.fandom.com/wiki/Level_5)).

**Game vs canon.** The patterned carpet, ballroom and guest rooms fit. The **key cards needed to leave are invented**. Partygoers and Smilers contradict both wikis.

**Fix (follow Wikidot).** Swap the roster to Deathmoths (new type) or Hounds and Skin Stealers from the existing set. Replace key cards with numbered gold placards and an exit through the Boiler Room. Add the jazz, the mahjong table and red-and-gold decor.

### Level 6 breaks canon with a flashlight in a recoloured Level 0

**Canon.** Wikidot: "total and complete darkness… light sources brought into the level have no function", a tight maze of smooth, cold, probably concrete halls, "eerily silent, akin to a soundproof room", with no entities, only dangerous humans such as a voice-mimicking "Mimicry" community. Fandom: a pitch-dark tundra with moldy pipe corridors below, where flashlights are "extinguished upon entry" and the only life is mold. Exits are a stairwell to Level 7 found by following "the faint sound of waves" (Wikidot) or a light source or long walk to 7 (Fandom). The Wikidot page is flagged outdated ([Wikidot L6](https://backrooms-wiki.wikidot.com/level-6); [Fandom L6](https://backrooms.fandom.com/wiki/Level_6)).

**Game vs canon.** Building Level 6 as Level 0 drained of colour, navigated by flashlight, contradicts both wikis. Five Smilers and Bacteria contradict both.

**Fix (follow Wikidot).** Rebuild it as narrow concrete halls in which the flashlight flickers out on entry, which keeps the game's "dark" level flag but removes the beam. Guide players by sound (wave audio near the exit stairwell, footstep echoes) and remove all entities. If a threat is required, a mimicked teammate voice heard through proximity chat is the canon-flavoured option.

## Levels 7 to 19: right settings, wrong residents, three wrong names

### Level 7 needs one sea monster and the sideways entrance room

**Canon.** Both wikis title it "Thalassophobia", but the texts differ. Wikidot (outdated banner) has an infinite ocean under "a high concrete ceiling suspended above the water", reached through a furnished entrance room with puddle-deep water. The room is built sideways, so its door opens 4.5 m above the sea. Depth zones run to an Abyss below 7 km, and Fort Surrender, a cult outpost, stands on a rock island. Fandom has a rusted bunker with knee-deep 4 °C water under an overcast, foggy sky. The only entity on either wiki is The Thing (Wikidot adds "Tiny"). Exits are an underwater cave to Level 8 and a sea-floor door to Level 9 ([Wikidot L7](https://backrooms-wiki.wikidot.com/level-7); [Fandom L7](https://backrooms.fandom.com/wiki/Level_7)).

**Game vs canon.** The concrete ceiling over open water and the wading water follow Wikidot. The two Smilers are unsupported.

**Fix (follow Wikidot).** Replace the Smilers with a single large unseen threat (sound, wake, shadow below) standing in for The Thing. Add the furnished entrance room and a rock island, and make the exit a dive to the cave.

### Level 8's glowing fungus belongs in specific zones, and Hounds do not belong at all

**Canon.** Wikidot's "Cave Systems" are cold karst caves: smooth "eye-shaped" phreatic tubes, troughs, boulder-choked chambers, jagged "stalagspikes", floating rocks where gravity changes, flashlights reduced to about 12 lumens, sudden Almond Water floods and foul air. Bioluminescence is habitat-specific: glowing fungi in "Hyperspace Lane", tree-sized mushrooms in "Rottnest Jungle" and blood-red moss in "Handyland". Entities are spiders, mile-long wranglers, deathmoths, death rats and wretches, with Smilers only in Handyland; **Hounds are never mentioned**. The M.E.G. "9th Road", marked every 50 m, leads to Level 9. Fandom (mid-rewrite) has cliffs, rotten bridges and moth- and spider-like entities ([Wikidot L8](https://backrooms-wiki.wikidot.com/level-8); [Fandom L8](https://backrooms.fandom.com/wiki/Level_8)).

**Game vs canon.** Glowing fungus and smooth rock are supported. Spreading glow patches everywhere, the missing water and the Hounds are not.

**Fix (follow Wikidot; its spelling is "Cave Systems").** Remove Hounds. Limit Smilers to a red-moss zone. Add flooding pools, stalagspikes, a dimmed flashlight and numbered 9th Road markers that lead to the exit.

### Level 9 is the most accurate level in the game

**Canon.** Wikidot's "The Suburbs" is an infinite suburb at midnight: furnished, powerless houses, wet unpainted asphalt with leaves and puddles, and street lamps "usually powered off… some flicker", with fog that spawns The Mangled. Fandom's "Darkened Suburbs" makes sodium streetlights the main light and locks the houses behind blacked-out windows. Both list Skin-Stealers and Hounds. Following arrow street signs leads to Level 11, and grass walkways lead to Level 10 ([Wikidot L9](https://backrooms-wiki.wikidot.com/level-9); [Fandom L9](https://backrooms.fandom.com/wiki/Level_9)).

**Game vs canon.** The name, houses and roster match. The orange sodium-style streetlight colour in `world.cpp` follows Fandom, which mixes the two canons.

**Fix (follow Wikidot).** Turn most streetlights off with a few flickering, add fog and wet leafy roads, and keep the houses enterable. The Mangled emerging from fog would be a canon addition, and the game already has the Mangled type.

### Level 10's farm set-piece invents its key props

**Canon.** Both wikis call it "Bumper Crop" (Fandom is mid-rewrite): endless wheat and barley plots divided by tree lines under a permanent overcast, "leaden" sky, with lakes, sheds and empty barns. Tyre-rutted dirt tracks exist, but "no such vehicles have ever been observed". Wikidot rates it "No Hostile Entities"; the only life is worms in the soil. Exits are following a road to Level 11, a canola patch to Level 184, or swimming into a lake ([Wikidot L10](https://backrooms-wiki.wikidot.com/level-10); [Fandom L10](https://backrooms.fandom.com/wiki/Level_10)). The Wikidot barn photo shows a red-brick barn with a grey gabled roof ([image](https://backrooms-wiki.wdfiles.com/local--files/level-10/Level%2010%20-%20Farm%20Barn.jpg)).

**Game vs canon.** The **tractor contradicts the text**. The silo, hay bales and fenced yard are invented. A red gambrel barn differs from the brick gabled reference. The **lone exit door contradicts** the road exit, and Hounds and a Skin Stealer contradict "No Hostile Entities".

**Fix (follow Wikidot).** Remove the tractor and entities, add tree lines, barley, lakes and rutted tracks, and make the exit "walk the dirt road until it ends". A door at the road's end keeps the game's exit system. The road leads to Level 11, which argues for re-pointing Level 10's `next` from 19 to 11.

### Level 11 has the wrong name and lacks the settlements that define it

**Canon.** Wikidot's "The City That Never Sleeps" is an empty Western metropolis with grid blocks, subways, canals and railways. **A third of buildings are sealed**, with black mirror windows, while open ones are sparsely furnished but have working utilities. Cars move when unobserved. About 129,500 people live there in settlements including M.E.G. Base Beta and B.N.T.G. New Times Square. No entities are native, but Facelings and Hounds are most numerous, and a "Level 11 Effect" makes attacks less likely. Fandom's "Concrete Jungle" is a smoggy, lifeless, non-Euclidean city ([Wikidot L11](https://backrooms-wiki.wikidot.com/level-11); [Fandom L11](https://backrooms.fandom.com/wiki/Level_11)).

**Game vs canon.** "The Endless City" matches neither title. Enterable buildings and "few entities" fit Wikidot loosely. Neither wiki confirms the daytime sky. The lone Skin Stealer is not one of the city's listed entities.

**Fix (follow Wikidot).** Rename to "The City That Never Sleeps", seal a third of buildings behind black mirror glass, add a friendly settlement (the game already has M.E.G. NPCs), and swap the Skin Stealer for a rare, slow-to-aggro Hound or Faceling.

### Level 13 builds Wikidot's apartments but should replace its monsters with lethargy

**Canon.** Wikidot's "The Boiling Frogs" is a 20th-century apartment complex: dim beige or white plaster halls with laminate or linoleum floors, 290 floors, unreliable elevators, and identical flats (kitchen-living room, bedroom, bathroom) whose fridges restock and whose TVs play vintage shows. Its hazard class is "Non-Entity Hazards": residents grow lethargic, stay in, and vanish. Bland doors lead to Levels 0, 114 and others, and the bottom stairs lead to Level 70 ([Wikidot L13](https://backrooms-wiki.wikidot.com/level-13)). Fandom's Level 13 is an unrelated greenhouse with distant "party-like" music ([Fandom L13](https://backrooms.fandom.com/wiki/Level_13)).

**Game vs canon.** The corridors and furnished flats fit Wikidot. "Infinite Apartments" is not its name. Skin Stealers, a Partygoer and a Smiler contradict "no entities".

**Fix (follow Wikidot).** Rename to "The Boiling Frogs" and remove the entities. Add a lethargy mechanic, such as stamina or sanity drain while inside a flat with the TV on, plus restocking fridges and stairwells.

### Level 19 is missing its orange glow

**Canon.** Wikidot's "Attic Floorboards" (in rewrite) is randomly shaped attic spaces cluttered with boxes and vintage furniture, damp and cobwebbed. Floors are pink insulation and floorboards, sloped ceilings run down to the floor, empty door frames join rooms, and a faint glow comes from no source. Its landmark is the **Orange Glow**, a fire-like light through some floorboards that lures people and alters memory. No entities are documented. You enter through holes in Level 1. Broken doors lead to Levels 5, 12, 20 and 289, and falling through non-glowing boards leads elsewhere. Fandom's 19 is an entity-free hotel ([Wikidot L19](https://backrooms-wiki.wikidot.com/level-19); [Fandom L19](https://backrooms.fandom.com/wiki/Level_19)).

**Game vs canon.** The dark attic, slopes and boxes fit. The name is short of canon, the "lanes between boxes" layout is not described, and Smilers and a Hound contradict both wikis.

**Fix (follow Wikidot).** Rename to "Attic Floorboards" and remove the entities. Make the Orange Glow the hazard, a light that pulls players toward it and disorients them. Add pink insulation, door frames and irregular rooms, and dress the exit to Level 20 as a broken door, which is canon.

## Levels 20 to 37: two levels rest on unstable or deleted pages

### Level 20 follows a Fandom page that may be deleted

**Canon.** Fandom's "The Warehouse" is "a modern, well-ventilated depot" at about 10 °C, with crudely stacked crates, shelving, forklifts and pallet jacks, lights that buzz and change brightness, windows onto an unreachable "large parking lot at dusk", and art-deco remnants. Its hazards are toppling crates and shelves, with no named entities, and its residents are human factions including the Forklifters. Exits are a single off-white door in an empty room to Level 21, and doors labelled "Exit" (to 9 or 22) or "Neighborhood" (to 9). The page carries a rewrite banner and a **deletion-candidate notice** ([Fandom L20](https://backrooms.fandom.com/wiki/Level_20)). Wikidot's Level 20 is the unrelated "Boreas Structure"/"Fun Zone" activity palace ([Wikidot L20](https://backrooms-wiki.wikidot.com/level-20)).

**Game vs canon.** The warehouse concept, forklifts and buzzing lights match Fandom. Blue-and-orange racking and yellow aisle lines are generic additions, and Fandom's own photos show bare floors, yellow columns and red trusses ([image](https://static.wikia.nocookie.net/backrooms/images/d/d7/Level_20_New1.png/revision/latest?cb=20230106223958)). The free-standing aisle door is not a canon exit. Hounds appear only on Wikidot's Fun Zone, and Smilers on neither.

**Fix (follow Fandom).** Remove the entities and make falling racks and brightness drops the threat. Move the exit into an empty side room with one off-white door, and add dusk-lit windows. Record the access date, because the page may vanish.

### Level 21 should be entity-free

**Canon.** Both wikis call it "Numbered Doors". Fandom has a corridor labyrinth of evenly spaced metal doors over white-to-tan carpet, silent fluorescents, sprinklers and potted plants, a "Lobby Room" hub, rooms behind doors that imitate hotels, offices and classrooms, and decaying "Shifting Areas"; it is **"Devoid of Entities"**. Three-digit doors lead to random levels. Wikidot (outdated) has four 26-mile halls meeting at a central desk square and a neon red "Exit" door, and names Clickers as the common entity ([Fandom L21](https://backrooms.fandom.com/wiki/Level_21); [Wikidot L21](https://backrooms-wiki.wikidot.com/level-21)).

**Game vs canon.** The name matches. Bacteria and a Skin Stealer are on neither wiki.

**Fix (follow Fandom).** Remove the entities and add a Lobby Room, rooms behind doors, decaying zones that black out, and three-digit door numbers on the exits.

### Level 22 has no current Fandom page and a ruined Wikidot one

**Canon.** Wikidot's "Ruins Left Behind" (being rewritten) was once a 20th-century **multi-storey** car park that became the micronation "Emstable", with tents, shacks and the elite on the top floors. It is now "abandoned and destroyed", with rubble, girders, gaping holes, rusted cars and abandoned tents, and no named entities. Holes in Level 21's floor lead in, and going "upstairs at Level 22" leads to Level 33 ([Wikidot L22](https://backrooms-wiki.wikidot.com/level-22); [Wikidot L33](https://backrooms-wiki.wikidot.com/level-33)). Fandom deleted its Level 22 on 2026-07-27 and replaced it with an unrelated carousel poem ([Fandom L22 log](https://backrooms.fandom.com/api.php?action=query&list=logevents&letitle=Level_22); [Fandom L22](https://backrooms.fandom.com/wiki/Level_22)).

**Game vs canon.** The intact, underground three-deck structure with spiral ramp towers is invented. Hounds and a Skin Stealer are undocumented.

**Fix (follow Wikidot).** Keep the decks but make it above-ground and ruined: rubble, holes that drop a deck, shredded cars, tents and shopping trolleys. Remove the entities in favour of collapse hazards, and make the top-deck exit a stair "upstairs" to 33, which is canon. Rename to "Ruins Left Behind".

### Level 24's moon has normal gravity and is made of plastic

**Canon.** Wikidot's "The Moon" is a **1:1 plastic scale model** of the solar system. You can only stand on the Moon, whose surface is ~30 m of lead-based grey paint, and "observers experience standard gravity". Weather is a toxic lemon-scented mist and storms of giant dust. Entities are harmless giant **Moon Mites** and "Beauford", a vast humanoid outside the model. Landmarks are B.N.T.G. PlasticWorks mines, and the exit is the road to the main gate ([Wikidot L24](https://backrooms-wiki.wikidot.com/level-24)). Fandom's 24 is the unrelated "Extraterrestre" ([Fandom L24](https://backrooms.fandom.com/wiki/Level_24)).

**Game vs canon.** **Low gravity contradicts Wikidot outright.** Hounds contradict both wikis. The lander is invented.

**Fix (follow Wikidot).** Restore normal gravity, replace Hounds with harmless mites, swap the lander for mine gantries, and make the exit a gate at the end of the road. A giant silhouette in the sky adds Beauford cheaply.

### Level 33 needs to be endless again

**Canon.** Wikidot's "The Infinite Mall" (outdated) is an empty mall of real-world chain stores that decays with distance in a "Corrosion State": mould at 50 miles, water and grass at 100, then flooding, fire and void walls. Entities are rare Hounds, Dullers, Death Rats and Skin-Stealers, with Smilers appearing in corroded zones. Fandom's "Dead Mall" is "reminiscent of a neon mall from the 1980s", spread "across thousands of miles", with escalators and night-sky windows ([Wikidot L33](https://backrooms-wiki.wikidot.com/level-33); [Fandom L33](https://backrooms.fandom.com/wiki/Level_33)).

**Game vs canon.** The 1989 neon look follows Fandom. **Walling the mall into six by six blocks contradicts both wikis.** The Hamilton City Centre model, glass barrel vaults and terrazzo appear on neither. Skin Stealers and the Smiler fit Wikidot, but Partygoers fit neither.

**Fix (follow Wikidot, keeping Fandom's neon as acknowledged flavour).** Remove Partygoers, restore unbounded generation, and add distance-based decay that switches Smilers on in corroded areas.

### Level 36 is accurate apart from Bacteria

**Canon.** Fandom's "Desolate Terminal" is an endless terminal with marble floors partly carpeted, flickering fluorescents in steel tiles, queue barriers and check-in desks, and windows onto a runway and foggy grass hills. Smilers, Hounds and Deathmoths are uncommon, in dark corners and vents. An overflowing restroom sink leads to Level 37. Wikidot's "Timeless Airport" has no hostile entities, frozen clocks, and gate doors into the Airplane sublevel ([Fandom L36](https://backrooms.fandom.com/wiki/Level_36); [Wikidot L36](https://backrooms-wiki.wikidot.com/level-36)).

**Game vs canon.** Polished floors, gate seating and window walls fit. A floodlit night apron is unspecified on both wikis but contradicts neither. Smilers and a Hound fit Fandom; Bacteria does not.

**Fix (follow Fandom).** Remove Bacteria, and make the exit to 37 a flooded restroom sink area.

### Level 37 has the right safety but the wrong furniture

**Canon.** Both wikis call it "Sublimity" (the Poolrooms) in near-identical text: interconnected rooms *submerged* in lukewarm, rippling blue-green water, with pristine white tile, rooms "much too large to properly serve the function of a pool", excess pillars, no ledges, stairs that descend into deep pits and unlit corners. It is "Devoid of Entities" ([Wikidot L37](https://backrooms-wiki.wikidot.com/level-37); [Fandom L37](https://backrooms.fandom.com/wiki/Level_37)).

**Game vs canon.** The empty roster is correct. **Slides, palms, loungers and spiral stairs are invented** and undercut the "no identifiable purpose" premise. Dry rooms holding separate pools differ from canon, where the whole complex is flooded.

**Fix (follow Wikidot).** Strip the leisure props, flood the floors, and add stairs into deep water, pillar forests and dark corners.

## Levels 51 to 290: Wikidot settings, with 52 and 188 off course

### Level 51 is an underground city, lit only by fire

**Canon.** Wikidot's "The Forgotten City" (being rewritten) is an ancient city of The Lost "suspended within an underground cavern", where "all forms of technology cease functioning". An outer shifting **marble labyrinth** with faded gold zig-zags, candles, grapevines and ooze-dripping ceiling holes surrounds sand-buried ruins and a single lopsided, weed-choked central temple with waterfalls. Entities are Deathmoths, Death Rats and Crawlers, which avoid the temple. Exits are ceiling holes (to 10 or 20) and the throne-room doors ([Wikidot L51](https://backrooms-wiki.wikidot.com/level-51)).

**Game vs canon.** The open city blocks under a night sky, plural stepped temples and plazas are not canon. Fire braziers are invented but plausible, since only fire can work there. Hounds and Smilers are not listed.

**Fix (follow Wikidot).** Roof it as a cavern and ring it with a marble maze. Use one central temple with waterfalls, candles plus braziers, and a flashlight that does not work here. Swap the roster; the existing set has none of Deathmoths, Death Rats or Crawlers, so remove entities or add one.

### Level 52 rests on a retired page

**Canon.** Current Wikidot 52 is "DESTINATION REACHED", a lightless limestone cave with cave paintings ([Wikidot L52](https://backrooms-wiki.wikidot.com/level-52)). Current Fandom 52 is "The Greenfield Campus": white concrete buildings with locker-lined halls on green plains, minimal hazards, and stray doors to Level 53 or Level Fun ([Fandom L52](https://backrooms.fandom.com/wiki/Level_52)). The game's "School Halls" survives only on mirrors. They describe a 100-mile high-school corridor with lockers, corner cameras and classrooms holding snacks and Almond Water, where voices start around mile 30 and the lights die around mile 50. The residents are teachers, students and **The Principal**, who drags rule-breakers to his office. The canonical entrance is a high-school building on Level 11, and the exit is in the main office ([complete-backrooms "School Halls"](https://complete-backrooms.fandom.com/wiki/School_Halls); [Backrooms Revisited L52](https://backrooms-revisited.fandom.com/wiki/Level_52)).

**Game vs canon.** Lockers and fountains overlap both the legacy page and Greenfield. Checkered floors, chalkboards, desks and the canteen appear in none of the texts retrieved. Facelings have only snippet-level support, and Smiler and Bacteria have none.

**Fix (follow legacy "School Halls" and label it as legacy).** Replace the roster with a Principal-style enforcer who sends caught players to an office rather than killing them. Add corner cameras, distance-based lighting zones and a main-office exit. If current canon matters more, rename to "Greenfield Campus" and follow Fandom, which also makes the game's 51→52 hop canon.

### Level 70 should be a frozen city, not a small town

**Canon.** Wikidot's "Froidetown" is a snowy planetoid of about 49,520 km² covered by a modern North American city "similar to that of Toronto or Winnipeg", mostly downtown with rarer, warm suburbs and yard igloos. Temperatures run −15 to −45 °C. Features include Almond Water pipes, sentient cars that crash and explode, the frozen Burns River, and Level 4-like office basements. Sheltering indoors is the core survival rule. Hounds are most common in houses, and Skin Stealers stay mostly indoors; white-furred Death Rats are the top outdoor predator. White doors engraved "70" are the main exits ([Wikidot L70](https://backrooms-wiki.wikidot.com/level-70)). Fandom's 70 is the unrelated "Gamma Garden" ([Fandom L70](https://backrooms.fandom.com/wiki/Level_70)).

**Game vs canon.** Houses, towers, igloos, cold and the Hound and Skin Stealer roster all fit. "Small town" undersells a planet-sized city.

**Fix (follow Wikidot).** Push the downtown density, add the frozen river and crashed cars, and make the exits white doors engraved "70".

### Level 94 matches canon closely

**Canon.** Wikidot's "Motion" is a 1930s stop-motion world: a town of tiny houses round an Almond Water fountain, siren poles playing cartoon music that stops at nightfall, 1930s cars and milk vans, separate infinite hills, and the floating Castle of Transparent Mountain with Robo-Men and the Animated King. It is safe by day. At night come the Animations, which attack anything that does not look animated, plus Smilers, Skin-Stealers, Hounds and stop-motion Death Rats. Exits are the King's trial and some houses leading to 7, 9 and 53 ([Wikidot L94](https://backrooms-wiki.wikidot.com/level-94)).

**Game vs canon.** The look, day safety and night roster all match. The wiki keeps the town and the hills apart, although its own renders show houses on hills.

**Fix (follow Wikidot).** Add siren-pole music that cuts off at dusk as the night warning, the fountain, and the floating castle as a landmark.

### Level 188 is built as Fandom's hotel under Wikidot's name

**Canon.** Wikidot's "The Courtyard of Windows" is an irregular **indoor** white concrete atrium about 45 m across, with 100–200 evenly spaced windows. A paved pentagonal path with four inroads leads to a hollow pale-birch circle, set in **moss**, not grass. Dangerous loose objects such as a gramophone and an alarm clock appear, and mahogany doors lead to clinical white corridors whose doors are mostly locked. It is "the best known example of a window entity infestation", with pink-dress Facelings and Skin-Stealers in the corridors. **The only exits are windows**: the one you came through, or vacant ones to Level 1.5. Fandom's "The Windows" is hotel-like, with enterable rooms, and is being rewritten because it "just feels like a hotel" ([Wikidot L188](https://backrooms-wiki.wikidot.com/level-188); [Fandom L188](https://backrooms.fandom.com/wiki/Level_188)).

**Game vs canon.** The hotel ring and enterable rooms follow Fandom. The grass courtyard and **fountain** are invented. "Exits in outer rooms" contradicts both wikis. Bacteria and the Smiler are invented, and window entities, the level's defining threat, are missing.

**Fix (follow Wikidot).** Swap grass for moss and the fountain for the birch circle. Make some windows hostile (watchers that trigger on approach) and the exit a vacant window. Use Skin Stealers and Facelings in white corridors, and lock most doors.

### Level 290 is a safe cinema that the game filled with monsters

**Canon.** Wikidot's "Multiplex" (outdated) is "an infinite movie theater" in mixed architectural styles, with halls that stop abruptly, neighbouring doors that lead far apart, always-working projectors and concession counters, popcorn on the floors, and altered films that never end. It is Survival Difficulty 0 with **no entities**; the only resident is a helpful wanderer, Gregory McKinnon. Red doors lead to Level 74, and booth doors to Level 142 ([Wikidot L290](https://backrooms-wiki.wikidot.com/level-290)). Fandom's 290 is an unrelated tropical beach ([Fandom L290](https://backrooms.fandom.com/wiki/Level_290)).

**Game vs canon.** The corridors, auditoriums with lit screens and concession lobbies match. Partygoers, a Skin Stealer and Smilers contradict "no entities".

**Fix (follow Wikidot).** Remove the entities or label them as game additions. Make the threat come from rules instead, such as the lit screens and abruptly ending halls. Add a friendly NPC, and make the exit a red door.

## Special levels: THE END's victory and TSG's last three layers are invented

### Level Fun follows Wikidot's ship interior

**Canon.** Wikidot's Level Fun URL now serves Level 26, "The SS Fun =)", a no-clipping cruise ship whose decks host "a perpetual demonic frat party". Its lower decks are endless corridors of party rooms, one cloned 38 times along a hallway, joined by elevators. Partygoers are "the dominant lifeform", with Carnivorous Balloons in dark corners. Touching party paraphernalia anywhere can bring you here, and a reversed, out-of-focus party poster leads out ([Wikidot Level 26](https://backrooms-wiki.wikidot.com/level-26)). Fandom's Level Fun is a bounce-house warehouse, Play Rooms and Party Rooms with multicoloured vinyl tiles, confetti piles and a "soft, yellow glow", where the threat is Sanguine Festivus husks ([Fandom Level Fun](https://backrooms.fandom.com/wiki/Level_Fun); [Fandom Party Rooms](https://backrooms.fandom.com/wiki/Level_Fun/The_Party_Rooms)).

**Game vs canon.** Party-room corridors and Partygoers match Wikidot. The pink lighting contradicts Fandom's yellow but is merely unspecified on Wikidot. The confetti carpet is invented on both wikis, since Fandom has confetti piled on vinyl tile.

**Fix (follow Wikidot).** Keep the Partygoers, add a reversed blurry poster as the exit and balloons that bite. Repeated identical rooms along a hall would show the "cloned room" effect.

### Level ! follows Fandom, so Bacteria is its only error

**Canon.** Fandom's Level ! ("Run for your life!") is a red-lit hospital room with a chained door, opening onto a **10 km hospital hallway** lit only by randomly placed red exit signs. Obstacles slide around, an alarm sounds constantly, and indestructible metal side doors are traps. Bends mark fake exits, and a rare blue Safe Zone appears. The chasers include Deathmoths, Smilers, Partygoers, Skin-Stealers and Hounds, and groups are split into solo instances ([Fandom Level !](https://backrooms.fandom.com/wiki/Level_!)). Wikidot's "A Long Forgotten Exclamation..." is the same hallway long abandoned, with dust and bones ([Wikidot](https://backrooms-wiki.wikidot.com/long-forgotten-exclamation)).

**Game vs canon.** The long red corridor and the Partygoer, Hound and Smiler chase match Fandom. Bacteria does not.

**Fix (follow Fandom).** Remove Bacteria. Add the hospital start room, the alarm, uneven light, fake exits at bends and an occasional blue safe room.

### TH3 SH4DY GR3Y: the first five layers are canon, the last three mostly invented

TH3 SH4DY GR3Y exists only on Wikidot. Fandom deleted it in 2024 at the author's request ([Fandom deletion log](https://backrooms.fandom.com/api.php?action=query&list=logevents&letitle=TH3_SH4DY_GR3Y&format=json)). It is a cluster of eight greyscale layers with no confirmed escape, and the game's greyscale treatment and layer order match it ([Wikidot TSG](https://backrooms-wiki.wikidot.com/th3-sh4dy-gr3y)). Each layer follows the same page.

**0Zero** is a dense, Amazon-like jungle with trees clipped into each other. You spawn in a weathered shack with a 12-hour clock, and day flips instantly to pitch-black night when the clock hits 12. At night flashlights die, almond-water lakes turn to "liquid pain", and undocumented night-vision hunters kill within minutes. The exit is digging a 10 m hole. The game's grey jungle and empty days fit; Bacteria and Hounds are stand-ins for the undocumented hunters. **Fix:** add the shack and clock flip, kill the flashlight at night, and present the night spawns as one unnamed hunter type.

**1One** is an extensive mansion with a massive lobby and warbled zones that spread distortion if stared at. **The Landlord** is a faceless walking shadow in a suit and fedora, carrying a briefcase. He locks doors, shouts "trespassing" and cannot be killed. Random doors open into a white void that leads to 2Two. The game matches; **fix:** use a white-void door as the exit.

**2Two** is a thick snowy forest at 38 °C (100 °F), where the snow does not melt or feel cold. The damage is heatstroke, sunburn and sun poisoning, and falling snow and avalanches are hazards. The level "lacks any large, open areas". Docile fallen angels push you through the ground to 3Three when asked. The game's 38 °C and Fallen Angels match, but **"running hurts you" is invented** and the open "snowfield" contradicts "dense forest". **Fix:** fill it with trees, use heat exposure over time as the damage, and make asking an angel the exit.

**3Three** is an infinite toxic sea of distilled water, mercury and gasoline, full of floating clocks. Hostile human islanders fight "watch wars" alongside armed M.E.G. An analog clock sends you back to 2Two or on to 4Four, a digital clock sends you to a void, and watches and grandfather clocks have their own effects. The game's sea and analog-clock exit fit, but Skin Stealers as islanders are not canon. **Fix:** let the analog clock sometimes return players to 2Two, and present the islanders as hostile humans.

**4Four** is a baroque version of Level 11 along an infinite river you arrive by falling into. Its locked towers stand upside down, float or clip into each other, under a dark overcast sky with extreme weather. Smilers and Skin-Stealers live in the buildings, mugger Facelings fill the streets, and skyscraper-tall Mangled are "extremely common". The game's broken city with floating buildings, a river, Facelings, Mangled and a Smiler matches; **fix:** start players in the river and add Skin Stealers indoors.

**L0ST H0P3** has only "wobbly" terrain and walls (still solid). "Dark maze" is invented beyond that word, and Smilers and Bacteria have no basis. **Fix:** keep the wobble shader and remove the entities.

**2 F4R** has no physical description at all, only "TURN B4CK. 1T'5 T00 L4T3", and its image is a single warm light in blackness. The red-lit halls, Bacteria and Hounds are invented. **Fix:** a black void with one distant warm light and no entities.

**TH3 3ND** reads only "W3LC0M3 T0 TH3 3ND / I am one with the void…", and its image is a colour photo of fire. **"Doors that all lead to THE END" is invented**, and it has no relation to Fandom's The End. The empty roster is correct. **Fix:** a void with a single colour fire as the only non-grey element, and frame the onward link to THE END as the game's own invention.

### THE END is a trap, not a victory

**Canon.** THE END exists only on Fandom, as "a presumably infinite library" of open areas and wide corridors. Shelves are nearly empty and furniture merges into walls. Lights flicker, vintage computers flash the level's name, and the space is almost silent. Its photos are of an emptied Borders bookstore, and it is "Devoid of All Life". Exits are noclipping during "distortions" or "an exit door that leads to a random level". Every older version framed it as "a 'trap level', meant to mislead Wanderers into thinking they have escaped the Backrooms" ([Fandom The End](https://backrooms.fandom.com/wiki/The_End); [oldid 341907](https://backrooms.fandom.com/wiki/The_End?oldid=341907)). Wikidot has no such level ([Wikidot Unnumbered Levels](https://backrooms-wiki.wikidot.com/unnumbered-levels)).

**Game vs canon.** The carpet, empty wooden shelves, yellow pillars, light grid, "THE END" sign and empty roster all match. **A winning exit out of the Backrooms contradicts every Fandom version.**

**Fix (follow Fandom).** Keep the visuals and add flickering CRTs and occasional distortions into Level 0. Reframe the win as the trap: `world.cpp` already points THE END's `next` at Level 0, so the canon twist ("you thought you escaped") costs only end-screen text.

## Checked reference images

Every URL below returned HTTP 200 with image data on 2026-12-01, according to the research notes. Wikidot files list their licences on each page (CC BY-SA, CC0 or public domain). Fandom images are fan uploads with mixed or unknown rights and are served as WebP whatever the extension. Use them as reference, not as shipped textures.

| Level | Image URL | What it shows (wiki) |
|---|---|---|
| 0 | https://backrooms-wiki.wdfiles.com/local--files/level-0/OGLevel0.jpg | The original Level 0 photo, CC0 (WD) |
| 0 | https://backrooms-wiki.wdfiles.com/local--files/level-0/3 | Pillar variant render (WD) |
| 0 | https://static.wikia.nocookie.net/backrooms/images/0/05/Thebackrooms.jpg/revision/latest | Same original photo (FD) |
| 1 | https://backrooms-wiki.wdfiles.com/local--files/level-1/artistlivesinme.jpg | Concrete lot with puddles (WD) |
| 1 | https://praetor.wdfiles.com/local--files/level-1/flickering | A Flickering blackout (WD) |
| 1 | https://static.wikia.nocookie.net/backrooms/images/d/dc/Level_1.jpg/revision/latest | Classic parking-garage image (FD) |
| 2 | https://backrooms-wiki.wdfiles.com/local--files/level-2/2first.jpg | Lead tunnel image, 4.2 MB (WD) |
| 2 | https://backrooms-wiki.wdfiles.com/local--files/level-2/2fluorescent.jpg | Fluorescent lighting (WD) |
| 2 | https://static.wikia.nocookie.net/backrooms/images/0/0e/Spoopy_level2.png/revision/latest | Pipe tunnel (FD) |
| 3 | https://natedagreat563.wdfiles.com/local--files/storage-unit-4/Level3FirstPhoto | First M.E.G. photo (WD) |
| 3 | https://natedagreat563.wdfiles.com/local--files/storage-unit-4/Level3Thin | 5 ft × 14 in hallway (WD) |
| 3 | https://static.wikia.nocookie.net/backrooms/images/f/ff/Level_3_new.jpg/revision/latest | Machinery halls (FD) |
| 4 | https://backrooms-wiki.wdfiles.com/local--files/level-4/Level-4-new | Office windows, CC BY 2.0 (WD) |
| 4 | https://static.wikia.nocookie.net/backrooms/images/2/22/Level4Workrooms1.png/revision/latest | Workroom lined with desks (FD) |
| 5 | https://backrooms-wiki.wdfiles.com/local--files/level-5/Level-5-1-cc.png | Main Hall (WD) |
| 5 | https://backrooms-wiki.wdfiles.com/local--files/level-5/Level-5-2-cc.jpg | Boiler Room (WD) |
| 5 | https://static.wikia.nocookie.net/backrooms/images/9/90/Level-5-Ballroom.webp/revision/latest | Ballroom (FD) |
| 6 | https://backrooms-wiki.wdfiles.com/local--files/level-6/level6map.jpg | Hand-drawn map, the only WD image |
| 6 | https://static.wikia.nocookie.net/backrooms/images/8/84/Level_6_Deviantart.png/revision/latest | Brightened dark photo (FD) |
| 7 | https://backrooms-wiki.wdfiles.com/local--files/level-7/level-7-cc.jpg | Flooded entrance room, CC BY 2.0 (WD) |
| 7 | https://static.wikia.nocookie.net/backrooms/images/c/cc/Level_7_drone_shot.jpg/revision/latest?cb=20250415022447 | Open ocean (FD) |
| 8 | https://backrooms-wiki.wdfiles.com/local--files/level-8/Phreatic_tube.jpg | Phreatic tube passage (WD) |
| 8 | https://backrooms-wiki.wdfiles.com/local--files/level-8/Waitomo_Cave.jpg | Glow-cave, edited (WD) |
| 8 | https://static.wikia.nocookie.net/backrooms/images/5/5b/Level_8_Burrows.jpg/revision/latest?cb=20241007035619 | The Burrows (FD) |
| 9 | https://backrooms-wiki.wdfiles.com/local--files/level-9/Level-9-1-cc.jpg | Empty night road (WD) |
| 9 | https://backrooms-wiki.wdfiles.com/local--files/level-9/Level-9-2-cc.jpg | House in fog (WD) |
| 9 | https://static.wikia.nocookie.net/backrooms/images/b/ba/Level9-1.png/revision/latest?cb=20260314024355 | Darkened Suburbs (FD) |
| 10 | https://backrooms-wiki.wdfiles.com/local--files/level-10/Level%2010%20-%20Farm%20Barn.jpg | Red-brick gabled barn, overcast (WD) |
| 10 | https://static.wikia.nocookie.net/backrooms/images/3/36/254716999_c5ac005ec2_b_cleanup.jpg/revision/latest?cb=20221226031333 | Main field image (FD) |
| 11 | https://backrooms-wiki.wdfiles.com/local--files/level-11/11iconic.jpg | Empty downtown boulevard, CC BY-SA 3.0 (WD) |
| 11 | https://backrooms-wiki.wdfiles.com/local--files/level-11/11transition.jpg | Empty Detroit from the People Mover (WD) |
| 11 | https://static.wikia.nocookie.net/backrooms/images/1/19/The_City_1.png/revision/latest?cb=20230202022132 | Concrete Jungle (FD) |
| 13 | https://backrooms-wiki.wdfiles.com/local--files/level-13/13vertical.jpg | Apartment hallway (WD) |
| 13 | https://backrooms-wiki.wdfiles.com/local--files/level-13/13room.jpg | Empty living room (WD) |
| 19 | https://backrooms-wiki.wdfiles.com/local--files/level-19/level19original.jpg | Pink attic insulation (WD) |
| 19 | https://backrooms-wiki.wdfiles.com/local--files/level-19/coolimage.jpg | Attic renovation detail (WD) |
| 20 | https://static.wikia.nocookie.net/backrooms/images/d/d7/Level_20_New1.png/revision/latest?cb=20230106223958 | Empty warehouse, yellow columns, red trusses (FD) |
| 20 | https://static.wikia.nocookie.net/backrooms/images/9/95/Upscaled_Level20.png/revision/latest?cb=20220829154514 | Aisle between pallet stacks (FD) |
| 21 | https://backrooms-wiki.wdfiles.com/local--files/level-21/level-21-cc.jpg | Door-lined corridor, used on both wikis, CC BY 2.0 |
| 21 | https://static.wikia.nocookie.net/backrooms/images/6/62/The_Center_of_Level_21.jpg/revision/latest?cb=20230109201740 | The Lobby Room hub (FD) |
| 22 | https://backrooms-wiki.wdfiles.com/local--files/level-22/original22.jpg | Intact deck "upon its first discovery" (WD) |
| 22 | https://backrooms-wiki.wdfiles.com/local--files/level-22/new22.jpg | Post-abandonment ruin (WD) |
| 24 | https://backrooms-wiki.wdfiles.com/local--resized-images/level-24/moon1/medium.jpg | Grey regolith (WD; full-size file 404s) |
| 33 | https://backrooms-wiki.wdfiles.com/local--files/level-33/level33good.jpg | Clean mall state (WD) |
| 33 | https://backrooms-wiki.wdfiles.com/local--files/level-33/level33bad.jpg | Corrosion State (WD) |
| 33 | https://static.wikia.nocookie.net/backrooms/images/9/95/Level-20.jpg/revision/latest?cb=20221112114954 | Dead Mall lead image despite filename (FD) |
| 36 | https://backrooms-wiki.wdfiles.com/local--files/level-36/banner | Wide empty terminal, CC0 (WD) |
| 36 | https://backrooms-wiki.wdfiles.com/local--resized-images/level-36/terminal/medium.jpg | Gate seating, clerestory windows (WD) |
| 36 | https://static.wikia.nocookie.net/backrooms/images/d/d3/DesolateTerminal.jpg/revision/latest?cb=20230718175305 | Terminal panorama (FD) |
| 37 | https://backrooms-wiki.wdfiles.com/local--files/level-37/Poolrooms-1.jpg | White tile, green water, CC BY-SA 4.0 (WD) |
| 37 | https://backrooms-wiki.wdfiles.com/local--files/level-37/Poolrooms-3.jpg | Poolrooms (WD) |
| 51 | https://backrooms-wiki.wdfiles.com/local--files/level-51/Pots.jpg | Ancient pottery, the only image (WD) |
| 52 | https://static.wikia.nocookie.net/backrooms/images/0/05/Greenfielduniversityhallway.webp/revision/latest?cb=20231215185141 | Greenfield campus corridor (FD) |
| 52 | https://backrooms-wiki.wdfiles.com/local--files/level-52/fifty-two.jpg | Near-black cave, current WD 52 |
| 70 | https://backrooms-wiki.wdfiles.com/local--files/level-70/Winterpeg1.jpg | Snow-buried suburb (WD) |
| 70 | https://backrooms-wiki.wdfiles.com/local--files/level-70/Home1.jpg | Dusk winter arterial road (WD) |
| 94 | https://backrooms-wiki.wdfiles.com/local--files/level-94/94%20CC%201.jpg | Cartoon houses on striped hills (WD) |
| 94 | https://backrooms-wiki.wdfiles.com/local--files/level-94/94%20CC%203.jpg | Floating castle (WD) |
| 188 | https://backrooms-wiki.wdfiles.com/local--files/level-188/courtyardOriginal.jpg | Atrium: window grid, moss, round centre (WD) |
| 188 | https://backrooms-wiki.wdfiles.com/local--files/level-188/Corridor.jpg | Clinical white corridor (WD) |
| 290 | https://backrooms-wiki.wdfiles.com/local--files/level-290/multiplex.jpeg | Red-carpet corridor, EXIT HERE sign, CC0 (WD) |
| Fun | https://backrooms-wiki.wdfiles.com/local--files/level-26/BirthdayPartyRoom.jpg | Party room (WD) |
| Fun | https://static.wikia.nocookie.net/backrooms/images/a/a9/PartyRooms1.png/revision/latest?cb=20241106211430 | Checker vinyl, balloons (FD) |
| ! | https://static.wikia.nocookie.net/backrooms/images/c/c0/Level%21halfwayI.png/revision/latest?cb=20250215063002 | Red exit-sign hallway (FD) |
| ! | https://static.wikia.nocookie.net/backrooms/images/c/c1/HospitalRoom%21I.png/revision/latest?cb=20250214100439 | Red hospital start room (FD) |
| ! | https://static.wikia.nocookie.net/backrooms/images/e/e2/SafezoneinI.png/revision/latest?cb=20250227144926 | Blue Safe Zone (FD) |
| TSG 0Zero | https://backrooms-wiki.wdfiles.com/local--files/th3-sh4dy-gr3y/New0Zero | Woodland with ruined shed (WD) |
| TSG 1One | https://backrooms-wiki.wdfiles.com/local--files/th3-sh4dy-gr3y/New1One | Distorted mansion lobby (WD) |
| TSG 2Two | https://backrooms-wiki.wdfiles.com/local--files/th3-sh4dy-gr3y/New2Two | Snowy forest (WD) |
| TSG 3Three | https://backrooms-wiki.wdfiles.com/local--files/th3-sh4dy-gr3y/New3Three | Dark oily sea, boats (WD) |
| TSG 4Four | https://backrooms-wiki.wdfiles.com/local--files/th3-sh4dy-gr3y/New4Four | Skyline over a river (WD) |
| TSG L0ST H0P3 | https://backrooms-wiki.wdfiles.com/local--files/th3-sh4dy-gr3y/NewL0STH0P3 | Dark warped cave-like shape (WD) |
| TSG 2 F4R | https://backrooms-wiki.wdfiles.com/local--files/th3-sh4dy-gr3y/New2F4R | One warm light in blackness (WD) |
| TSG TH3 3ND | https://backrooms-wiki.wdfiles.com/local--files/th3-sh4dy-gr3y/1C4RU5 | Colour photo of fire (WD) |
| THE END | https://static.wikia.nocookie.net/backrooms/images/2/2f/5e9dlekogg331.jpg/revision/latest?cb=20190620005500 | "THE END" sign, CRT desk, empty shelves (FD) |
| THE END | https://static.wikia.nocookie.net/backrooms/images/a/a4/Borders-the-end-is-near.jpg/revision/latest?cb=20210329142123 | "THE END is NEAR", wide view (FD) |

Level 52's legacy "School Halls" pages yielded no checkable images. The Commons school-hallway URLs suggested in earlier work were derived from filenames and never opened, so they are left out here. No Commons original could be verified for any level because the API rate-limited requests (HTTP 429).

## Conclusion

The pattern says more about method than about any single level: the team built rooms from reference photos, which is why the settings land, and filled the entity tables from a fixed set of nine hostile types, which is why the residents do not. Canon routinely makes the environment the threat. Falling shelves, an attic light that lures you, apartment lethargy, a hallway that kills your flashlight and hostile windows are each documented hazards that can replace a misplaced Smiler and make the level more distinctive. A small set of environmental hazard systems (light failure, collapse, a lure, a sanity drain) would let roughly a third of the game's levels match canon without new monster models.

Because pages behind at least ten of these levels are mid-rewrite, outdated, slated for deletion or already deleted, "accurate" has a shelf life. Fandom 20 and 188 could look completely different by mid-2027, and Fandom 22 already does. The durable approach is to store the wiki, page URL and access date with each level's data and treat this audit as a snapshot to re-run, not a permanent ruling. Where the two wikis disagree, the game is safest on Wikidot, whose pages are the reference for 29 of the 38 levels (30 counting Level 37, where both wikis agree).
