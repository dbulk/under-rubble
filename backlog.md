# Backlog

What's next for Under Rubble, in order. This is the only task list for this game. The top unfinished item is the one to do.

The reasons and the long-term design are in Dave's notes, `../plan-under-rubble.md`. Read that first. How to build and run is in the [README](README.md).

- An item is about one PR into `dev`. Each says when it's done.
- When one is finished, delete it in the same PR, and add anything found along the way.
- Dave decides the order, and anything under "To decide".

## Where it is

- The C++ tooling is done: `core/` builds natively and to WebAssembly, and replays give the same hashes on arm64, x86 and in WebAssembly.
- `core/src/sim.*` is a stand-in, one digger wandering a 64×64 square, there to prove the tools. Item 2 replaces it.
- The game itself is still the TypeScript prototype in `src/`, and doesn't use the C++. Its rules and tests are there to learn from. Build nothing more on it.

## Step 1: the core

Done when both builds give the same world from the same seed and orders, and it can be seen in the browser.

1. **Design the world's data.** A short proposal for Dave to react to, before any code: what a tile holds, how chunks are stored and found, what an order is, and what gets hashed. Water, light, paths and saves all build on this. It should answer the first four questions under "To decide".
2. **Chunks and generation.** 32×32 tiles, made from the seed when first reached, and the same whatever order they're reached in. No fixed width, and nothing that assumes every chunk is loaded. Replaces the stand-in, with new lines in `core/test/replays.txt`. Done when chunks made in different orders hash the same in both builds.
3. **Ticks and orders.** A fixed tick, and a queue of orders that each name the tick they happen on. One miner who can walk and dig, only by order. Extend the replay file to hold orders. Done when a recorded run with orders replays the same in both builds.
4. **Saves.** Versioned from the first one: the seed, the tick, the chunks that changed, the people and the orders waiting. Done when saving, loading and carrying on gives the same hash as never having stopped, a save moves between the two builds, and a damaged one is refused without a crash.
5. **In the browser.** The simulation in a web worker, with `src/core.html` showing a part of the world to pan and zoom. Send only the chunks on screen, and only when they change. Moving the view must not change the hash. Done when you can look around, give an order and watch it happen while the page stays smooth.

## Step 2: scale

6. **Benchmark first.** A lab command that reports the time per tick, average and worst, for a given world and number of miners.
7. **1,000 miners** digging and hauling in a 16,384×4,096 world, inside 4 ms a tick at 20 ticks a second. Walking is a path and a start tick, and each chunk lists who is in it, so a walk costs an event a chunk and not one a tile.
8. **10,000 miners,** to see what gives way first. Write down what did, as it settles the architecture.

Steps 3, the lab, and 4, you in it, are in the plan. Break them into items here once step 2 has shown what holds up.

## Before the game uses the C++

- `npm run build` will then build `core.wasm`, so the `check` job in `ci.yml` and the release workflow need the container too. Check that `core.wasm` is in the release zip and loads by a relative path from another site's folder.
- Decide what happens to worlds saved by the prototype. There has been no release, so dropping them may be fine.
- Remove the prototype's rules, and the tests that go with them.

## To decide

- What a tile holds: only a material, or also a background wall, damage and water? It sets the memory a chunk takes.
- Is there a bottom, and a left and right edge, or does the world grow every way?
- How do positions work between tiles? Whole numbers are needed for replays, so perhaps fractions of a tile, or only tiles with the drawing filling in between.
- Which of the prototype's generation to carry over: hills, caves, ores, pools, trees?
- What does taking control of a manager mean? Not needed until step 4.

## Small things

- The emsdk and apt downloads in `core/Dockerfile` can stall if the network drops. The CMake and Ninja ones already recover.
- `core/clangd` was checked from the command line, but not yet inside VS Code.
