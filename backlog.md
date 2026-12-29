# Backlog

What's next for Under Rubble, in order. This is the only task list for this game. The reasons and the long-term design are in Dave's notes, `../plan-under-rubble.md`. Read that first. How to build and run is in the [README](README.md).

## We went off the rails, 24 December 2026

Dave stopped here. It had been fun 12 hours earlier, and by the end it wasn't. Read this before suggesting anything.

**What went wrong:**

- **No game got made.** After 24 sessions, about 93 million tokens and 62 PRs, miners dig, carry, place tiles and cut diagonal staircases. Most of the work went into how they find their way. Crafting, building and planting were always for later, after the engine.
- **Each feature costs its work times the crowd,** and is tuned by hand, so everything added slows it down. That's Dave's worry, not the number 100,000. Claude kept answering with the number, and then with pathfinding. It's still unsolved.
- **The backlog ran the project.** It's mostly Claude's notes to Claude. Each session obeyed it and added to it, and none asked whether it was getting closer to the game. A "start nothing" note at the top then had each new session stop and ask.
- **In the last session Claude changed the plan at nearly every message,** agreed with everything, asked for approval again and again, and built nothing. Dave had to pull each point out of it.

**What Dave said he wants:** crafting, building and planting, in a world with things for miners to do. Crafting can't be for nothing. Managers make no sense while there's nothing to manage. No more work on finding ways.

**On 26 December** Dave said what the core of the game is: single instructions, wrapped in goals, and those wrapped in broader ones, almost a small language for miners, so that many of them can work on something broad in a world that keeps changing. `build` is the first goal.

**On 28 December** Dave stopped again, worried that it was drifting, and it was: workers had got very good at doing what they're told, and nothing let them choose. What Dave settled is under "What drives everyone" in the plan: needs, then roles, in one society. **What isn't agreed** is the order under Next, which is Claude's proposal.

**Before starting anything, ask:** does it give workers a better reason to choose, or something better to choose? If it only makes them better at being told, it can wait.

## What to do now

- Start from `dev`, or from an open PR's branch if the item builds on it. `gh pr list` shows them.
- An item is about one PR. If it's too big, do the first part, and leave the rest here.
- To finish one, run every check, delete it here in the same PR, and open the PR into `dev`. Merging is Dave's.
- Put anything found along the way in Small things, and carry on.

## Where it is

