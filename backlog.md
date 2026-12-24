# Backlog

What's next for Under Rubble, in order. This is the only task list for this game. The top unfinished item is the one to do.

The reasons and the long-term design are in Dave's notes, `../plan-under-rubble.md`. Read that first. How to build and run is in the [README](README.md).

- An item is about one PR into `dev`. Each says when it's done.
- When one is finished, delete it in the same PR, and add anything found along the way.
- Dave decides the order, and anything under "To decide".

## Where it is

- The C++ tooling is done: `core/` builds natively and to WebAssembly, and replays give the same hashes on arm64, x86 and in WebAssembly.
- The land is made in chunks from the seed, endless to both sides, with a floor. Digging and building change it. It ticks 20 times a second, with miners in it who walk, dig and unload into chests by order, and dig towards what's buried by looking a little way ahead at a time, 12 tiles for now, though each miner has their own `sight` (`core/src/tunnel.cpp`). They give up when they stop getting closer.
- Step 1, the core, is done. `/core.html` runs the simulation in a web worker, `src/core-worker.ts`, and shows any part of the world. It's sent only the chunks on screen, and only when they change (`src/watch.ts`), and looking never makes or keeps anything in the simulation. Each chunk lists who and what is in it (`core/src/presence.hpp`), so everyone on screen is drawn, with the chests, and the page can add miners and chests and give anyone orders.
- A world can be saved and carried on in either build, with `save` and `load` in `src/core.ts`. Nothing keeps a save in the browser yet.
- The game itself is still the TypeScript prototype in `src/`, and doesn't use the C++. Its rules and tests are there to learn from. Build nothing more on it.

## Step 3: the lab

1. **Place what they dug.** An order to put a tile they carry somewhere in reach, or to walk there and do it. Done when a miner can fill a hole, and build a step to climb out of a pit.
2. **Get unstuck.** They strand themselves, and only an order to dig gets them out, up a step at a time. In a test of 41 deep digs, 38 got out that way. Walking and unloading should dig, or place tiles, when there's no open way. Done when a miner at the bottom of a pit gets back to a chest at the top by themselves. Climbing may come into it later.
3. **Dig more than staircases.** Shafts, level tunnels and rooms, made by removing and placing, as the shape of what they dig is most of what there is to watch. Break it into smaller items first.
4. **Something to do with no orders.** Idle miners get curious: they notice ore nearby, dig it out and take it to a chest. Done when a world left alone with a few miners is worth looking at. Then delete `src/busywork.ts`, which keeps the crowd digging in `/core.html?miners=200` until they can find work themselves.
5. **A first need,** hunger or sleep, which gives them a reason to go home. See "To decide" for why someone goes back.

Building, roles and managers come after, as in the plan. Break them into items once these are done.

Step 2, scale, is done. 10,000 miners digging and hauling take about 3 ms a tick in WebAssembly, and 30 at worst, not counting the first tick, when they all arrive. Walking is small, so a walk can stay an event a tile. Don't work on speed again until something is slow.

## Before the game uses the C++

- Keep saves in the browser compressed, and write only the chunks that changed since the last one. A changed chunk takes about 430 bytes, or a third of that with gzip, so size isn't a worry yet. Time may be: all of a 21 MB save, from 10,000 miners, took 128 ms to write natively.
- `npm run build` will then build `core.wasm`, so the `check` job in `ci.yml` and the release workflow need the container too. Check that `core.wasm` is in the release zip and loads by a relative path from another site's folder.
- Decide what happens to worlds saved by the prototype. There has been no release, so dropping them may be fine.
- Remove the prototype's rules, and the tests that go with them.

## To decide

- Who makes the paths? Dave's idea: rather than everyone being good at finding their way, a few build tunnels, steps and bridges that the rest follow, as people do in the woods. Then a good route is something made, and worth making. Seeing only 12 tiles ahead leaves room for that. The few could be those who see further, as each has their own `sight`. Still open: how others learn of a path and choose it over digging, and what makes someone see further.
- How much can someone carry, and what raises it: bags, chests, something else? For now it's 16 slots of 99, and 64 in a chest, all set in `core/src/items.hpp`. Each inventory keeps its own number of slots, so that something can add to it. With no room for a tile, they don't dig it.
- Why does someone go back: food, sleep, sharing with others, a full bag? For now only because an order says to unload. Needed by step 3.
- How should the land feel to explore? The caves are small pockets, as in the prototype, all the way down. Bigger caverns, long tunnels, or places with a character of their own would each be a change to the generator.
- After the first release, what happens to a world when the generator changes: keep the old generators, or remake what nobody has touched? `changedBy` says which tiles those are.
- Who changed a tile that nobody touched directly? Suggested: a planted tree is an object in its chunk, with its place, kind, planter and the tick it was planted. Growing is an event that marks only the tiles it reaches, as the planter's. A tree or roof that comes down is marked as whoever set it off, and a reserved number stands for the world itself, as 0 has to keep meaning untouched. Needed before anything grows, falls or flows.
- What does taking control of a manager mean? Not needed until step 4.

## Small things

- A chest stays in the air when what's under it is dug.
- A budget for searching in each tick, for when one does run long. Whoever is left over waits, and goes first in the next. Count it in tiles looked at and never in time, so that replays come out the same, and keep the line in saves.
- CI builds the C++ tools image from nothing for every PR, which took 8 minutes once when apt was slow. Keep it between runs.
- The miners in `lab bench` can get stuck in a long run. A lone one hauled nothing more between ticks 12,000 and 120,000. Keep runs short until that's found.
- Play back a run in `/core.html`, for finding out why someone did something: from the `lab run` line that C copies there, with pause, a tick at a time, and a miner's jobs and path shown. With a crowd kept busy by `?miners=200`, the line is 150 KB within 20 seconds, which is too long for a shell to take, so the lab should read orders from a file too.
- Falls don't hurt yet, and the top of a tree stays up when its base is dug.
- Pools, which the prototype has, wait until water moves. They fill caves across the edges of chunks, so they are the hardest thing to make in any order.
- The emsdk and apt downloads in `core/Dockerfile` can stall if the network drops. The CMake and Ninja ones already recover.
- `core/clangd` was checked from the command line, but not yet inside VS Code.
