# Backlog

What's next for Under Rubble, in order. This is the only task list for this game. The reasons and the long-term design are in Dave's notes, `../plan-under-rubble.md`. Read that first. How to build and run is in the [README](README.md).

## Paused, 24 December 2026

Dave isn't sure this is worth carrying on with. **Start nothing below until he has decided.** The worry is that it's become an architecture project, and nobody knows yet if there's a game in it.

**To decide:** the game first, or 100,000 miners first? Dave wants at least 100,000 for v1. Claude's suggestion, not agreed to: the game first, with about 30 miners who cut wood, make ladders, go after ore by themselves and dig somewhere to sleep. Dave watches it for 20 minutes. If it's no fun, change the idea or stop. Only if it is, try 100,000, as one experiment with a pass mark set beforehand.

**What was measured,** with `lab bench` and the WebAssembly build in Node, not in the page:

- 200 miners take about 0.1 ms a tick, and 1,000 about 0.5, of the 50 ms there are.
- 100,000 took about 50 ms on average over the first 200 ticks, and 1.7 seconds for the first, when they all arrive. That was too short for trips home, so longer runs may be worse.
- Ticks stay nearly flat as a world ages: 0.006 to 0.007 ms over 2 hours, with 20 miners.
- The page gets slower with age. It hashes every changed chunk once a second (`regularHash` in `src/core-worker.ts`), which over those 2 hours went from 0.03 to 0.16 ms a tick. Drawing wasn't measured.

**What's wrong with the design:** there's no system for scale. Each miner searches for their own way, at once, and each tick loops over everyone. So every new thing they can do costs that much times the crowd, and gets tuned by hand. If it's taken up again, these are the ideas. None has been tried:

- Nothing that runs regularly may cost more because the world is bigger or older, with a test for it.
- A schedule of events, so that a tick touches only those with something due.
- One map of the ways, kept up to date as tiles change, that everyone follows. Finding the shortest between junctions is a matrix problem.
- Thinking as requests, with a fixed amount of work done each tick, counted in tiles and not in time.
- Jobs that belong to a place, and crews worked out as a whole, by rates.
- Threads and the GPU after that, as they only make the same work faster.

## What to do now

The work goes in three stages, one after the other:

1. **Finish the tracks.** Tracks A, B and C each have a short list that ends. Nothing is added to them.
2. **Core structure and cleanup.** One session at a time, with no tracks, as everything here touches the same files.
3. **The game.** Making things, pickaxes, rooms and sleep. Dave splits it into new tracks when stage 2 is done.

**Always read this file from `dev`,** with `git fetch` and then `git show origin/dev:backlog.md`. The copy in your branch may be old.

**Given a track, such as "track a":**

1. Work in its own worktree, `../under-rubble-<letter>`. If the session is in another one, say so and stop.
2. If there are changes that aren't committed, ask before touching them. Then look for the track's open PRs, with `gh pr list`. An item with an open PR is done, though it's on the list here until that's merged. Don't do it again.
3. If nothing else is left on its list, or it says it's complete, do no other work. If everything in the worktree is committed and merged, tell Dave: **"Track <letter> is complete. Close this one down."** If a PR is still open, say which one to merge first.
4. Otherwise do the top item that's left. Start a new branch from `origin/dev`, or from the open PR's branch if the item builds on it. Run `npm install` if `package-lock.json` changed.
5. Finish it as below. If it was the last on the list, tell Dave: **"This is track <letter>'s last PR. Once it's merged, close this one down, it's complete."**

**Given no track:** if track A or B still has items, ask Dave which. Otherwise do the top item of stage 2, in `../under-rubble`, on a new branch from `origin/dev`. When stage 2 is empty, tell Dave: **"Stage 2 is complete. It's time to plan the game."** Don't start stage 3 until Dave has.

**To finish an item:** run every check, delete the item here in the same PR, merge `origin/dev` in, and open a PR into `dev`. Merging is Dave's.

- An item is about one PR. If it's too big, break it into smaller ones here, and do the first.
- In stage 1, only track A changes the rules, and so the hashes in `core/test/replays.txt`. If track B needs to, stop and tell Dave.
- Put anything found along the way in Small things, and never on a track's list. Dave decides the order, and anything under "To decide".
- If this file conflicts in a merge, take the one from `origin/dev` and make only your own item's change to it again.

## Where it is