- The C++ tooling is done: `core/` builds natively and to WebAssembly, and replays give the same hashes on arm64, x86 and in WebAssembly.
- The land is made in chunks from the seed, endless to both sides, with a floor. Digging and building change it. It ticks 20 times a second, with miners in it who walk, dig, unload and place what they carry by order, and dig towards what's buried by looking a little way ahead at a time, 12 tiles for now, though each miner has their own `sight` (`core/src/tunnel.cpp`). They give up when they stop getting closer. To walk or unload with no open way they make one the same way. Each step of a way says how it's made, and nothing works that out from where it goes (`How` in `core/src/paths.hpp`). What can be stood on and walked through is `stands` and `blocked`, there too. As well as digging steps, they place what they carry, under themselves to rise or turn around, or ahead to cross a drop. They rise only where steps cost more, as it fills in the way behind them (`closing` in `core/src/tunnel.cpp`). That lifts everyone standing there. With ladders they go straight up instead, and leave them there, open for anyone.
- With a ladder on them, they mend a way that's there before they dig a new one: a second search, through what's open, that can also place ladders and a few tiles to cross gaps (`mend` in `core/src/tunnel.cpp`). They look for one when they set off, when something is wrong with the way they're on, and every 64 steps closer. Without ladders they don't, as it was tried and made nothing better. The gaps are mostly where a way crosses a cave or someone else's staircase. Filling one with tiles closes the way they came by, so by their third trip nearly everyone was cut off. Two staircases that cross can't both be climbed without a ladder.
- A ladder is a tile that can be stood on, climbed and walked through. Miners use any that are there. An order to dig any part of one takes all of it down, as far as there's room for it, and `clear` leaves it, as it may be the way out. They keep up to 3 slots of ladders on a trip to make room, which leaves space for a pickaxe and what the next one takes, and leave them all in the chest when told to unload. `give` puts 10 of any material in a bag, from nowhere, for testing.
- What can be made to carry and place is a list of recipes (`core/src/recipes.hpp`), each from one or two materials: 10 ladders or 10 planks from 3 wood, a workbench from 20, a door from 6 planks, a bed from 10, a hatch from 4, and 4 torches from a wood and a coal. A `make` order follows one once, wherever they are, from what's on them, and does nothing without enough. Miners make ladders, planks and doors by themselves only for a goal. Planks are a solid tile, and are the last thing they'd use to build their way out. Pickaxes aren't in the list, as they're held (`core/src/tools.hpp`).
- Doors, beds and torches are things, and not tiles (`Thing` in `core/src/chunk.hpp`). They have a number and a line in `kinds` like any material, with a size, so a bag, the chest, recipes and orders take them. In the world each is listed by the chunk its bottom left is in, over tiles that stay empty, so anyone walks through. A door and a bed need a floor under all of them, and a torch needs a floor, or a wall beside or behind it (`Sim::holdsUp`). Digging any part of one, or what holds it up, takes it down, and it's lost if there's no room for it. `clear` leaves them. A door does nothing yet, and only looks open with someone in it. `src/things.ts` draws them.
- A wall can go behind a tile (`wall`), where there's open sky and something beside it to hold on to. Nothing takes one down again yet. A room is somewhere with solid tiles or doors all around, a wall behind all of it, a door, and at most 64 by 64 tiles in all (`Sim::roomAt` in `core/src/goals.cpp`). Nothing keeps rooms: they're worked out when asked for. `/core.html` lights up the one under the mouse, and says what's in it.
- **Goals** are jobs that say how the world should be, and not what to do (`core/src/goals.cpp`). Whenever someone comes to one, `Sim::nextStep` looks at the world and puts one step in front of it, which is a job like any other. So nobody keeps a plan, several can share a goal, and what others break is mended. They leave alone what others are seeing to (`claims`), and otherwise do the nearest first. They give up after 60 steps or so without getting further, and `/core.html` says what they couldn't get (`GaveUp` in `core/src/sim.hpp`). They may dig through what they're building, as Dave doesn't want that blocked, and mend it after. They'd rather go around, which counts as up to 200 ticks (`mending` in `core/src/sim.cpp`): without that, 1 home in 11 wasn't finished. `obtain` gets what a step needs: it makes it, fetches it from the chest, or gets what it's made from first, down to cutting a tree or digging earth. They see trees up to 128 columns away. With none in sight they walk away from the chest, and look again every 32 columns (`Sim::towardsTrees`), as Dave wants them to go looking and not know the whole map. An order to gather wood does the same, and wood for a pickaxe doesn't, as they can dig by hand. When they unload partway through a goal they keep up to 10 wood and 10 planks. With a home of earth each, 5 by 5 on the surface, and enough coal, 30 people have 24 to 28 homes standing after 30 minutes of play, and 100 have 62 to 87, with three seeds. Before this it was 13 to 16 and 31 to 34, and over half gave up for want of wood.
- What a goal wants is a short list in `core/src/goals.hpp`, and `nextStep` works from any of them. A want is something about a room, a thing that should be in it, or all of another goal. It can wait for what's before it in the list, and be one that they try for but can do without. `home` is three lines: what `build` wants, then a bed, then a torch. `house` is two floors, one goal for each: a `build` below, a `home` above it, and then a torch below. A new goal also needs a kind of order and of job. Of 1,440 homes, on the surface and 12 deep, with one to three miners and coal in the chest, 1,435 got made, and 4 had a ladder left inside.
- `build` is a room of a size, with whatever is there for its walls and a material for the rest. They dig it out, wall it in, put up ladders for what's high, put in a door and take the ladders down. When they need a ladder and have none, they take one they're done with from the room before they go for wood. On the side away from the door, whoever steps off the top of their own ladder takes it with them (`Sim::pullUp`). At the end, done or not, each takes back their own ladders from 6 tiles around, but for those on the only way from the door to the chest (`Sim::tidyUp`). Of 400 rooms, on the surface and up to 20 deep, with one to three miners, 396 to 399 got built, depending on which.
- **A hatch** is the way between two floors, which Dave chose on 28 December 2026. It's a tile that's stood on and climbed through, like a ladder, so finding ways needed nothing new. Its neighbors hold on to it like any solid tile, and to a room it's like a door: each floor is a room of its own. A ladder that goes up to one is meant to stay (`Sim::stays`), and any other in a goal comes down. In a `house` it's on the side away from the door. The size of a house is all of it, with a row between the floors, at least 3 by 5 (`Job::floor`). Goals can have a floor above and one below, so a third floor needs mostly a longer list. Of 640 houses, 4 by 5 and 6 by 7, on the surface and 12 deep, with one or three miners and coal in the chest, 629 came out exactly right. At least 4 of the other 11 were whole, with only a spare torch or a ladder left inside.
- **What's done stays whole.** Once someone finds a goal done, the simulation keeps it (`made` in `core/src/sim.hpp`), until its door is taken down. Everyone would rather go around its walls, floor and roof than through them, by up to 200 ticks, places nothing inside, and gathers nothing from it. Nobody is forbidden: an order to dig a wall still does. Of 750 homes, three for each crew of 1 to 6 miners, on the surface and 12 deep, all were whole at the end, and before this 579 were. Rooms made by single orders aren't kept, as no goal says what they are.
- When a bed or a torch is where a ladder has to go to mend a roof, they take it down, and put it back after.
- `gather` sends someone for a material in the ground, or wood, to bring 10 to the chest (`Sim::seek` in `core/src/sim.cpp`). They take the nearest they see, within their `sight`. With none in sight they dig down until they see some, or for earth go up to the surface. What counts is what's in the chest, so if they build with some on the way home, or take some out for a pickaxe, they go again. They leave alone what someone placed, what's part of a goal anyone is on, what holds up a tree or a thing, and what's within 3 tiles of the chest (`Sim::isLoose`). For stone or coal from the surface it mostly takes 1 to 2 minutes, and now and then 4 or 5.
- **Needs at the chest.** Someone with something to build gets only what takes no pickaxe, wood and earth. For the rest they go to the chest and wait there, however long it takes, until it's brought or others finish without it. The page says what they're waiting for, and `stop` frees them. Dave settled this on 27 December 2026: builders shouldn't start on mining and pickaxes. There's no list of needs: it's worked out from who is waiting there (`Sim::wanted`). Whoever comes to unload with nothing to build themselves takes one on, brings 10, and goes back to their own job, unless enough is already coming. So no role is kept on a miner yet, which the miner role under Next changes. Builders still never mine. Someone who stands idle by the chest doesn't help, and a crew who are all building can all end up waiting. Of 144 homes of earth, stone or planks, 5 by 5, on the surface and deeper, with one or three building, three others digging and no coal in the chest, 142 got made. Stone ones take 2 to 3 times as long as earth.
- **Needs** are a list (`core/src/needs.hpp`): how much of one presses, how much it slows work down, and the ways to meet it, each with how fast it eases and how far down it gets. How anyone sees to one is the same code for all (`core/src/needs.cpp`), and only the list and the kind of job, `sleep` or `eat`, know what it's about. How much there is of one is a level and the tick it was at. A way is one of a thing that only one can use, a tile of floor in a goal that's done, a tree with fruit on it, or wherever they are. Some are used up (`usedUp`), and are had all at once at the end or not at all. The last can always be had anywhere. With two needs pressing they see to the worse one first, and nobody stops one for the other. They weigh ways in time: how much of the need goes for each tick, with getting there and back. So a bed near by wins, and one very far away doesn't.
- **Sleep** is the first need. People press on for 10 minutes, work slower from 5 on, up to half as long again, and then put off what they're doing. Any way takes about a minute. A bed in a home leaves them rested, and a bed by itself, the floor of a home and the ground each leave them more tired than the one before. Nobody waits for a bed. Someone who's tired and has just unloaded takes one near by early, if it's better than what they'd get later (`attend`). Someone building gives up only the step they were on, and what they're waiting for at the chest is still brought. They sleep a second at a time, so they notice if the bed or the floor goes. A room put together by single orders doesn't count as a home, so a bed in it is only a bed by itself. Miners go around what a bed or a door stands on, as they do around homes: without that, most beds near the chest were soon gone.
- **Hunger** is the second need, and took no change to how anyone chooses but one: at the chest they now consider every need that slows them, and not only the worst. People press on for 7 and a half minutes. Fruit takes 15 seconds, and grubs, which are found anywhere, over 20, and leave them hungrier. Fruit is worth going about 50 tiles for, so whoever is deep down eats grubs. How long all this takes, and grubs themselves, are Claude's first guesses.
- **Fruit** is a tile in the crown of a tree, in the same place in each. One meal uses it up, and it's back in 5 to 7 minutes (`fruitIn` in `core/src/trees.hpp`), as is the first on a tree that has just grown. Someone living on fruit needs about one tree. It isn't carried yet. Whoever cuts trees doesn't care if there's fruit on them. This is a stand-in: see trees that live and die, under Later.
- **Beds pay off.** These figures are from before hunger. With 8 digging shafts by their beds for 40 minutes, over 24 seeds, those with beds out in the open kept about 5% more of what they dug and cleared about 8% more, and did better in 20 to 24 of them. With beds as good as those in a home it was 6 to 8% and nearly 10%. In the crowd below, 100 tiles down, beds on the surface (`npm run report -- --beds`) get 7% more to the chest. Of 320 homes and houses, half of them by people who started out tired, all got made.
- **Light** is about a place, and isn't a need. Dave went along with that on 28 December 2026, and chose only lit or dark for now. A tile is lit within 8 open tiles of a torch or open sky, and nothing keeps it: it's worked out when someone starts to work there (`isLit` in `core/src/light.cpp`). In the dark, work takes half as long again. Making a way doesn't, as nobody lights those, so it would only be a cost with nothing to choose.
- Someone told to dig or clear puts up a torch when they're in the dark and it would save them 2 seconds or more, going by what they've been told to dig near there (`Sim::lightUp`). They make torches from wood and coal on them, but not from the wood for their next pickaxe, and take some, or a coal, from the chest. Those who are building don't, as the torch they carry is for the goal. `/core.html` draws what's lit, by the same rule (`src/light.ts`).
- Rock is slow by hand. Miners make pickaxes, which wear out, from 2 wood and 3 stone, copper or iron (`core/src/tools.hpp`), and go up for wood when they've none. Copper and iron need a workbench within 4 tiles. It's 20 wood, and a tile, `bench`, like a ladder is. When there's ore on them or in the chest they gather the wood and make one, and carry it. When their pickaxe breaks they put it down, make the next one at it and pick it up again (`Sim::craft`). One placed by an order stays, for anyone. Dave likes carrying a bench along, but doesn't want it to make things too easy, so it has to cost a decent amount and what's made at it has to keep needing wood from the surface.
- A tree is a trunk with a crown of 8 leaves, always the same shape (`core/src/trees.hpp`), and trees are at least 3 apart, so none share leaves. Leaves are walked through and built in, and give nothing. Cutting the trunk brings the leaves down with it, and none, one or two saplings, 1.1 on average, which are carried and put in the chest. A sapling goes on earth under open sky, at least 3 columns from any other tree, by an order or by a miner who has just cut a tree, who plants all they have there and nearby (`Sim::replant`). It grows in 3 to 5 minutes (`growsIn` in `core/src/trees.hpp`), and the tree is its planter's. Until then it costs nothing: it's in a list by the tick it grows (`Plant` in `core/src/sim.hpp`). With something in its way it tries again every 30 seconds. Cut early, or with the earth dug from under it, it's given back.
- **Wood lasts if they aren't too many** (25 December 2026). With 20 miners it keeps coming for at least an hour, though they cut most trees soon after they grow. With 5 the wood grows back to 30 or 40 trees near the chest, and with 60 there's hardly ever one standing. They plant by themselves, so 20 miners make over twice the pickaxes they did and dig 40% more.
- The world has one main chest, where the first miner starts, with room for everything. Someone who comes to a tile they've no room for goes there first, then walks back and carries on. Any job can be put off like that for something needed first, to any depth, and giving up on what was needed gives up on the job too (`putOff` and `giveUpNeed` in `core/src/sim.hpp`). On the way there, what they've no room for is lost. If they can't get there, they give up on the tile too.
- Step 1, the core, is done. `/core.html` runs the simulation in a web worker, `src/core-worker.ts`, and shows any part of the world. It's sent only the chunks on screen, and only when they change (`src/watch.ts`), and looking never makes or keeps anything in the simulation. Each chunk lists who is in it (`core/src/presence.hpp`), so everyone on screen is drawn, with the chest. The panel beside it gives anyone any order, from buttons made from `ORDERS` in `src/core.ts` (`src/order-form.ts`), so a new kind shows up there by itself. Most kinds share a button, by the groups in `src/core-page.ts`: a new goal belongs under build, and a single step under steps, so that the bar stays short. It can pause, go on a tick at a time, and play faster, up to as fast as it goes, and draws the chosen miner's jobs and path (`src/plan.ts`, from `sim_plan`), and can follow them (`src/miner-panel.ts` is the panel about them). Their bag is drawn as its slots, and what's in the main chest by material (`src/slots.ts`, from `sim_carried` and `sim_chest`).
- The kinds of order, and what each takes, are defined in `core/src/orders.hpp`. A new one goes there, in `ORDERS` in `src/core.ts`, and in `Sim::obey`, and the tests or the compiler say so if one is missed. Each says there whether it takes a miner, a tile, a material and a size. `Sim::preview` says what would come of one without giving it: why it would be refused (`Refusal`, there too), and where the door would go. `/core.html` asks it about the order that's held, and draws all of what would be cleared or built, in red with the reason if it can't be (`src/preview.ts`). The largest is 64 by 64 for both, which six miners build in one to two hours of play. `clear` digs out a rectangle, which can be a shaft, a level tunnel or a room, a row at a time from the top, so that there's always a floor to stand on (`Job` in `core/src/sim.hpp`). Where there's a cave under the last row, they place the floor that's missing (`holeUnder` and `aim` in `core/src/sim.cpp`). With nothing to place they come back for it at the end, and if they still have nothing, take tiles from the walls or a low roof. On a trip to the chest from the middle of a room they keep a few tiles for it. They build in what they've cleared only when there's no other way home, and then go over the room again.
- A world can be saved and carried on in either build, with `save` and `load` in `src/core.ts`. `/core.html` keeps one in the browser and carries on with it (`src/keeper.ts`), saved every 10 seconds and when the page is hidden or paused. It's saved in parts, so only the chunks that changed are written again. The game can use the same file. What's in each thing is listed once, in its `fields()`, for saving, loading and hashing (`core/src/fields.hpp`).
- `npm run report` says whether a change made miners better. It has the crowd in `src/busywork.ts` dig in WebAssembly, and gives their orders to `lab report`, which counts what they do from outside the simulation (`Watcher` in `core/lab/report.hpp`).
- A run in `/core.html` can be saved as a scenario, a JSON file of the seed and every order (`src/scenario.ts`, with its schema made from `ORDERS`), and played back there or in the lab, with `npm run scenario`, to the same hash. After a change to the rules an old one comes to a different hash, and says so. One with a kind of order that's gone is refused.
- The game itself is still the TypeScript prototype, in `prototype/` with its tests, and doesn't use the C++. `src/main.ts` is what puts it in the release. Its rules and tests are there to learn from. Build nothing more on it.

