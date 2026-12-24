# Backlog

What's next for Under Rubble, in order. This is the only task list for this game. The tracks can go on at the same time, each in a session of its own, from the top of its list. If you haven't been given a track, ask Dave which.

The reasons and the long-term design are in Dave's notes, `../plan-under-rubble.md`. Read that first. How to build and run is in the [README](README.md).

- An item is about one PR into `dev`. Each says when it's done.
- When one is finished, delete it in the same PR, and add anything found along the way.
- Dave decides the order, and anything under "To decide".

## Where it is

- The C++ tooling is done: `core/` builds natively and to WebAssembly, and replays give the same hashes on arm64, x86 and in WebAssembly.
- The land is made in chunks from the seed, endless to both sides, with a floor. Digging and building change it. It ticks 20 times a second, with miners in it who walk, dig, unload into chests and place what they carry by order, and dig towards what's buried by looking a little way ahead at a time, 12 tiles for now, though each miner has their own `sight` (`core/src/tunnel.cpp`). They give up when they stop getting closer. To walk or unload with no open way they make one the same way. As well as digging steps, they place what they carry, under themselves to rise or turn around, or ahead to cross a drop. They rise only where steps cost more, as it fills in the way behind them (`closing` in `core/src/tunnel.cpp`).
- Step 1, the core, is done. `/core.html` runs the simulation in a web worker, `src/core-worker.ts`, and shows any part of the world. It's sent only the chunks on screen, and only when they change (`src/watch.ts`), and looking never makes or keeps anything in the simulation. Each chunk lists who and what is in it (`core/src/presence.hpp`), so everyone on screen is drawn, with the chests. The panel beside it gives anyone any order, from buttons made from `ORDERS` in `src/core.ts` (`src/order-form.ts`), so a new kind shows up there by itself. It can pause and go on a tick at a time, and draws the chosen miner's jobs and path (`src/plan.ts`, from `sim_plan`).
- The kinds of order, and what each takes, are defined in `core/src/orders.hpp`. A new one goes there, in `ORDERS` in `src/core.ts`, and in `Sim::obey`, and the tests or the compiler say so if one is missed. `place` is the only one that takes a material so far.
- A world can be saved and carried on in either build, with `save` and `load` in `src/core.ts`. Nothing keeps a save in the browser yet.
- The game itself is still the TypeScript prototype in `src/`, and doesn't use the C++. Its rules and tests are there to learn from. Build nothing more on it.

## Step 3: the lab

### Working in parallel

- Each track has its own worktree and branch from `dev`, such as `git worktree add ../under-rubble-b -b feat/panel dev`. Run `npm install` in it. It gets its own `core/build`, and shares the Docker image. Start the page with `npm start -- --port <one that's free>`.
- Only track A changes the rules, and so the hashes in `core/test/replays.txt`. If another track finds it needs to, stop and tell Dave.
- Stay in your track's files. In this one, change only your own track's items, and add what you find to Small things.
- Merge `dev` into your branch before opening a PR, and again if another track is merged first.

### Track A: miners

Mostly `core/src`, its tests, and the replays.

1. **One main chest, and only go back when full.** Chests are confusing: there are many, and miners go back and forth to them all the time, mostly because `src/busywork.ts` gives each its own and orders them back every three steps. Instead the world has one main chest, which holds as much as anyone brings, or up to some very high cap, so that a long run never stops for want of room. Miners take what they carry there by themselves when they're full, then go back to what they were doing. The `chest` order goes, and `busywork.ts` and `lab bench` stop making chests and ordering trips. To see to on the way:
   - Someone full has to be able to get home, and now they can't dig a tile they've no room for. Let them dig it, and the tile is lost, until there are loose piles.
   - A bag is 16 slots of 99, so filling one takes very long. Choose a size that makes a trip worth watching, and not too frequent.
   - The way back is far for some. A search for an open way gives up past 512 tiles, and then they dig towards it.

   Done when a crowd left digging for a long run never stops for being full, and only ever goes to the chest with a full bag, or when told to.
2. **Dig more than staircases.** Shafts, level tunnels and rooms, made by removing and placing, as the shape of what they dig is most of what there is to watch. Break it into smaller items first.
3. **Loose piles.** What someone digs with no room for it is left lying there, and not lost. Miners can also drop what they carry, by an order that takes a material, and later by their own choice, such as to make room for something better. They don't pick up again what they've just dropped. A pile is an object listed by its chunk, as chests were, and not a layer of tiles: a place, and how many of what. It falls when what's under it is dug. Building where one lies mustn't leave anyone stuck, so it's pushed up or picked up. Done when nothing that's dug is lost, anyone can be told to drop something, and anyone with room who comes to a pile picks it up.
4. **Something to do with no orders.** Idle miners get curious: they notice ore or a loose pile nearby, dig it out or pick it up, and take it to the chest when they're full. Done when a world left alone with a few miners is worth looking at. Then delete `src/busywork.ts`, which keeps the crowd digging in `/core.html?miners=200` until they can find work themselves.
5. **A first need,** hunger or sleep, which gives them a reason to go home. See "To decide" for why someone goes back.

