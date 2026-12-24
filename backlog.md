# Backlog

What's next for Under Rubble, in order. This is the only task list for this game. The top unfinished item is the one to do.

The reasons and the long-term design are in Dave's notes, `../plan-under-rubble.md`. Read that first. How to build and run is in the [README](README.md).

- An item is about one PR into `dev`. Each says when it's done.
- When one is finished, delete it in the same PR, and add anything found along the way.
- Dave decides the order, and anything under "To decide".

## Where it is

- The C++ tooling is done: `core/` builds natively and to WebAssembly, and replays give the same hashes on arm64, x86 and in WebAssembly.
- The land is made in chunks from the seed, endless to both sides, with a floor. Digging and building change it. It ticks 20 times a second, with miners in it who walk, dig and unload into chests by order, and give up on what can't be reached.
- Step 1, the core, is done. `/core.html` runs the simulation in a web worker, `src/core-worker.ts`, and shows any part of the world. It's sent only the chunks on screen, and only when they change (`src/watch.ts`), and looking never makes or keeps anything in the simulation.
- A world can be saved and carried on in either build, with `save` and `load` in `src/core.ts`. Nothing keeps a save in the browser yet.
- The game itself is still the TypeScript prototype in `src/`, and doesn't use the C++. Its rules and tests are there to learn from. Build nothing more on it.

## Step 2: scale

1. **10,000 miners.** What gives way first is searching for paths. It was 85% of a tick, and still about 70% after making each search nearly three times faster. Walking and looking at everyone every tick are small, so having a walk cost an event a chunk isn't worth doing for speed. It's still wanted for finding who is in a chunk. Decide whether to go further, such as by keeping the way between a job and a chest, or searching by chunk first for long ways. A search gives up past 512 tiles or 32,768 looked at, and one that fails looks at everything in reach first, so many failing at once could be much slower. The benchmark doesn't measure that yet.

Steps 3, the lab, and 4, you in it, are in the plan. Break them into items here once step 2 has shown what holds up.

## Before the game uses the C++

- Keep saves in the browser compressed, and write only the chunks that changed since the last one. A changed chunk takes about 430 bytes, or a third of that with gzip, so size isn't a worry yet. Time may be: all of a 21 MB save, from 10,000 miners, took 128 ms to write natively.
- `npm run build` will then build `core.wasm`, so the `check` job in `ci.yml` and the release workflow need the container too. Check that `core.wasm` is in the release zip and loads by a relative path from another site's folder.
- Decide what happens to worlds saved by the prototype. There has been no release, so dropping them may be fine.
- Remove the prototype's rules, and the tests that go with them.

## To decide

- How much can someone carry, and what raises it: bags, chests, something else? For now it's 16 slots of 99, and 64 in a chest, all set in `core/src/items.hpp`. Each inventory keeps its own number of slots, so that something can add to it. With no room for a tile, they don't dig it.
- Why does someone go back: food, sleep, sharing with others, a full bag? For now only because an order says to unload. Needed by step 3.
- How should the land feel to explore? The caves are small pockets, as in the prototype, all the way down. Bigger caverns, long tunnels, or places with a character of their own would each be a change to the generator.
- After the first release, what happens to a world when the generator changes: keep the old generators, or remake what nobody has touched? `changedBy` says which tiles those are.
- Who changed a tile that nobody touched directly? Suggested: a planted tree is an object in its chunk, with its place, kind, planter and the tick it was planted. Growing is an event that marks only the tiles it reaches, as the planter's. A tree or roof that comes down is marked as whoever set it off, and a reserved number stands for the world itself, as 0 has to keep meaning untouched. Needed before anything grows, falls or flows.
- What does taking control of a manager mean? Not needed until step 4.

## Small things

- The miners in `lab bench` can get stuck in a long run. A lone one hauled nothing more between ticks 12,000 and 120,000. Keep runs short until that's found.
- `/core.html` doesn't draw chests, or have a way to place one or unload. A chest also stays in the air when what's under it is dug.
- Play back a run in `/core.html`, for finding out why someone did something: from the `lab run` line that C copies there, with pause, a tick at a time, and a miner's jobs and path shown.
- Digging to something buried. The prototype works out what to dig on the way, but the C++ miner gives up unless the tile is in the open. Needed by step 2 if miners are to dig by themselves.
- `/core.html` asks the worker only about person 1, and is sent them every tick. With more, it should be sent the people in the chunks on screen, from each chunk's list.
- Falls don't hurt yet, and the top of a tree stays up when its base is dug.
- Pools, which the prototype has, wait until water moves. They fill caves across the edges of chunks, so they are the hardest thing to make in any order.
- The emsdk and apt downloads in `core/Dockerfile` can stall if the network drops. The CMake and Ninja ones already recover.
- `core/clangd` was checked from the command line, but not yet inside VS Code.