## Next

**No more work on finding ways.** It's good enough. Only touch it if it stops an item here from working.

1. **Roles, starting with builders who choose.** A role is an entry in a list too: what it cares about, and for each, how to tell how much it's needed and which goal sees to it. Choosing between them is the same code for every role, and a manager can later change how much each counts. A role is set on someone once, by an order, and stays until it's changed. A goal belongs to the society, and any builder can take on part of it, which covers joining in without a crew. The society keeps count of its people and its beds. With nothing ordered, a builder mends a finished home that's been broken into, or helps with one that's unfinished, or else starts one if there are fewer beds than people, on a spot they pick. Done when ten builders given no other orders make a bed for everyone, and then stop, and a hole dug in a finished house gets closed with no order to.
2. **Miners who choose,** the test of whether roles are a system: a second entry, and no change to how anyone chooses. If it takes one, fix that first. Goals will have to want things that aren't about a room, such as stone in the chest. They bring what builders are waiting for, or else what the chest is shortest of, until told otherwise. Builders never mine. The page says when builders are waiting and nobody is mining. What's needed is a running total, in place of `Sim::wanted`, which goes through everyone. Done when stone homes get finished with a few miners and no order to gather, and don't with none.
3. **Making things better,** the first real choice. Once everyone has a bed, builders improve what's there. Miners weigh fetching more now against a better way to it, such as a shaft with ladders. Both go by the time it would save. Dave settles what the first improvements are. Done when the same people choose differently in two different worlds, and the page can say why.
4. **Crops and farmers.** Crops are planted, grown and harvested, as saplings are, and are a better way to meet hunger than fruit. Farmers are a third role. Hunting and cooking come later. Done when too few farmers slows everyone down, and more of them fixes it.