### Track B: the panel

Mostly `src/core-page.ts`, `src/core-worker.ts`, `src/core.html` and new files beside them. For development only, like the rest of `/core.html`.

1. **Pick a tile by pointing.** The tile under the mouse is marked in the world, and its coordinates go into the order being held as the mouse moves, with no click or typing needed to choose it. Done when any order that takes a tile can be aimed that way.
2. **See what a miner carries.** For now the panel only says how many things. Show each material and how many, and how many slots are left. It has to be sent from `core/wasm/exports.cpp`, the one C++ file this track changes. Done when the chosen miner's inventory can be read in the panel, and changes as they dig, place and unload.
3. **Scenarios.** A seed, a number of miners and orders, as JSON with a schema, to save, load and play back. It turns into the lab's lines too. Done when a run seen in the page can be kept as a file, and comes to the same hash when it's played again there and in the lab.

### Track C: tools

Only `.github/workflows` and `core/Dockerfile`.

1. **Keep the C++ tools image between CI runs.** It's built from nothing for every PR, which took 8 minutes once when apt was slow. Done when a PR that doesn't change the Dockerfile doesn't build it.
2. **Downloads that recover.** The emsdk and apt ones in `core/Dockerfile` can stall if the network drops. The CMake and Ninja ones already recover.

### After these

Building, roles and managers come after, as in the plan. Break them into items once these are done.

Step 2, scale, is done. 10,000 miners digging and hauling take about 3 ms a tick in WebAssembly, and 30 at worst, not counting the first tick, when they all arrive. Walking is small, so a walk can stay an event a tile. Don't work on speed again until something is slow.

## Before the game uses the C++

- Keep saves in the browser compressed, and write only the chunks that changed since the last one. A changed chunk takes about 430 bytes, or a third of that with gzip, so size isn't a worry yet. Time may be: all of a 21 MB save, from 10,000 miners, took 128 ms to write natively.
- `npm run build` will then build `core.wasm`, so the `check` job in `ci.yml` and the release workflow need the container too. Check that `core.wasm` is in the release zip and loads by a relative path from another site's folder.
- Decide what happens to worlds saved by the prototype. There has been no release, so dropping them may be fine.
- Remove the prototype's rules, and the tests that go with them.

## To decide

- Who makes the paths? Dave's idea: rather than everyone being good at finding their way, a few build tunnels, steps and bridges that the rest follow, as people do in the woods. Then a good route is something made, and worth making. Seeing only 12 tiles ahead leaves room for that. The few could be those who see further, as each has their own `sight`. Still open: how others learn of a path and choose it over digging, and what makes someone see further.
- How much can someone carry, and what raises it: bags, or something else? For now it's 16 slots of 99, set in `core/src/items.hpp`. Each inventory keeps its own number of slots, so that something can add to it. With no room for a tile, they don't dig it, which the main chest in track A changes.
- Why does someone go back: food, sleep, sharing with others, a full bag? A full bag is decided, and is next in track A. The rest is needed by step 3.
- How should the land feel to explore? The caves are small pockets, as in the prototype, all the way down. Bigger caverns, long tunnels, or places with a character of their own would each be a change to the generator.
- After the first release, what happens to a world when the generator changes: keep the old generators, or remake what nobody has touched? `changedBy` says which tiles those are.
- Who changed a tile that nobody touched directly? Suggested: a planted tree is an object in its chunk, with its place, kind, planter and the tick it was planted. Growing is an event that marks only the tiles it reaches, as the planter's. A tree or roof that comes down is marked as whoever set it off, and a reserved number stands for the world itself, as 0 has to keep meaning untouched. Needed before anything grows, falls or flows.
- How do players and managers tell miners what to do? Suggested, in three layers: an order ("dig here"), a job that turns into orders ("keep this chest full of coal"), and a behavior, which is a short ranked list ("if hungry, eat; if the bag's full, unload; otherwise dig ore nearby"). Behaviors would be data that a player can edit and a manager can hand out, and stop well short of a programming language. Curious miners (track A) will be the first, so find the shape there.
- What does taking control of a manager mean? Not needed until step 4.

## Small things

- A chest stays in the air when what's under it is dug.
- A budget for searching in each tick, for when one does run long. Whoever is left over waits, and goes first in the next. Count it in tiles looked at and never in time, so that replays come out the same, and keep the line in saves.
- The miners in `lab bench` can get stuck in a long run. With seed 1, a lone one hauls nothing after tick 5,000. They have unloaded everything, come to a cave across their tunnel, and have no tile to cross it with. Someone with nothing to place could dig a tile or two nearby first.
- An order to place still needs an open way to the spot. It doesn't make one, as walking and unloading do.
- `/core.html` doesn't show someone placing a tile until it's there, as it does for digging.
- Falls don't hurt yet, and the top of a tree stays up when its base is dug.
- Pools, which the prototype has, wait until water moves. They fill caves across the edges of chunks, so they are the hardest thing to make in any order.
- When one order in a file is wrong, the lab only prints its usage. It should say which.
- `core/clangd` was checked from the command line, but not yet inside VS Code.
