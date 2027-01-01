# Under Rubble

Dig and build in a world under the ground.

![Under Rubble](screenshot.webp)

The first steps of a game, with materials to dig, build with and make tools from.

## Put it on your site

Unzip the [latest release](https://github.com/dbulk/under-rubble/releases/latest) into a folder on your site, load its script, and put the game where you want it:

```html
<script type="module" src="/under-rubble/under-rubble.js"></script>
<under-rubble style="height: 700px"></under-rubble>
```

It fills the box it's given, so give it a height. The `index.html` in the folder plays it on a page of its own. `icon.svg` and `apple-touch-icon.png` are the game's icons, for your pages to use. The world is kept in IndexedDB, in a database called `under-rubble`, under the key `world` in its `saves` store. A saved world that can't be used is copied to a key starting with `refused-` before a new one is written over it, and these copies are never removed. One that can't even be read is left as it is, and nothing is saved until it can be.

Also stored is the sound setting, in `localStorage`, under a key starting with `under-rubble:`.

### Your name or logo

Set `byline` for a text under the game's name, and `credits-logo` for a logo on the credits page. With `credits-logo-dark` too, it shows whichever logo suits its background:

```html
<under-rubble byline="by Us" credits-logo="/logo.svg"></under-rubble>
```

### Sound

By itself the game has its own sound button. Set `effects-volume`, from 0 to 1, and it uses that and hides its button. The element's `channels` property lists the sounds it has, `['effects']` here.

```js
document.querySelector('under-rubble').setAttribute('effects-volume', '0.5');
```

## Development

[plan.md](plan.md) is what the game should become, [backlog.md](backlog.md) is what to do next, and [how-it-works.md](how-it-works.md) is what's built.

`npm install`, then `npm start` to play it, `npm test` and `npm run lint` to check it, and `npm run build` to write it to `dist/`, which needs Docker. Pushing a version tag publishes a release.

The simulation is being rewritten in C++, in `core/`. The game doesn't use it yet, though every build includes it, as `core.wasm`. What's released is still the first version, in `prototype/`, while `src/` and `test/` are for the C++. You need Docker, and no C++ tools of your own: `core/run` keeps them in a container, which it builds the first time.

| | |
|---|---|
| `npm start`, then open `/core.html` | the simulation by itself. Click a miner to choose them, or a place for them to walk to or dig, and drag and scroll to look around. The bar along the top pauses, goes on a tick at a time, and sets the speed, up to as fast as it goes. Its Run menu starts again with another seed and more people, split among the roles by the shares you give each, copies the run as a line for the lab, and saves it as a file, a scenario, to open and play again. The tools at the bottom give any kind of order, aimed by pointing at a tile. The panel at the side has everyone in a table, by role and what they're at: click a number to choose those people and give them a role, or type over how many builders, miners or farmers there are to be. Under that it chooses a miner by number, goes to them or follows them, and shows what they're doing, their jobs and the slots of their bag, with what's in the main chest under that. Their jobs and path are drawn over the world too. Help lists the keys. The address keeps those, as in `?seed=2&miners=30&roles=builder:3,miner:6,farmer:1`, where `none` is for idle. The world is kept in the browser, one at a time, and opening the page carries on with it, unless the address asks for a different one. Start again replaces it. Saving a C++ file builds it and reloads the page, or shows the errors over it |
| `npm run scenario -- run.json` | plays a scenario saved from `/core.html` in the lab, and checks that it comes to the same hash. It has the seed, how many ticks, the hash, every order given, and how many people joined at the start. One written by hand can leave out the hash. `src/scenario.ts` has the schema |
| `npm run report` | whether people got any better at what they do: how a crowd with roles spends its time, how they get home and how long a tick takes, with four seeds, and pictures of what they dug, in `core/build/report`. `npm run report -- --seeds 1,2 --miners 50 --minutes 60 --every 10` changes the seeds, how many there are, how long they play and how often there's a picture, `--ladders` gives each of them ten ladders every 2 minutes, and `--beds` puts out a bed for each on the surface. `how-it-works.md` has the figures to compare with |
| `npm run core:test` | the C++ tests, with sanitizers on, then the replays in WebAssembly |
| `npm run lab -- land 1 -8 -3 16 12` | the simulation without graphics. Here it makes the land for seed 1, from chunk -8, -3, for 16 chunks across and 12 down |
| `npm run lab -- run 1 200 1:1:dig:1:24` | the same for a run, here of 200 ticks. Orders are a tick, a person, `walk`, `dig`, `stop`, `join`, `unload`, `place`, `clear`, `give`, `make`, `wall`, `fetch`, `build`, `home`, `gather`, `house`, `pick`, `role` or `field`, and a tile, and then a material for a kind that takes one, such as `1:1:place:3:23:earth`, or a size. The first miner always starts in the middle, where the main chest is. Miners take what they carry there by themselves when they're full, and then go back to what they were doing. `1:0:join:40:12` starts another there, who gets the next number, `unload` has them take everything they carry to the chest now, digging and building a way if none is open, as `walk` does, whatever tile it's given, `place` builds with something they dug, `1:1:clear:4:30:12:5` clears a room with its top left at 4, 30, 12 tiles wide and 5 tall, which can also be a shaft or a level tunnel, and gives it a floor where there's a cave under it, `1:1:give:0:0:ladder` puts 10 ladders in their bag, or any other material, to try things with, `1:1:wall:4:30:planks` puts a wall behind a tile, `1:1:fetch:0:0:planks` takes some out of the chest, `1:1:build:9:21:5:2:planks` builds a room that's 5 by 2 inside, getting wood and earth for it and waiting at the chest for others to bring the rest, `home` does the same and puts a bed and a torch in it, `1:1:house:9:18:6:5:planks` builds one of two floors in 6 by 5, with a hatch and a ladder between them, `1:1:gather:0:0:coal` finds 10 coal, or anything else that's in the ground, or wood, and brings them to the chest, `1:1:role:0:0:builder` makes them a builder, who makes homes by themselves until there's a bed for everyone, `miner` a miner, who digs a mine and brings what's in it, `farmer` a farmer, who plants fields and harvests them, and then trees, or `none` for no role, `1:1:field:8:22:6:1` plants a field of grain 6 wide, or harvests one that's ripe, `1:1:pick:5:22` picks up what lies on the ground in a tile, such as fruit, and `scatter:50:2000:300` starts 50 at random, across 2,000 tiles and down to 300 deep. `npm run lab -- run 1 200 - < orders.txt` takes them from a file, one to a line |
| `npm run lab -- bench 1 4000 scatter:999:16384:4096` | how long each tick takes, here with 1,000 miners. It takes the same as a run, and also has everyone dig at the end of a long tunnel. Filling a bag takes over 1,000 ticks, so a shorter run may have no trips to the chest. `collapse:600` blocks every tunnel at tick 600, and times the ticks after that separately. The hash at the end tells whether a change made for speed changed anything else. `npm run lab:wasm` takes the same, and times the WebAssembly build in Node, which is nearer to what the game will get |
| `npm run core:tidy`, `npm run core:format` | check the C++, and format it |

`core/run` lists the rest. For an editor, set clangd's path to `core/clangd` (in VS Code, `"clangd.path": "${workspaceFolder}/core/clangd"`), and run the tests once first. To use your own clang, CMake, Ninja and Emscripten instead of the container, set `CORE_DOCKER=0`.

`core/test/replays.txt` has what the lab was asked, and the hash it came to, which has to be the same in every build. A change to the rules changes the hashes, one to how land is made needs a new `generatorVersion` too, and one to what is in a save a new `saveVersion`. Each thing in a save lists what's in it once, in a `fields()` beside it, which saving, loading and hashing all go by (`core/src/fields.hpp`), and `core/src/save.cpp` has the rest, with what a save is refused for. The kinds of order are in `core/src/orders.hpp`, and `ORDERS` in `src/core.ts` has to say the same, or a test fails, as do `JOBS` and `DOING` with `core/src/sim.hpp`, and `THINGS` with `core/src/tiles.hpp`, and `TOOLS` with `core/src/tools.hpp`, which has the pickaxes, what each is made of and how long it lasts, and `RECIPES` with `core/src/recipes.hpp`, which has what else can be made, and `ROLES` with `core/src/orders.hpp`, and `NEEDS` with `core/src/needs.hpp`, which has what people need for themselves, such as sleep and food, and the ways to it. A `save` line has the checksum at the end of a save, so it changes with any of these: `npm run lab` prints the new lines. To keep them the same everywhere, the simulation uses whole numbers, its own random numbers, each worked out from the seed and the place it's for, and nothing whose order or size depends on the machine, such as `std::hash` or `size_t` in anything that's hashed or saved.

## License

[MIT](LICENSE)