These are Dave's from before. Take one when it helps with the above:

5. **Tools to try things with,** in `/core.html`. Each is an order, so that a run still plays back to the same hash. What an order or the world needs to keep for one goes in its `fields()`:
   - Edit the inventory: click a slot to change how many there are, add a material, or empty the bag.
   - Say how many to `give`. Now it's always 10, or what there's room for. The form in the page and the lab's orders both take the number.
   - Dig faster: divide how long every tile takes to dig, down to 1 tick, for the whole world.
   - Keep the scenario when a C++ change reloads the page, to watch the same run under the new rules.
6. **Values to balance in a file of their own,** and not spread over the C++, so that they're easy to find and change. Dave asked for this on 28 December 2026. It takes the numbers that are a matter of taste: needs and the ways to meet them, how long tiles take to dig, pickaxes, recipes, what a bag holds and how trees grow. What the rules count on stays in the C++, such as the kinds of tile and their order.
   - The core reads no files, so whoever starts a simulation passes the values in. Then the page and the lab can try others with no build. The checks that the compiler makes now, such as that every way to sleep helps, are made when they're read, with an error that says which value is wrong.
   - A run depends on them, so a save and a scenario have to say which they were made with, or they'd play back differently and not say why.
   - Done when changing how fast people tire in the file shows in `/core.html` without building the C++, and the same values still give the same hash in both builds.
