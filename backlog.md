# Backlog

What to do next on Under Rubble, in order, and nothing else. This is the only task list for this game. Four files, each for one thing:

- **[plan.md](plan.md)** is the design: what the game should be, what Dave has decided and what's still open. Read it first. It wins over anything here.
- **[scale.md](scale.md)** is what scale means here, what's been learned about it and what isn't known. Where it and the plan disagree, it wins. The tasks here were written before it, so check with Dave that one still fits before starting it.
- **This one** is tasks. Each says what to do and when it's done, and points to the plan for why.
- **[how-it-works.md](how-it-works.md)** is what's built and how well it does. Look things up there when changing something. How to build and run is in the [README](README.md).

## What to do now

- **Ask Dave, and don't pick for him.** He wants to be involved in the design. When something about how the game looks, plays or is put together isn't settled in the plan, ask as it comes up, before building it: say what the choice is, what each way would mean, and which you'd suggest. That goes for anything under "Still open", for a puzzle found halfway, and for when an item turns out to cost something it didn't say. A suggestion he hasn't answered isn't a decision. Details of the code that he'd never notice are Claude's to settle, and so is going ahead with what he has already agreed to.
- **Before starting anything, ask:** does it give people a better reason to choose, or something better to choose? If it only makes them better at being told, it can wait.
- **And does it scale?** Nothing new may go through everyone, every goal or the whole world. Look near by, and cache only what changes rarely.
- Start from `dev`, or from an open PR's branch if the item builds on it. `gh pr list` shows them.
- An item is about one PR. If it's too big, do the first part, and leave the rest here.
- To finish one, run every check, delete it here in the same PR, and open the PR into `dev`. Merging is Dave's.
- If it changes how something works, change `how-it-works.md` too.
- When Dave decides something about the design, write it in the plan the same day, as a decision. What Claude only suggests is marked as that. Don't put design here.
- Put what's worth fixing in Small things, and carry on. Keep that list short.

## Next

Of the features, food comes first. On 28 December 2026 Dave asked for more to do with food, no more grubs, and fruit that's worth less, so that food is a pressing need. On 29 December, after starving a few times, he put crops and then cooking and hunting ahead of the rest.

**First, tin and bronze.** Dave asked for a new mineral on 1 January 2027, so that miners dig faster once they're past copper, and put it at the top. Nothing new turns up now between copper, from 24 down, and iron, from 300. That it's tin, and the numbers, are Claude's suggestion:

- Tin is found from about 120 down. A bronze pickaxe takes copper and tin, digs rock in 55% of the time a stone one takes, where copper is 70% and iron 45%, and lasts 170 tiles.
- A pickaxe can only be made of one material and wood now (`core/src/tools.hpp`), so that has to change first. Steel, or anything else that's mixed, needs it too.
- **Bronze is smelted in a furnace, made of stone,** which burns coal. Dave settled that on 1 January 2027, and that there mustn't be too many. As they're rare, where they are is kept in a list, and nobody searches the land for one. How many there can be is limited by how many people are alive, as in the next point.
- **Limits on what's built, by how many people there are.** Dave asked for these on 1 January 2027. Any kind of thing can have one, beds as well as furnaces, set by a number beside the kind that's easy to change. The numbers aren't chosen: they're to be tuned by watching. There can always be at least one, and those begun count too.
- It changes the generator, so it needs a new `generatorVersion`.
- Done when miners make bronze pickaxes by themselves, and how deep mines get in 4 hours is compared with and without it, over 12 seeds with 20 people. Faster digging may not help much, as deep miners also spend long climbing and hauling.

**People spread too wide.** Dave finds it annoying (1 January 2027). In worlds with 20 people, builders had towers 1,100 to 7,700 columns from the chest after 4 hours, and with seed 2 a farmer was 37,000 away. Miners stay within about 100 now that the shaft no longer gets stuck. Find out first what sends someone so far, by following one of them. Done when nobody goes off for good while there's work and food near where they were, over 12 seeds.

**A page to run many people with comes next, before any more features.** Dave asked for it on 1 January 2027, before people arrive by themselves, as `/core.html` doesn't work for more than 5 to 10. The first part, everyone in a table by role and what they're at, is done. He agreed to the rest:

- **A list of people** under the table: a row each, with a role to pick, what they're at and for which job, and their worst need. Filters and sorting, and rows are chosen as files are: click, Shift for a range, drag, and Ctrl+A for all that's listed. No checkboxes, as there may be 2,500. It also shows who's in trouble: starving, stuck, or gave up on something. Done when someone in trouble among 1,000 is found in a few seconds, and the list still scrolls smoothly.
- **Choosing in the world,** by dragging a box with Shift, and giving any order to everyone chosen. Done when ten people can be sent to clear an area with one order.