- The C++ tooling is done: `core/` builds natively and to WebAssembly, and replays give the same hashes on arm64, x86 and in WebAssembly.
- The land is made in chunks from the seed, endless to both sides, with a floor. Digging and building change it. It ticks 20 times a second, with miners in it who walk, dig, unload and place what they carry by order, and dig towards what's buried by looking a little way ahead at a time, 12 tiles for now, though each miner has their own `sight` (`core/src/tunnel.cpp`). They give up when they stop getting closer. To walk or unload with no open way they make one the same way. Each step of a way says how it's made, and nothing works that out from where it goes (`How` in `core/src/paths.hpp`). What can be stood on and walked through is `stands` and `blocked`, there too. As well as digging steps, they place what they carry, under themselves to rise or turn around, or ahead to cross a drop. They rise only where steps cost more, as it fills in the way behind them (`closing` in `core/src/tunnel.cpp`). That lifts everyone standing there. With ladders they go straight up instead, and leave them there, open for anyone.
- With a ladder on them, they mend a way that's there before they dig a new one: a second search, through what's open, that can also place ladders and a few tiles to cross gaps (`mend` in `core/src/tunnel.cpp`). They look for one when they set off, when something is wrong with the way they're on, and every 64 steps closer. Without ladders they don't, as it was tried and made nothing better. The gaps are mostly where a way crosses a cave or someone else's staircase. Filling one with tiles closes the way they came by, so by their third trip nearly everyone was cut off. Two staircases that cross can't both be climbed without a ladder.
- A ladder is a tile that can be stood on, climbed and walked through. Miners use any that are there. An order to dig one takes it down, and `clear` leaves it, as it may be the way out. They keep up to half a bag of ladders on a trip to make room, and leave them all in the chest when told to unload. Nobody can make them yet: `give` puts 10 of any material in a bag, from nowhere, for testing.
- The world has one main chest, where the first miner starts, with room for everything. Someone who comes to a tile they've no room for goes there first, then walks back and carries on. Any job can be put off like that for something needed first, to any depth, and giving up on what was needed gives up on the job too (`putOff` and `giveUpNeed` in `core/src/sim.hpp`). On the way there, what they've no room for is lost. If they can't get there, they give up on the tile too.
- Step 1, the core, is done. `/core.html` runs the simulation in a web worker, `src/core-worker.ts`, and shows any part of the world. It's sent only the chunks on screen, and only when they change (`src/watch.ts`), and looking never makes or keeps anything in the simulation. Each chunk lists who is in it (`core/src/presence.hpp`), so everyone on screen is drawn, with the chest. The panel beside it gives anyone any order, from buttons made from `ORDERS` in `src/core.ts` (`src/order-form.ts`), so a new kind shows up there by itself. It can pause, go on a tick at a time, and play faster, up to as fast as it goes, and draws the chosen miner's jobs and path (`src/plan.ts`, from `sim_plan`), and can follow them (`src/miner-panel.ts` is the panel about them). Their bag is drawn as its slots, and what's in the main chest by material (`src/slots.ts`, from `sim_carried` and `sim_chest`).
- The kinds of order, and what each takes, are defined in `core/src/orders.hpp`. A new one goes there, in `ORDERS` in `src/core.ts`, and in `Sim::obey`, and the tests or the compiler say so if one is missed. `place` and `give` are the only ones that take a material so far, and `clear` the only one that takes a size. `clear` digs out a rectangle, which can be a shaft, a level tunnel or a room, a row at a time from the top, so that there's always a floor to stand on (`Job` in `core/src/sim.hpp`). Where there's a cave under the last row, they place the floor that's missing (`holeUnder` and `aim` in `core/src/sim.cpp`). With nothing to place they come back for it at the end, and if they still have nothing, take tiles from the walls or a low roof. On a trip to the chest from the middle of a room they keep a few tiles for it. They build in what they've cleared only when there's no other way home, and then go over the room again.
- A world can be saved and carried on in either build, with `save` and `load` in `src/core.ts`. `/core.html` keeps one in the browser and carries on with it (`src/keeper.ts`), saved every 10 seconds and when the page is hidden or paused. It's saved in parts, so only the chunks that changed are written again. The game can use the same file. What's in each thing is listed once, in its `fields()`, for saving, loading and hashing (`core/src/fields.hpp`).
- `npm run report` says whether a change made miners better. It has the crowd in `src/busywork.ts` dig in WebAssembly, and gives their orders to `lab report`, which counts what they do from outside the simulation (`Watcher` in `core/lab/report.hpp`).
- A run in `/core.html` can be saved as a scenario, a JSON file of the seed and every order (`src/scenario.ts`, with its schema made from `ORDERS`), and played back there or in the lab, with `npm run scenario`, to the same hash. After a change to the rules an old one comes to a different hash, and says so. One with a kind of order that's gone is refused.
- The game itself is still the TypeScript prototype, in `prototype/` with its tests, and doesn't use the C++. `src/main.ts` is what puts it in the release. Its rules and tests are there to learn from. Build nothing more on it.