7. **Draw `/core.html` with the prototype's art:** its tiles, light and digger (in `prototype/`: `looks.ts`, `textures.ts`, `light.ts`, `digger.ts` and `pose.ts`). Yellow squares make it hard to tell what's worth watching. Done when a crowd on screen looks like the prototype, and flat colors still show when zoomed far out.
8. **The game itself on the C++,** with that drawing, in place of the prototype. Then remove the prototype and its tests. Dave decides first what happens to worlds it saved. There has been no release, so dropping them may be fine. Break this into smaller items first.

## Later: the game

These come after Next. Dave settles their order and numbers first.

What it should come to: **wood is only at the surface, and the best ore is deep.** Wood makes ladders and pickaxes, which get them deeper, to ore for better pickaxes. Going deeper makes the way home longer, so they dig rooms down there to sleep and work in. Every material needs a use, as now the chest only fills up.

**Making and tools**

1. **Getting what a job needs.** Goals do this already (`obtain`), and the simple jobs don't. Someone digging a shaft works out how many ladders it needs, and takes wood from the chest if there is any, or else cuts a tree. With none in reach they cut steps, so nobody is stuck for want of wood. Tools and torches would work the same way, so keep it general. Done when a miner told only to clear a deep shaft comes back up it on ladders they made, and one in a land with no trees still gets out.
2. **Pickaxes, each needed for the next.** Now anyone digs anything by hand. The prototype's chain is a start: bare hands dig earth and trees, a wooden one (4 wood) stone, coal and copper, a copper one (2 wood, 5 copper) iron, and an iron one (2 wood, 5 iron) granite, each faster than the last. A miner fetches or makes the one a job needs. Done when a few miners left with orders for deep ore work their way up to an iron one.
3. **More to find.** There's only coal, copper and iron, and coal is only for torches. Choose a few more, each at its own depth and each needed for something (see "To decide"). It changes the generator. Done when going deeper always gives a new reason to.