**No more work on finding ways.** It's good enough. Only touch it if it stops an item here from working.

**Foundations come first now.** Dave asked for them on 30 December 2026, rather than more fixes on top of each other. Why is in "Small local tasks" in the plan. Builders and farmers work that way now, and tasks 1 and 2 carry on from there. Their order, and putting them ahead of cooking, are Claude's suggestion.

1. **Stores that people build. Don't start until Dave says so,** as he isn't ready for them (31 December 2026). People build as many as they need. `home` in the simulation is one point, and about 45 lines in five files go by it: where to unload, fetch and make things, where mines go in, and how far is too far. Each becomes the nearest store that has what's wanted, or room for it.
   - Ask Dave first: what a store costs, how much it holds, who decides where one goes, and whether what's in one can be used from another without carrying it. He wants bags to stay tight, and digging down forever not to be trivial.
   - Two PRs: many stores, with only the first one there, and then building them.
   - Done when `home` is gone, and a deep mine gets a store of its own because it saves walking.
2. **People arrive as the town can take them,** and not all at once. Ask Dave first how they join, and what the technology they have should change about how many can live there. Done when a run that starts with a few people grows to some hundreds without anyone placing them.

Ways come after building, in the same style: whoever uses one mends it, and what many use gets better. That isn't a task yet, as finding ways is good enough for now.

What was next before that. Go through it again with Dave, as some of it has changed:

3. **Cooking, and then hunting.** Cooked food is better than raw. Dave means to have grain milled and then baked, which makes it feed more people, and that has to be worked up to. Cooking could use coal, which miners bring, and needs no animals, so it can come first. The core has no animals yet, so hunting is several PRs: break it up when it's next, once Dave has settled what there is to hunt and who does it.
4. **Values to balance in a file of their own,** and not spread over the C++, so that they're easy to find and change. Dave asked for this on 28 December 2026. The numbers for crops move into it with the rest, as Dave put crops first on 29 December. It takes the numbers that are a matter of taste: needs and the ways to meet them, how long tiles take to dig, pickaxes, recipes, what a bag holds and how trees grow. What the rules count on stays in the C++, such as the kinds of tile and their order.
   - The core reads no files, so whoever starts a simulation passes the values in. Then the page and the lab can try others with no build. The checks that the compiler makes now, such as that every way to sleep helps, are made when they're read, with an error that says which value is wrong.
   - A run depends on them, so a save and a scenario have to say which they were made with, or they'd play back differently and not say why.
   - Done when changing how fast people tire in the file shows in `/core.html` without building the C++, and the same values still give the same hash in both builds.
5. **Fewer broken walls.** Dave asked for it on 28 December 2026. People go much further around before they dig through a wall. Now that's only 10 seconds (`mending` in `core/src/sim.cpp`). They still can when there's no other way, so that nobody is stuck. Done when a wall is only broken when going around would take minutes.
6. **Miners bring what's needed.** They choose for themselves already, and the busywork that kept a crowd digging is gone. What's left is that people with no role stop bringing things, which they still do when they unload and a builder is waiting (`Sim::wanted`), and that the page says when builders are waiting and nobody is mining. Done when stone homes get finished with a few miners, without telling anyone to gather, and don't with no miners.
7. **Draw `/core.html` with the prototype's art:** its tiles, light and digger (in `prototype/`: `looks.ts`, `textures.ts`, `light.ts`, `digger.ts` and `pose.ts`). Yellow squares make it hard to tell what's worth watching. Done when a crowd on screen looks like the prototype, and flat colors still show when zoomed far out.
8. **Making things better.** Once everyone has a bed, builders improve what's there, and miners weigh fetching more now against a better way to it, such as a shaft with ladders. Both go by the time it would save. Done when the same people choose differently in two different worlds, and the page can say why.
    - Dave settles what the first improvements are when this is near. Claude's suggestion is a place deep down with beds and a second chest, as trips to the chest take 40% of the crowd's time and a bed in a home is already the best sleep there is.

**Tools to try things with,** in `/core.html`, from Dave. Do one whenever it helps with an item above. Each is an order, so that a run still plays back to the same hash. What an order or the world needs to keep for one goes in its `fields()`:

- Edit the inventory: click a slot to change how many there are, add a material, or empty the bag.
- Say how many to `give`. Now it's always 10, or what there's room for. The form in the page and the lab's orders both take the number.
- Dig faster: divide how long every tile takes to dig, down to 1 tick, for the whole world.
- Keep the scenario when a C++ change reloads the page, to watch the same run under the new rules.

## Later: the game

These come after Next. Dave settles their order and numbers first.

What it should come to: **wood is only at the surface, and the best ore is deep.** Wood makes ladders and pickaxes, which get them deeper, to ore for better pickaxes. Going deeper makes the way home longer, so they dig rooms down there to sleep and work in. Every material needs a use, as now the chest only fills up.