## Stage 1: finish the tracks

It's over when A and B are both empty and their PRs are merged.

### Track A: miners

Mostly `core/src`, its tests, and the replays.

**Complete.** Paths say how each step is made, and there are ladders.

### Track B: the panel

**Complete.** The bag is drawn as its slots, and the main chest by material. Editing the inventory and digging faster are in stage 2, as they change the rules.

### Track C: the game on the C++

**Complete.** `core.wasm` ships with the game, and a world is kept in the browser. What was left waits for the game to run on the C++, at the end of stage 2.

## Stage 2: core structure and cleanup

**First, go back to one folder,** if `git worktree list` shows any but `../under-rubble`. A track's session can't do this, as it's working in the folder that goes.

1. Ask Dave whether every track's session is closed.
2. In `../under-rubble`, run `git switch dev` and `git pull --ff-only`.
3. For each other worktree, check that nothing in it is uncommitted, and that its branch is in `origin/dev`, with `git merge-base --is-ancestor <branch> origin/dev`. If not, leave it and tell Dave what's in it.
4. Then run `git worktree remove <folder>` and `git branch -d <branch>`. Never force either.

Then the items, one at a time, in this order.

1. **Tools to try things with,** in `/core.html`. Each is an order, so that a run still plays back to the same hash. What an order or the world needs to keep for one goes in its `fields()`:
   - Edit the inventory: click a slot to change how many there are, add a material, or empty the bag.
   - Say how many to `give`. Now it's always 10, or what there's room for. The form in the page and the lab's orders both take the number.
   - Dig faster: divide how long every tile takes to dig, down to 1 tick, for the whole world.
   - Keep the scenario when a C++ change reloads the page, to watch the same run under the new rules.
2. **Draw `/core.html` with the prototype's art:** its tiles, light and digger (in `prototype/`: `looks.ts`, `textures.ts`, `light.ts`, `digger.ts` and `pose.ts`). Yellow squares make it hard to tell what's worth watching. Done when a crowd on screen looks like the prototype, and flat colors still show when zoomed far out.
3. **The game itself on the C++,** with that drawing, in place of the prototype. Then remove the prototype and its tests. Dave decides first what happens to worlds it saved. There has been no release, so dropping them may be fine. Break this into smaller items first.

Then stage 2 is complete.

## Stage 3: the game

Not to be started yet. Dave goes over these first, settles their order and numbers, and splits them into new tracks, each with a list that ends.

What it should come to: **wood is only at the surface, and the best ore is deep.** Wood makes ladders and pickaxes, which get them deeper, to ore for better pickaxes. Going deeper makes the way home longer, so they dig rooms down there to sleep and work in. Every material needs a use, as now the chest only fills up.

**Making and tools**

1. **Making things.** A short list of recipes, as data, and a `make` order. The first is 3 ladders from a piece of wood, as in the prototype. They make them wherever they are, from what they carry, with no workbench. A bag holds only tiles now, so it has to hold things that aren't. Done when someone told to cut a tree and make ladders can climb with them.
2. **Getting what a job needs.** Someone digging a shaft works out how many ladders it needs, and takes wood from the chest if there is any, or else cuts a tree. With none in reach they cut steps, so nobody is stuck for want of wood. Tools and torches would work the same way, so keep it general. Done when a miner told only to clear a deep shaft comes back up it on ladders they made, and one in a land with no trees still gets out.
3. **Pickaxes, each needed for the next.** Now anyone digs anything by hand. The prototype's chain is a start: bare hands dig earth and trees, a wooden one (4 wood) stone, coal and copper, a copper one (2 wood, 5 copper) iron, and an iron one (2 wood, 5 iron) granite, each faster than the last. A miner fetches or makes the one a job needs. Done when a few miners left with orders for deep ore work their way up to an iron one.
4. **More to find.** There's only coal, copper and iron, and coal has no use. Choose a few more, each at its own depth and each needed for something (see "To decide"). It changes the generator. Done when going deeper always gives a new reason to.

**Digging and places**