**Digging and places**

4. **Digging with a plan.** A crowd left digging makes a mesh, with no places in it. Have them share main shafts with ladders, dig level tunnels off them, and turn off for ore they see. It builds on mending ways, which needs ladders. Done when a picture from the lab shows shafts, tunnels and rooms, and not all alike.
5. **Rooms that are for something.** A room can be built and recognized, but nothing says what it's for. It could go by what's in it, such as a bed or a second chest. Done when miners can be told to make one, and others find and use it.

**Living**

6. **Curiosity.** People of the same role don't all want the same things, so two in the same spot may do different things, such as look into a cave.
7. **Loose piles.** What someone digs with no room for it is left lying there, and not lost. Miners can also drop what they carry, by an order that takes a material, and later by their own choice, such as to make room for something better. They don't pick up again what they've just dropped. A pile is an object listed by its chunk, and not a layer of tiles: a place, and how many of what. It falls when what's under it is dug. Building where one lies mustn't leave anyone stuck, so it's pushed up or picked up. Done when nothing that's dug is lost, anyone can be told to drop something, and anyone with room who comes to a pile picks it up.

8. **More ways to live:** hunting and cooking, plumbing, elevators, and dying of hunger or no sleep.

9. **Trees that live and die, and fruit that falls.** What's there now is a stand-in that Claude chose without asking: one fruit in each crown, eaten from the foot of the tree however high it is, trees that stand for ever, and saplings as an item of their own. Take it together with loose piles (7), as fruit and wood on the ground need most of that.
   - **What Dave said,** on 28 December 2026:
     - Trees have a life cycle that ends in death. What they're made of falls then, and they replant themselves if nobody collects it.
     - Fruit falls, and more of it falls when a tree is chopped.
     - A tree makes more fruit than it takes to replace it, so that woods can be kept alive. Longer walks for it are fine. More kinds of food are coming, so fruit needn't feed everyone.
     - Nobody climbs trees, but they might use ladders to get to fruit.
     - Perhaps fruit is what gets planted, in place of saplings. Dave asked it as a question, and Claude agreed: each one is then either eaten or planted, and there's one item and not two.
   - **Claude's suggestions, not agreed:** a sapling is only the first stage of a tree, and not something to carry. Fruit left on earth under open sky sprouts by the rules in `Sim::canGrow`, often enough that a wood comes back once it's left alone, even if every fruit that was picked up got eaten.
   - **Ask Dave first:** whether whoever cuts a tree always plants one, as they do now (`Sim::replant`), or a hungry one may eat it. How long a tree lives, and what its stages are. Whether fruit rots, and whether it's carried and kept in the chest. Whether fruit in the crown can only be had with a ladder or once it falls. Whether grubs stay: with them, running out of fruit hardly matters, but without them every need no longer has a way that can be had anywhere, which `needs.hpp` checks and choosing counts on.
   - **Look out for:** the land is endless and made from the seed when first looked at, and looking mustn't change anything. So the trees that were there from the start can't each be in a list by the tick they die, as planted ones are by the tick they grow (`plants` and `bearing` in `core/src/sim.hpp`). How old those are has to be worked out some other way, and what happened to them while nobody was near has to come out the same whoever looks, and when.
   - **What it touches:** `core/src/trees.hpp` has the numbers. `fell`, `replant`, `growTrees` and `bearFruit` are in `core/src/sim.cpp`. `fruitOn`, `useUp` and `Way::Where::tree` are how fruit is eaten now, in `core/src/needs.cpp`. `core/lab/report.hpp` counts saplings, and its test checks that every tile is accounted for.
   - Done when a wood that nobody touches is still there after hours of play, with trees that have died and others that have come up, one that's cut bare comes back once it's left alone, and a chopped tree drops fruit that someone else can pick up.

