# Backlog

What's next for Under Rubble, in order. This is the only task list for this game. The tracks can go on at the same time, each in a session of its own, from the top of its list.

**Given only a track, such as "track a", do its top item,** from start to open PR:

1. Work in the track's own worktree, `../under-rubble-<letter>`. If the session is in another one, say so and stop.
2. Run `git fetch`, and look at the track's last PR. If it's merged, start a new branch from `origin/dev`. If it's still open, start from its branch when the item builds on it, and from `origin/dev` when it doesn't. If there are changes that aren't committed, ask before touching them.
3. Read this file again from the new branch, as the top item may have changed. Run `npm install` if `package-lock.json` did.
4. Do the item. If it's too big for one PR, break it into smaller ones here, and do the first.
5. Run every check, merge `origin/dev` in, and open a PR into `dev`. Merging is Dave's.

With no track given, ask Dave which.

The reasons and the long-term design are in Dave's notes, `../plan-under-rubble.md`. Read that first. How to build and run is in the [README](README.md).

- An item is about one PR into `dev`. Each says when it's done.
- When one is finished, delete it in the same PR, and add anything found along the way.
- Dave decides the order, and anything under "To decide".

## Where it is

- The C++ tooling is done: `core/` builds natively and to WebAssembly, and replays give the same hashes on arm64, x86 and in WebAssembly.
- The land is made in chunks from the seed, endless to both sides, with a floor. Digging and building change it. It ticks 20 times a second, with miners in it who walk, dig, unload and place what they carry by order, and dig towards what's buried by looking a little way ahead at a time, 12 tiles for now, though each miner has their own `sight` (`core/src/tunnel.cpp`). They give up when they stop getting closer. To walk or unload with no open way they make one the same way. As well as digging steps, they place what they carry, under themselves to rise or turn around, or ahead to cross a drop. They rise only where steps cost more, as it fills in the way behind them (`closing` in `core/src/tunnel.cpp`). That lifts everyone standing there.
- The world has one main chest, where the first miner starts, with room for everything. Someone who comes to a tile they've no room for goes there first, then walks back and carries on (`trip` in `core/src/sim.hpp`). On the way there, what they've no room for is lost. If they can't get there, they give up on the tile too.
- Step 1, the core, is done. `/core.html` runs the simulation in a web worker, `src/core-worker.ts`, and shows any part of the world. It's sent only the chunks on screen, and only when they change (`src/watch.ts`), and looking never makes or keeps anything in the simulation. Each chunk lists who is in it (`core/src/presence.hpp`), so everyone on screen is drawn, with the chest. The panel beside it gives anyone any order, from buttons made from `ORDERS` in `src/core.ts` (`src/order-form.ts`), so a new kind shows up there by itself. It can pause, go on a tick at a time, and play faster, up to as fast as it goes, and draws the chosen miner's jobs and path (`src/plan.ts`, from `sim_plan`), lists what they carry (`src/carried.ts`, from `sim_carried`), and can follow them (`src/miner-panel.ts` is the panel about them).
- The kinds of order, and what each takes, are defined in `core/src/orders.hpp`. A new one goes there, in `ORDERS` in `src/core.ts`, and in `Sim::obey`, and the tests or the compiler say so if one is missed. `place` is the only one that takes a material so far, and `clear` the only one that takes a size. `clear` digs out a rectangle, which can be a shaft, a level tunnel or a room, a row at a time from the top, so that there's always a floor to stand on (`Job` in `core/src/sim.hpp`). Where there's a cave under the last row, they place the floor that's missing (`holeUnder` and `aim` in `core/src/sim.cpp`). With nothing to place they come back for it at the end, and if they still have nothing, take tiles from the walls or a low roof. On a trip to the chest from the middle of a room they keep a few tiles for it. They build in what they've cleared only when there's no other way home, and then go over the room again.
- A world can be saved and carried on in either build, with `save` and `load` in `src/core.ts`. `/core.html` keeps one in the browser and carries on with it (`src/keeper.ts`), saved every 10 seconds and when the page is hidden or paused. It's saved in parts, so only the chunks that changed are written again. The game can use the same file.
- A run in `/core.html` can be saved as a scenario, a JSON file of the seed and every order (`src/scenario.ts`, with its schema made from `ORDERS`), and played back there or in the lab, with `npm run scenario`, to the same hash. After a change to the rules an old one comes to a different hash, and says so. One with a kind of order that's gone is refused.
- The game itself is still the TypeScript prototype in `src/`, and doesn't use the C++. Its rules and tests are there to learn from. Build nothing more on it.