5. **Digging with a plan.** A crowd left digging makes a mesh, with no places in it. Have them share main shafts with ladders, dig level tunnels off them, and turn off for ore they see. It builds on mending ways, which needs ladders. Done when a picture from the lab shows shafts, tunnels and rooms, and not all alike.
6. **Rooms that are for something.** `clear` digs a rectangle, and then nothing knows it was a room. A room is a place, a size and what it's for, listed by its chunk, with things in it such as a bed or a second chest. Done when miners can be told to make one, and others find and use it.
7. **Sleep,** the first need. They tire, go to a bed in a room, and wake up. With no room near they sleep where they are, and worse. So a long way from home is a reason to dig a room. Done when a crowd that works deep makes itself somewhere to sleep.

**Living**

8. **Something to do with no orders.** Idle miners get curious: they notice ore nearby, dig it out, and take it to the chest when they're full. Try it first as a script of orders in place of `src/busywork.ts`, which needs no change to the rules. Done when a world left alone with a few miners is worth looking at, and the script is gone.
9. **Trees that grow back.** A stump that's left in the ground sprouts again after a long while, so trees stay where the land put them. The world has no end, so until then wood only gets further away. Do it sooner if wood runs short, once ladders and pickaxes use it. Settle who changed a tile that nobody touched first, under "To decide". Done when a crowd that has cut every tree near the chest finds wood there again later. Planting trees could be a job for a forester after that.
10. **Loose piles.** What someone digs with no room for it is left lying there, and not lost. Miners can also drop what they carry, by an order that takes a material, and later by their own choice, such as to make room for something better. They don't pick up again what they've just dropped. A pile is an object listed by its chunk, and not a layer of tiles: a place, and how many of what. It falls when what's under it is dug. Building where one lies mustn't leave anyone stuck, so it's pushed up or picked up. Done when nothing that's dug is lost, anyone can be told to drop something, and anyone with room who comes to a pile picks it up.

Roles and managers come after, as in the plan.

## How it's going

`npm run report` prints these again after a change, for the crowd that `src/busywork.ts` keeps digging, with pictures of what they made. These are from 24 December 2026. Replace them when a change makes a difference that's meant to last.

```
20 miners, 20 minutes of play            seed 1    seed 2    seed 3    seed 4       all
time on trips to the chest and back       63.9%     66.4%     66.7%     63.4%     65.1%
  going home                              44.7%     51.8%     51.9%     46.9%     48.8%
  coming back                             19.2%     14.6%     14.9%     16.6%     16.3%
time working                              34.4%     30.6%     31.1%     35.0%     32.7%
time with nothing to do                    1.7%      3.0%      2.2%      1.6%      2.1%

of the time going home, digging           67.7%     68.0%     65.9%     67.1%     67.1%
  moving                                  27.7%     25.2%     27.4%     27.6%     26.9%
  placing                                  4.4%      6.6%      6.5%      5.1%      5.7%

trips home                                  122       101       104       120       447
  by a way already open                    0.8%      1.0%      1.9%      0.0%      0.9%
  by mending one, 10 tiles or fewer        2.5%      2.0%      0.0%      0.0%      1.1%
  given up on                              0.0%      0.0%      0.0%      0.0%      0.0%
tiles dug on each                          59.7      87.9      81.5      71.4      74.3
tiles placed on each                       21.8      45.2      45.9      29.5      34.8

tiles dug                                 18463     18870     18916     19274     75523
  on the way home                         43.3%     53.3%     51.7%     46.3%     48.7%
  lost                                    29.2%     27.8%     27.1%     29.9%     28.5%
tiles in the chest                         8416      6640      6936      8114     30106

average tick, in ms                      0.0024    0.0027    0.0028    0.0025    0.0026
worst tick, in ms                          0.25      0.12      0.12      0.18      0.25
```

- **With ladders,** from `npm run report -- --ladders`, which gives everyone ten every 2 minutes, it's another game. It's what to expect once they can make them. All four seeds together, before and after they learned to mend:

  | | before | after |
  |---|---|---|
  | trips home by a way that was there, open or mended | 6% | 74% |
  | time on trips to the chest and back | 65% | 57% |
  | time working | 33% | 41% |
  | tiles dug on each trip home | 59 | 2.8 |
  | average tick, in ms | 0.0040 | 0.0046 |
  | worst tick, in ms | 0.61 | 1.56 |
  | average tick for 1,000 miners, given 30 each | 0.16 | 0.19 |