**Managers** come once there are several roles to balance. They set what the player sets until then.

## How it's going

`npm run report` prints these again after a change, for the crowd that `src/busywork.ts` keeps digging, with pictures of what they made. These are from 28 December 2026, since they get hungry, with no beds. Before hunger and the dark they dug 52664 tiles, with 19293 in the chest, and before they slept 61691, with 22207. The ones with ladders below are from the day before, when there were no pickaxes yet. Replace them when a change makes a difference that's meant to last.

```
20 miners, 20 minutes of play                 seed 1    seed 2    seed 3    seed 4       all
time on trips to the chest and back            41.9%     39.4%     37.9%     41.6%     40.2%
  going home                                   27.3%     29.8%     27.6%     29.0%     28.5%
  coming back                                  14.6%      9.6%     10.3%     12.6%     11.8%
time on trips for wood                          8.5%      8.6%     11.1%      6.7%      8.7%
time working                                   25.6%     26.3%     26.9%     27.7%     26.6%
time asleep                                    13.0%     13.5%     12.7%     13.1%     13.1%
time eating                                     7.6%      7.8%      7.9%      7.7%      7.8%
time going to where they sleep or eat           0.1%      0.1%      0.0%      0.0%      0.1%
time with nothing to do                         3.2%      4.4%      3.4%      3.3%      3.5%

of the time going home, digging                64.9%     69.7%     63.5%     66.3%     66.2%
  moving                                       26.3%     21.6%     25.9%     25.0%     24.6%
  placing                                       6.5%      6.1%      8.1%      6.5%      6.8%

trips home                                       118        96        89       108       411
  by a way already open                         2.5%      0.0%      2.2%      0.0%      1.2%
  by mending one, with 10 tiles or fewer        6.8%      9.4%      6.7%      4.6%      6.8%
  given up on                                   0.0%      0.0%      0.0%      0.0%      0.0%
tiles dug on each                               30.7      43.2      37.4      31.5      35.3
tiles placed on each                            15.7      18.2      27.0      19.0      19.6

tiles dug                                      10822     11161     10131     10749     42863
  on the way home                              35.8%     42.1%     35.6%     34.6%     37.1%
  lost                                         18.1%     22.7%     13.4%     17.5%     18.0%
pickaxes made                                    116       109       107       130       462
workbenches made                                  11         8        11         6        36
saplings brought down                            139       121       126        99       485
saplings planted                                 132       116       123        96       467
trees within 160 tiles at the end                 26        22        13        10        71
tiles in the chest                              4480      4022      3450      4166     16118

average tick, in ms                           0.0024    0.0022    0.0025    0.0024    0.0024
worst tick, in ms                               0.26      0.52      0.12      0.22      0.52
```