## Step 3: the lab

### Working in parallel

- Each track has its own worktree and branch from `dev`, such as `git worktree add ../under-rubble-b -b feat/panel dev`. Run `npm install` in it. It gets its own `core/build`, and shares the Docker image. Start the page with `npm start -- --port <one that's free>`.
- Only track A changes the rules, and so the hashes in `core/test/replays.txt`. If another track finds it needs to, stop and tell Dave.
- Stay in your track's files. In this one, change only your own track's items, and add what you find to Small things.
- If another track is merged while your PR is open, merge `origin/dev` into your branch again.

### Track A: miners

Mostly `core/src`, its tests, and the replays.

The shape of what they dig is most of what there is to watch, so the first four are about digging more than staircases. Clearing shafts, tunnels and rooms by order, with a floor, is done.

1. **Ladders.** A tile they can stand on, climb and walk through, and take down again. Miners use any that are there, and rise by placing their own when they have some. An order can hand some out, for testing until they can be made. Done when someone with ladders goes down a shaft and comes back up it, and it's still there after.
2. **Making things.** A short list of recipes, as data, and a `make` order. The first is 3 ladders from a piece of wood, as in the prototype. They make them wherever they are, from what they carry, with no workbench. Done when someone told to cut a tree and make ladders can climb with them.
3. **Fetching wood by themselves.** Someone digging a shaft works out how many ladders it needs, and takes wood from the chest if there is any, or else cuts a tree. With none in reach they cut steps, so nobody is stuck for want of wood. It's the first time a miner goes to get something that a job needs, and tools and torches would work the same way later, so keep it general. Done when a miner told only to clear a deep shaft comes back up it on ladders they made, and one in a land with no trees still gets out.
4. **Ways with a shape.** What they dig by themselves to get somewhere far is still mostly stairs. Have them go level for a while, then straight down, and use shafts and tunnels that are there. Done when the ways of a crowd left digging don't all look the same.
5. **Loose piles.** What someone digs with no room for it is left lying there, and not lost. Miners can also drop what they carry, by an order that takes a material, and later by their own choice, such as to make room for something better. They don't pick up again what they've just dropped. A pile is an object listed by its chunk, as chests were, and not a layer of tiles: a place, and how many of what. It falls when what's under it is dug. Building where one lies mustn't leave anyone stuck, so it's pushed up or picked up. Done when nothing that's dug is lost, anyone can be told to drop something, and anyone with room who comes to a pile picks it up.
6. **Something to do with no orders.** Idle miners get curious: they notice ore or a loose pile nearby, dig it out or pick it up, and take it to the chest when they're full. Done when a world left alone with a few miners is worth looking at. Then delete `src/busywork.ts`, which keeps the crowd digging in `/core.html?miners=200` until they can find work themselves.
7. **Trees that grow back.** A stump that's left in the ground sprouts again after a long while, so trees stay where the land put them. The world has no end, so until then wood only gets further away. Settle who changed a tile that nobody touched first, under "To decide". Done when a crowd that has cut every tree near the chest finds wood there again later. Planting trees could be a job for a forester after that.
8. **A first need,** hunger or sleep, which gives them a reason to go home. See "To decide" for why someone goes back.

### Track B: the panel

Mostly `src/core-page.ts`, `src/core-worker.ts`, `src/core.html` and new files beside them. For development only, like the rest of `/core.html`.

This is Dave's control room for the simulation: see anything, change anything, and get quickly to the part worth watching. A change made from here is always an order, so that a scenario still plays back to the same hash.