- **After an hour,** trips to the chest and back take 77% of the time with seed 1, from `npm run report -- --seeds 1 --minutes 60`.
- **A tick for 1,000 miners** is 0.12 ms on average, natively, which the report prints too, and 0.32 in WebAssembly. Just before #51, 10,000 took 2.2 ms on average in WebAssembly, and 29 at worst, not counting the first tick, when they all arrive.

## To decide

- Who makes the paths? Dave's idea: rather than everyone being good at finding their way, a few build tunnels, steps and bridges that the rest follow, as people do in the woods. Then a good route is something made, and worth making. Seeing only 12 tiles ahead leaves room for that. The few could be those who see further, as each has their own `sight`. Mending ways is done, and with ladders it's nearly enough for everyone to follow what's there. Still open: how others learn of a path they haven't seen, and what makes someone see further.
- How much can someone carry, and what raises it: bags, or something else? For now it's 8 slots of 10, set in `core/src/items.hpp`, which takes about a minute of digging to fill. Each inventory keeps its own number of slots, so that something can add to it.
- Why does someone go back? Decided so far: a full bag, which is done, then wood, which is only at the surface, and sleep. Food and sharing with others are still open.
- Which new materials are there, how deep, and what is each for? Coal could be for torches, as in the prototype, or for smelting ore. Needed for stage 3.
- What does being tired do: work slower, stop, or something else? And does a bed have to be made? Needed for sleep, in stage 3.
- With one chest, a deep miner spends most of their time walking. Is that the reason for a second chest, for someone whose job is hauling, or for carts? Ways are mended now, for those with ladders, and trips still take 57% of their time.
- How should the land feel to explore? The caves are small pockets, as in the prototype, all the way down. Bigger caverns, long tunnels, or places with a character of their own would each be a change to the generator.
- After the first release, what happens to a world when the generator changes: keep the old generators, or remake what nobody has touched? `changedBy` says which tiles those are.
- Who changed a tile that nobody touched directly? Suggested: a planted tree is an object in its chunk, with its place, kind, planter and the tick it was planted. Growing is an event that marks only the tiles it reaches, as the planter's. A tree or roof that comes down is marked as whoever set it off, and a reserved number stands for the world itself, as 0 has to keep meaning untouched. Needed before anything grows, falls or flows.
- How do players and managers tell miners what to do? Suggested, in three layers: an order ("dig here"), a job that turns into orders ("keep this chest full of coal"), and a behavior, which is a short ranked list ("if hungry, eat; if the bag's full, unload; otherwise dig ore nearby"). Behaviors would be data that a player can edit and a manager can hand out, and stop well short of a programming language. Curious miners (stage 3) will be the first, so find the shape there.
- What does taking control of a manager mean? Not needed until step 4.

## Small things

- A world kept in the browser that's damaged or from another version is replaced by a new one. Before the first release, keep a copy of it, as the prototype does, and let a world be saved to a file.
- `src/keeper.ts` also keeps every order, so that a run in `/core.html` can still be saved as a scenario. They only ever grow, so the game shouldn't keep them.
- Someone else on their way through, or a miner's own next trip, may build in a room that's been cleared.
- About 1 tunnel in 2,400, where most of it is cave, still ends up with holes in its floor. Seed 191, a tunnel 50 long and 1 tall from x -20, 40 below the chest, has 8.
- A ladder stays up when what it's fixed to is dug.
- With `clear` held, `/core.html` outlines only the top left tile under the mouse, and not the whole room.
- The chest stays in the air when what's under it is dug.
- In a crowd that digs through each other's ways, about 1 trip to the chest in 100 is given up on. They go again with the next thing they dig.
- A budget for searching in each tick, for when one does run long. Whoever is left over waits, and goes first in the next. Count it in tiles looked at and never in time, so that replays come out the same, and keep the line in saves.
- An order to place still needs an open way to the spot. It doesn't make one, as walking and unloading do.
- `/core.html` doesn't show someone placing a tile until it's there, as it does for digging.
- Falls don't hurt yet, and the top of a tree stays up when its base is dug.
- Pools, which the prototype has, wait until water moves. They fill caves across the edges of chunks, so they are the hardest thing to make in any order.
- When one order in a file is wrong, the lab only prints its usage. It should say which.
- CI keeps every version of the C++ tools image in the repo's packages, at about a gigabyte each. They're free for now, but old ones have to be deleted by hand.
- `core/clangd` was checked from the command line, but not yet inside VS Code.
- `prototype/test/main.test.ts` failed once, on 24 December 2026: after a second of digging down there was no earth in the bag. Its world comes from the time of day, but 4,300 other seeds were all fine, so the cause isn't known. If it fails again, have it print the seed.
