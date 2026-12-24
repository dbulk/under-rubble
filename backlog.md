# Backlog

What's next for Under Rubble, in order. This is the only task list for this game. The top unfinished item is the one to do.

The reasons and the long-term design are in Dave's notes, `../plan-under-rubble.md`. Read that first. How to build and run is in the [README](README.md).

- An item is about one PR into `dev`. Each says when it's done.
- When one is finished, delete it in the same PR, and add anything found along the way.
- Dave decides the order, and anything under "To decide".

## Where it is

- The C++ tooling is done: `core/` builds natively and to WebAssembly, and replays give the same hashes on arm64, x86 and in WebAssembly.
- The land is made in chunks from the seed, endless to both sides, with a floor. Digging and building change it, and `/core.html` shows a piece. It ticks 20 times a second, with one miner in it who walks and digs by order, and gives up on what can't be reached.
- The game itself is still the TypeScript prototype in `src/`, and doesn't use the C++. Its rules and tests are there to learn from. Build nothing more on it.

## Step 1: the core

Done when both builds give the same world from the same seed and orders, and it can be seen in the browser.

1. **Saves.** Versioned from the first one: the version of the generator, the seed, the tick, the chunks that changed, the people and the orders waiting. A save from another version of either is refused, until the first release. Done when saving, loading and carrying on gives the same hash as never having stopped, a save moves between the two builds, and a damaged one is refused without a crash.
2. **In the browser.** The simulation in a web worker, with `src/core.html` showing a part of the world to pan and zoom. Send only the chunks on screen, and only when they change. Moving the view must not change the hash. Done when you can look around, give an order and watch it happen while the page stays smooth.

## Step 2: scale

3. **Benchmark first.** A lab command that reports the time per tick, average and worst, for a given world and number of miners.
4. **1,000 miners** digging and hauling in a 16,384×4,096 world, inside 4 ms a tick at 20 ticks a second. Walking is a path and a start tick, and each chunk lists who is in it, so a walk costs an event a chunk and not one a tile. For now it's an event a tile, everyone is looked at every tick, and a search gives up past 512 tiles or 32,768 looked at.
5. **10,000 miners,** to see what gives way first. Write down what did, as it settles the architecture.

Steps 3, the lab, and 4, you in it, are in the plan. Break them into items here once step 2 has shown what holds up.

## Before the game uses the C++

- `npm run build` will then build `core.wasm`, so the `check` job in `ci.yml` and the release workflow need the container too. Check that `core.wasm` is in the release zip and loads by a relative path from another site's folder.
- Decide what happens to worlds saved by the prototype. There has been no release, so dropping them may be fine.
- Remove the prototype's rules, and the tests that go with them.

## To decide

- How should the land feel to explore? The caves are small pockets, as in the prototype, all the way down. Bigger caverns, long tunnels, or places with a character of their own would each be a change to the generator.
- After the first release, what happens to a world when the generator changes: keep the old generators, or remake what nobody has touched? `changedBy` says which tiles those are.
- Who changed a tile that nobody touched directly? Suggested: a planted tree is an object in its chunk, with its place, kind, planter and the tick it was planted. Growing is an event that marks only the tiles it reaches, as the planter's. A tree or roof that comes down is marked as whoever set it off, and a reserved number stands for the world itself, as 0 has to keep meaning untouched. Needed before anything grows, falls or flows.
- What does taking control of a manager mean? Not needed until step 4.

## Small things

- Digging to something buried. The prototype works out what to dig on the way, but the C++ miner gives up unless the tile is in the open. Needed by step 2 if miners are to dig by themselves.
- Falls don't hurt yet, and the top of a tree stays up when its base is dug.
- Pools, which the prototype has, wait until water moves. They fill caves across the edges of chunks, so they are the hardest thing to make in any order.
- The emsdk and apt downloads in `core/Dockerfile` can stall if the network drops. The CMake and Ninja ones already recover.
- `core/clangd` was checked from the command line, but not yet inside VS Code.