1. **An inventory that explains itself.** It says "carrying 12, 15 of 16 slots left", which mixes things with slots, and never says that a slot holds only so many of one material. Draw the bag as its slots, each with its material's color and how full it is, such as 7 of 10, with a total. Show what's in the main chest the same way, by material, as now only its total is shown. Done when it's clear at a glance what someone has and how near they are to a trip to the chest.
2. **Edit the inventory.** Click a slot to change how many there are, add a material, or empty the bag. It needs a new kind of order in `core/src/orders.hpp`, with a count, which orders don't have yet, so it changes saves and the lab's lines too. Agree it with track A. Done when a run with edits in it can be saved and played back to the same hash.
3. **Dig faster, for debugging.** A setting that divides how long every tile takes to dig, down to 1 tick, while walking stays as it is. It's an order too, for the whole world, and is kept in saves and the hash. Agree it with track A. Done when it can be changed during a run, and that run plays back to the same hash.
4. **Keep the scenario when a C++ change reloads the page,** so that the same run can be watched again under the new rules.

### Track C: the game on the C++

Mostly `vite.config.ts`, `package.json`, `.github/workflows`, and new files for saves.

1. **Remove the prototype's rules,** and the tests that go with them. This waits until the game itself runs on the C++. Dave decides first what happens to worlds saved by the prototype. There has been no release, so dropping them may be fine.

### After these

Building, roles and managers come after, as in the plan. Break them into items once these are done.

Step 2, scale, is done. 10,000 miners digging and hauling take about 3 ms a tick in WebAssembly, and 30 at worst, not counting the first tick, when they all arrive. Walking is small, so a walk can stay an event a tile. Don't work on speed again until something is slow.

## To decide

- Who makes the paths? Dave's idea: rather than everyone being good at finding their way, a few build tunnels, steps and bridges that the rest follow, as people do in the woods. Then a good route is something made, and worth making. Seeing only 12 tiles ahead leaves room for that. The few could be those who see further, as each has their own `sight`. Still open: how others learn of a path and choose it over digging, and what makes someone see further.
- How much can someone carry, and what raises it: bags, or something else? For now it's 8 slots of 10, set in `core/src/items.hpp`, which takes about a minute of digging to fill. Each inventory keeps its own number of slots, so that something can add to it.
- Why does someone go back: food, sleep, sharing with others, a full bag? A full bag is done. The rest is needed by step 3.
- How should the land feel to explore? The caves are small pockets, as in the prototype, all the way down. Bigger caverns, long tunnels, or places with a character of their own would each be a change to the generator.
- After the first release, what happens to a world when the generator changes: keep the old generators, or remake what nobody has touched? `changedBy` says which tiles those are.
- Who changed a tile that nobody touched directly? Suggested: a planted tree is an object in its chunk, with its place, kind, planter and the tick it was planted. Growing is an event that marks only the tiles it reaches, as the planter's. A tree or roof that comes down is marked as whoever set it off, and a reserved number stands for the world itself, as 0 has to keep meaning untouched. Needed before anything grows, falls or flows.
- How do players and managers tell miners what to do? Suggested, in three layers: an order ("dig here"), a job that turns into orders ("keep this chest full of coal"), and a behavior, which is a short ranked list ("if hungry, eat; if the bag's full, unload; otherwise dig ore nearby"). Behaviors would be data that a player can edit and a manager can hand out, and stop well short of a programming language. Curious miners (track A) will be the first, so find the shape there.
- What does taking control of a manager mean? Not needed until step 4.

## Small things

- A world kept in the browser that's damaged or from another version is replaced by a new one. Before the first release, keep a copy of it, as the prototype does, and let a world be saved to a file.
- `src/keeper.ts` also keeps every order, so that a run in `/core.html` can still be saved as a scenario. They only ever grow, so the game shouldn't keep them.
- Someone else on their way through, or a miner's own next trip, may build in a room that's been cleared.
- About 1 tunnel in 2,400, where most of it is cave, still ends up with holes in its floor. Seed 191, a tunnel 50 long and 1 tall from x -20, 40 below the chest, has 8.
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