- **With ladders,** from `npm run report -- --ladders`, which gives everyone ten every 2 minutes, it's another game. It's what to expect once they make them by themselves. All four seeds together, before and after they learned to mend:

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
- Why does someone go back? Decided so far: a full bag, which is done, then wood, which is only at the surface, and sleep. Food is only on the surface as fruit, and isn't a reason yet, as grubs are everywhere. Sharing with others is still open.
- Which new materials are there, how deep, and what is each for? Coal is for torches, as in the prototype, and could be for smelting ore too. Needed for the game.
- Are the numbers for sleep and hunger right? How fast people tire, how much slower they work, and how much better each way to sleep is are first guesses, all in `core/src/needs.hpp`. Dave settled only that each way is better than the next.
- Do they die with no food or sleep at all? Dave said maybe.
- What does someone with no role do: wait for one, or get on with something small?
- Who looks after the wood? Builders cut their own trees, and a crowd has to walk further and further for them. It could be a role of its own, or a farmer's.
- The one chest is temporary, Dave said on 28 December 2026. What comes next is open. With it, a deep miner spends most of their time walking. Is that the reason for a second chest, for someone whose job is hauling, or for carts? Ways are mended now, for those with ladders, and trips still take 57% of their time.
- How should the land feel to explore? The caves are small pockets, as in the prototype, all the way down. Bigger caverns, long tunnels, or places with a character of their own would each be a change to the generator.
- After the first release, what happens to a world when the generator changes: keep the old generators, or remake what nobody has touched? `changedBy` says which tiles those are.
- Who changed a tile that nobody touched directly? A tree is its planter's, and what comes down with a tree is marked as whoever cut it. Suggested for the rest: a roof that comes down is marked as whoever set it off, and a reserved number stands for the world itself, as 0 has to keep meaning untouched. Needed before anything falls or flows.
- How are goals written? Dave settled the idea: instructions, wrapped in goals, wrapped in broader ones. `build` and `home` are lists of what should be so, checked against the world at each step. Still open: whether a player writes one or picks from a list, and how a miner's own wants ("if hungry, eat") are put in order with the goals they're given. On 28 December Dave settled that needs come first when they press. Also open: what a goal can want is only ever about a room so far, and a farm or a path will need more.
- What does taking control of a manager mean? Not needed until step 4.

## Small things

- A bed far down is worth more than one on the surface to those who work there, and nobody knows to build one there. Improving things, under Next, could see to it.
- Whoever finds the fruit gone when they get to a tree eats grubs there, even with another tree close by.
- Someone asleep on the ground is in the way of a tile being placed where they lie. Whoever is placing it waits a little and then gives up on that step.
- Builders work in the dark until the torch of their home is up, which comes last.
- Under Works, the panel in `/core.html` counts only how tired someone is, and not the dark.
- Someone with nothing to do stays up until they have to sleep, even beside a free bed.

- A stone home 5 by 5 is given up on in seed 2 at x -9, with its top 23 below the surface, after too many steps without getting further, with one builder or three.
- Someone sent to `gather` what's far down, such as granite, makes many trips to empty their bag on the way, and gives up after 20 in a row that brought none.
- About 1 home in 6 made on the surface still has a ladder near it that isn't needed, mostly taller ones, and those made by several miners. Of 5 by 5 ones made by one miner it's 4 in 60. Deep down it's more. They leave one where they've no open way back to it. Ladders further off, such as on the way to a tree, are never taken back.
- A miner tidying up can't tell a ladder they were ordered to place from their own, and takes it if it's within 6 tiles of the home.
- Two miners told to `clear` the same room can go on for ever, each digging out the floor the other places: seed 100, a room 8 by 3 at -14, -14, before anyone digs. `build` digs its own rooms, so it doesn't.
- About 1 home in 300 isn't finished, nearly all of them 12 deep and tall, 5 by 5 or 8 by 7. Most are given up on after too many steps without getting further.
- Large homes are given up on more often deep down: of three 64 by 64 with six miners, all got made on the surface, and one 70 deep. Of three 40 by 8 with four miners 25 deep, two did.
- A run saved from `/core.html` while someone is changing the C++ may not play back to its hash, as the dev server rebuilds from the working tree and the page carries on under the new rules. The orders are still good for seeing what went wrong.
- Several who make a home together each make a bed, so there is about one to spare for every four homes. In a house it can be a torch, which goes up as a second one.
- With others digging close by on all sides and hauling, a house that's done can still be broken into: of 60, 3 with 6 miners on the surface, 6 with it 12 deep, and 17 of 59 with 20 miners. Nobody mends it after, unless they're told to make it again. In the page's crowd of 20, 8 of 40 houses were, within two and a half minutes of being done. Whoever built it can do it too: one went in through the roof to get to bed. Dave settled this on 28 December 2026: walls get no more protection than they have, as builders will mend them once there are roles (see Next).
- Miners don't go around harder rock, and don't plan ahead well. Dave expects that at this stage. They plan as if they always had a stone pickaxe, as planning by hand had them give up in a pit (`digging` in `Sim::look`). The crowd in `/core.html` is also ordered to dig straight staircases, whatever the rock.
- A world kept in the browser that's damaged or from another version is replaced by a new one. Before the first release, keep a copy of it, as the prototype does, and let a world be saved to a file.
- `src/keeper.ts` also keeps every order, so that a run in `/core.html` can still be saved as a scenario. They only ever grow, so the game shouldn't keep them.
- Someone else on their way through, or a miner's own next trip, may build in a room that's been cleared.
- About 1 tunnel in 2,400, where most of it is cave, still ends up with holes in its floor. Seed 191, a tunnel 50 long and 1 tall from x -20, 40 below the chest, has 8.
- A ladder stays up when what it's fixed to is dug.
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