**Making and tools**

1. **Pickaxes, each needed for the next.** Stone, copper and iron ones are made already, and wear out, but each is only faster than the last, and anyone can still dig anything by hand. What's missing is rock that needs a better one, such as copper for iron ore and iron for granite, and a miner who fetches or makes the one a job needs. It gives miners a reason to want one ore over another. Done when a few miners left with orders for deep ore work their way up to an iron one.
2. **More to find.** There's only coal, copper and iron, and coal is only for torches. Choose a few more, each at its own depth and each needed for something (see "Still open" in the plan). It changes the generator. Done when going deeper always gives a new reason to.

**Digging and places**

3. **Places in a mine.** Miners share a shaft with tunnels, but there are no rooms down there, and every mine looks alike. Done when a picture from the lab shows shafts, tunnels and rooms, and not all alike.
4. **Rooms that are for something.** A room can be built and recognized, but nothing says what it's for. It could go by what's in it, such as a bed or a second chest. Done when miners can be told to make one, and others find and use it.

**Living**

- **Hit points, and falls that take them.** Dave, 29 December 2026: a long fall takes some, and a longer one more. It can come later. In the prototype (`prototype/falls.ts`) there are 10, each tile past 4 takes one, and one comes back every 6 seconds. People must weigh a drop when they find a way, and towers have open doors and roofs high up. Someone climbing a bare wall falls if they're told to stop halfway, or the wall is dug away, and so does whoever is on what someone else takes back. Ask Dave for the numbers. Done when nobody takes a harmful drop if there's another way, and one who loses their last hit point dies.
5. **Curiosity.** People of the same role don't all want the same things, so two in the same spot may do different things, such as look into a cave.
6. **Loose piles.** What someone digs with no room for it is left lying there, and not lost. Miners can also drop what they carry, by an order that takes a material, and later by their own choice, such as to make room for something better. They don't pick up again what they've just dropped. Fruit and what the dead carried lie about already (`Pile` in `core/src/chunk.hpp`), and whoever walks there with room picks it up, or by an order. A pickaxe can't lie anywhere yet, so one is lost when its owner dies. So what's left is to let the rest lie, pickaxes too, to choose to drop, and to go and get what's seen lying. Done when nothing that's dug is lost, anyone can be told to drop something, and anyone with room who comes to a pile picks it up.

7. **More ways to live:** plumbing and elevators.

8. **Woods that live and die.** The design is under "Food, woods and losing" in the plan. Each stretch of columns where the generator can put a tree has an endless series of lives, worked out from the seed and the tick. Near people, fallen fruit left on earth under open sky can sprout. A spot that someone changes goes in a list, and goes back to the series when it's been left alone for long enough, an hour or more. Wood from trees that die waits for loose piles (6). Done when a wood nobody touches is still there after hours of play, with other trees in it, one that's cut bare comes back, and looking at either changes nothing.

**The game itself on the C++,** with the prototype's art, in place of the prototype. Then remove the prototype and its tests. Worlds it saved are dropped. `src/keeper.ts` keeps every order so that a run can be saved as a scenario, and they only ever grow, so the game shouldn't keep them. This is a milestone, to be broken into items when it's nearer.

**Taking control** of someone, letting go, and setting how they behave need controls in the game. This is a placeholder, to be broken up when it's nearer. It's step 4 in the plan.

**Managers** come once there are several roles to balance. They set what the player sets until then.

## Small things

Only what's worth fixing for its own sake. Rare failures at doing what they're told don't go here, unless they stop an item above.

- Nothing falls yet: a ladder, the chest and the top of a tree stay up when what holds them is dug.
- Someone starving walks past ripe grain that's still standing. They should harvest it, and with that it's food they can see. So does a hungry farmer on the way to a ripe field, who goes a long way for fruit first.
- With few wild patches near by, fields are planted slowly, as others take the first harvests from the chest to eat before farmers can plant more with them. In 1 of 6 seeds that's when most people starve.
- Pools, which the prototype has, wait until water moves. They fill caves across the edges of chunks, so they are the hardest thing to make in any order.
- A budget for searching in each tick, for when one does run long. Whoever is left over waits, and goes first in the next. Count it in tiles looked at and never in time, so that replays come out the same, and keep the line in saves.
- Before the first release, keep a copy of a saved world that can't be used, as the prototype does, and let a world be saved to a file.
- Under Works, the panel in `/core.html` counts only how tired someone is, and not the dark.
- `/core.html` doesn't show someone placing a tile until it's there, as it does for digging.
- When one order in a file is wrong, the lab only prints its usage. It should say which.
- CI keeps every version of the C++ tools image in the repo's packages, at about a gigabyte each. They're free for now, but old ones have to be deleted by hand.
