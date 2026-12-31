# Under Rubble

A swarm of miners who build a world underground, like automata. You start as one, then there are two, then many. Each is run by ordinary game AI, and you choose how closely to steer: one miner, how a miner behaves, or a manager with a goal. The fun is in seeing an unpredictable world get built.

It is a slow burn both ways: a game to play over months, and one that goes a long way in development before its first release. There's no relic and no ending.

## Principles

1. **The first session gives a taste of the whole idea.** You steer one person, find a second, give them a behavior, and see them do something you didn't expect.
2. **No built-in limit on the size of the world.**
3. **Hundreds of thousands of people is the long-term target, and millions if it can be done,** reached in rounds. Dave knows the computing may set the limit.
4. **You can take control of anyone, at any time.** So everyone always has an identity, a place and a job, however cheaply they're simulated.
5. **Scale is always kept in mind.** What anyone does may cost what's near them, and never what's in the whole world. Dave, 29 December 2026.
6. **Built to extend.** Materials, jobs, needs, buildings and behaviors are data and separate modules, not special cases in the core.

| | Round one | Next | Long term |
|---|---|---|---|
| People | 1,000 | 10,000 | hundreds of thousands, maybe millions |
| World, in tiles | 16,384×4,096 | several times wider | grows as it's explored |

Build for the current round, and stress test at ten times its size. Leave room for the big goals in the data and in the boundaries between parts, but don't build a feature before a round needs it.

## Where it is

This file is the design: what the game should be, what's decided and what's still open. The next tasks are in [the backlog](backlog.md), and what's built is in [how-it-works.md](how-it-works.md). [scale.md](scale.md) is about reaching a million people and beyond. It's newer than this file, and wins where the two disagree. The C++ tools are set up, in `core/`.

The game in the repo is still a prototype in TypeScript: one miner who digs, builds and makes tools by tapping, with water, light, day and night, and creatures. Its rules, tests, bot and art are there to learn from. Build nothing more on it.

## What drives everyone

Dave settled this on 28 December 2026. It should be much like real life.

- **Their own needs come first.** Hungry, they go for food. Tired, they go to bed. There are poor ways and good ways to do both: fruit that's just picked, or meat that someone hunted and cooked; the ground, a house, or a bed in a house. Tired or hungry people work badly, and with no food they die.
- **Then their role.** Someone fed and rested does what their role is for. A builder doesn't build a house, they build houses. They look at what the community needs, and once everyone has somewhere to sleep they improve things: better houses, and in time plumbing or elevators, which make it easier for others to see to their needs. A miner goes after particular ores, or makes better paths to them. A farmer plants and harvests.
- **Nobody does another role's work.** If nobody mines, no stone houses get built, and that's the player's to fix, by making someone a miner.
- **Someone with no role** is idle, but for sleeping, eating and gathering food to eat.
- **The player sets the roles** early in the game. Later, managers do, from goals of their own.
- **One society for now,** managed as one. Several communities can be talked about later. The one main chest is a temporary limit.

Claude's proposals for how that works, which Dave hasn't agreed to one by one:

- **Goals belong to the society,** not to one worker's queue, and people take on parts of them. So one role's goal can be the reason for another's work, a manager has something to manage, and anyone can be asked why they're doing something: "widening the shaft, for stone, for a house".
- **Time is what choices are weighed in.** How much of people's time would this save, for the work it takes? Being tired, hungry, far away or kept waiting all waste time, so houses, paths, farms and elevators can be compared.
- **A poor way to sleep is always there,** the ground. Food has none in the end: see below.

To have a chance at that many people:

- **Cache what changes rarely, and not what changes often.** Dave, 30 December 2026. So no running totals of people or food, which Claude had suggested here.
- **People choose rarely:** when they finish something, or a need presses.
- **Hunger and tiredness are a start and a rate,** like everything else that carries on by itself, and not counted up each tick.
- **They mustn't all run at the same thing,** so what's already being seen to counts for less.

## Small local tasks

The direction from Dave on 30 December 2026, for building first, and then ways and farming.

What Dave said:

- **People do small tasks, read from the world around them, that add up to a common goal.** They don't share out work. He expects sharing to blow up with scale.
- **Too much is centered on the chest.** One chest and tight bags were there to make a challenge, and to keep digging down forever from being trivial. They weren't meant to be the middle of everything.
- **A settlement has to encourage itself,** or it gets too dispersed.
- **Any number of people can be in the same tile.** They can already. Only a solid tile can't be placed where someone is.
- **Foundations come before features:** architecture, scale and models to grow on, for a game that grows over months.

- **A builder builds.** They don't care whether anyone needs a bed. Coordination is the problem, and termites are where we want to be.
- **Several towns are fine,** put together by people who are scattered, and growing into each other in the end. Only too much scattering isn't.
- **They do what they can with what's at hand,** and don't go off for something while there's work that needs none of it.
- **Everyone starts in one place.**
- **No tool to judge a town by.** He doesn't think it's needed.

Builders work that way since the same day. See "Builders build" in [how-it-works.md](how-it-works.md).

What Claude suggests, which Dave hasn't settled:

- What belongs in a spot follows from the seed and the place, as the shape of a tower does now. So a builder sees what's missing near by and does the next bit, and nobody keeps a plan or a list.
- Whoever is about to do something leaves a mark on that patch of land for a few seconds, so that two don't fetch for the same tile.
- People stay together because it saves time: they build beside what's built, finish what's started first, and start somewhere new only when it's clearly worth it. How strong that pull is is a number to tune.
- Stores are built, cost materials and hold only so much. That keeps going deep a challenge with no center. What one costs and holds is Dave's.
- People arrive as beds and food allow, so that a town grows and isn't dropped in whole. How they join is still open.

Why, from a run of Dave's before that, with 1,000 people, a third of them farmers, where 267 died in 30 minutes and there were 15 beds: 322 of 334 builders had nothing to do after 2 minutes, and only 2 to 8 homes were ever under way. With 100 people it was about 5 too. A tower gets one floor at a time, a small floor gets one builder (`roomToShare` in `core/src/roles.cpp`), and everyone looks outward from the chest for the next one. Starting near the chest didn't help: more of them starved, and sooner.

## Food, woods and losing

Settled with Dave on 28 December 2026. The numbers are first guesses.

- **This is a game you can lose.** That's a possibility, and not what the game is about. If you mess up, there's no way out that's always there. So grubs, which can be found anywhere, go as soon as food can be carried and hungry people go looking for it, and starving kills right after that.
- **Losing is dying,** and not being stuck. Work slows, people die, and when the last one does, the game is over. Fewer people need less, so a colony can crash and come back.
- **The dead leave what they carried** where they fell, for anyone else to gather. Dave, 28 December 2026.
- **Grain gets better as people learn to use it.** They'll mill it and bake it, which makes it feed more, and that takes a tech tree for them to work through. How many a town can feed grows with that, and the town with it, so a huge crowd starving on raw grain may be no issue. Dave, 30 December 2026.
- **It should feel like your fault.** You can see it coming, such as how long the food will last.
- **People think ahead about food.** Someone far from any, with none on them, sets off before they're starving, early enough to get there, as a person would. Dave, 28 December 2026.
- **The start is dangerous, and safety is earned.** Once a colony gets going it builds up a big buffer and is hard to lose. A buffer is time, and growing uses it up, so overreaching is still your choice. Later you lose a part, such as a deep outpost that nobody feeds.
- **Nothing attacks the buffer to keep it tense:** no rot, raids or blights. If food makes everything too easy, limit what a chest holds first. In a safe colony the pull is wanting something, such as better homes or deeper ore.
- **Food is a pressing need.** Dave asked for that later the same day: more ways to get food, no grubs, and fruit that's worth less. So people think about food early and often, and better food is worth working for.
- **Fruit is one item, to eat, plant or carry,** in place of saplings. It's a poor food that only has to carry the early game: a tree feeds about half a person, which is Claude's first guess. Crops build the big buffer, and getting to them before the woods give out is the first real thing to win or lose. Cooking and hunting come after crops.
- **Crops and farmers,** settled with Dave on 29 December 2026. The numbers are first guesses.
  - One new crop, such as grain, is both the food and the seed. The first seed comes from wild plants on the surface.
  - Fields go on level earth under open sky, just past the towers, so they compete with houses and woods for the land near the chest.
  - One farmer feeds about 5 people, and a column of crop about 2.
  - Farmers only plant and harvest. In between it grows by itself.
  - A field is harvested when all of it is ripe, planted again in the same visit, and the rest goes to the chest in one trip. Dave, 30 December 2026.
  - The town goes around fields. One stays where it is, and towers go up beyond it, so no food is lost to building. Dave, 30 December 2026.
  - A field that farmers make is 4 to 8 columns wide, which differs by place, as towers do. Dave, 30 December 2026.
  - Farmers add fields until there's enough for everyone and a quarter more, so that a steady town slowly fills its chest, and growing fast still uses it up. Dave, 30 December 2026. The quarter is a first guess.
  - Food comes before trees. They plant trees only when no field is ripe or missing. Dave, 30 December 2026.
  - They only plant trees, and whoever needs wood cuts it. They keep about as many near the chest as the land began with, in gaps that no tower or field needs, nearest first, and not in a grove. Dave, 30 December 2026.
  - Farmers count a column as feeding 1.7 people, which is what was measured, or most of that quarter would be gone. That is Claude's part.
  - Hungry people may eat the seed, and then wild plants are the slow way back.
  - Farmers also plant trees near the town, and a lot of them, as crowds use them up fast. Once there's grain, trees are mostly for wood, and later there will be tools that don't need it.
- **The population grows.** A game never starts with hundreds of people at once, so it's fine that a sudden crowd of 500 starves. Dave, 29 December 2026.
- **A crowd can ruin its woods.** Whoever cuts a tree plants one, but if hunger presses they eat first.
- **Fruit falls,** and more falls when a tree is chopped. In the crown it's out of reach, so someone starving may cut the tree down for it. Nobody climbs trees, but ladders can be a way to it later.
- **Trees live and die,** and what they're made of falls. A tree makes more fruit than it takes to replace it. Fruit that nobody collects can come up as a tree where it fell. Wild woods follow a series of lives worked out from the seed and the tick, so that looking changes nothing. One that's cut bare comes back when it's left alone, much more slowly than people starve.

## The game

- **One way to give orders.** Every miner has a queue of jobs, and doesn't know who filled it: you, their own needs and role, or a manager. A manager sets what the people under them care about. A manager can have a manager.
- **No one is special.** You are whoever you're steering, and losing one isn't the end.
- **Taking control** leaves a person's part of a goal for others to take. When you let go, they go back to their needs and their role. What it means to take over a manager or a parent is still open.
- **Left alone, they get on with it.** When nobody tells them exactly what to do, they follow their needs and their role, so the world grows even if you only watch.
- **Bags are small only for now.** Dave expects a slot to hold 99 in the end, and said on 28 December 2026 that the tight limit is temporary. What should make people choose what to carry is more things that they want, and not a lack of room.
- **Upgrades** bring more to build, and better judgment that shows. A novice digs straight at ore and gets stuck. A veteran brings ladders and goes around water.
- **One architecture for all that's built.** A good house is no different from a good underground path at a high level, so no system is solved apart from the others. Dave, 29 December 2026.
- **How high a tower gets** goes by time: people add a floor until the climb to it, times a weight, costs more than the walk to a new tower. The weight starts at 1, to be tuned. At 2 they'd as soon walk for twice as long as climb, so towers are lower and further apart. Dave, 29 December 2026.
- **A town is pairs of towers.** Two share a stairwell one column wide between them, with a door to it from every floor, and there are a few open columns before the next pair. The ground floor is a passage with a door on both sides and no bed, so people walk straight through. A spare builder waits for a floor to be ready, and doesn't start a tower that the rule above doesn't call for. Trees in the way of a pair are cut down, as there's hardly a gap between them that's wide enough. Dave, 29 December 2026.
- **No two pairs of towers need be alike.** They differ by the place in how wide they are, 3 to 7 inside, how high their floors are, 3 or 4, how far apart they stand, and what they're made of: earth, stone or planks. Dave, 29 December 2026. Claude's part is that stone is used only when there's enough in the chest, so that a town with no miners doesn't wait for it.
- **Miners build the ways underground,** in a good mix of stairs, level tunnels and shafts. A mine is a shared main way down near the town, with level tunnels off it towards ore and stairs for short slanting links. All miners judge the mix well for now, by the time it saves for the work it takes. Each has a number for how well they judge, so that novices and veterans can differ later. A shaft gets a ladder all the way, as long falls will kill soon. Long level runs can be made faster one day, such as with trains. Dave, 29 December 2026.
- **A bare wall can be climbed, very slowly:** ten times as slow as a ladder, 1.5 seconds a tile. So a missing ladder costs time and traps nobody, and ladders are still well worth building. Dave, 29 December 2026.
- **People clean up after themselves,** all settled by Dave on 29 December 2026. Above ground, what belongs to a part of a structure stays and is mended. What someone put down only to get somewhere they take back once they're done with what it was for, however many others use it. Below ground everything stays, tiles and ladders, in a mine or not: when ladders were taken back there too, the town got cut up and was slower to build, as they're mostly the ways out of pits. They take back only what they can walk to, and never build anything to tidy up. Dave, 30 December 2026.
- **In the open they fill holes, cross small gaps and climb by ladder.** Building upward and then across through the sky isn't what Dave expects of them, as he said on 30 December 2026. Claude's part is how: a tile goes at most 3 rows over the ground as it was made, and with no open way they walk as far as they can before they make the rest.
- **Falls take hit points,** and more the further it is, as in the prototype, and not all or nothing. That can come later. Dave, 29 December 2026.
- **Miners bring what builders ask for first,** and then some of everything, with rarer materials counting for more. Dave, 29 December 2026, who said maybe to the last part.
- **Building** makes places, such as rooms, shafts and halls, which fit the ground they're in.
- **Walls aren't broken lightly.** Nobody is forbidden to dig through a finished house, but they do it only when going around would take far too long, and builders mend it. Dave settled this on 28 December 2026. At first he wanted no special protection, and later that day fewer broken walls.
- **Nobody digs out what the main chest stands on,** as long as there's just one and it can't be moved. Dave, 30 December 2026.
- **Houses have ways through.** They tend to have a door on both sides, or even a way in above and below, so that people pass through and not around or through the walls. Dave, 28 December 2026.
- **Ant soup,** where everyone is busy and nothing comes of it, is how a badly managed society fails. You must be able to see why, and good management must reliably avoid it. Otherwise it's a bug.
- **The world remembers:** ruins, named places, family trees, and old tunnels dug for a reason.
- **The world waits** while the game is closed. Fast-forward is for watching years go by.
- **Depth comes in layers,** each changing what you do: survival, then a settlement. Trade between settlements and history are ideas for much later.

## People

- **The second** is found under the rubble. Alone and digging, you hear knocking through the rock, and dig towards it. They're the first you give orders to.
- **The third** comes to you, drawn by your light. Three are too many to steer by hand, so this is when you first set a behavior.
- **Households, not breeding.** Any adults can form one. Children are born, adopted or taken in, all treated the same, and the game doesn't go into how. They come once there's a home for them.
- **Gender is never a rule.** Looks and names vary, and nothing in the simulation depends on them.
- **Relatives never pair up,** which the family tree is checked for. So a settlement needs newcomers to grow, which is a reason to explore.
- **Skills are taught, not inherited.** Children learn from whoever they work beside.

## How it's built

- **The simulation is in C++,** in this game's repo: world, water, light, miners, their AI and saves. It knows nothing of browsers, and takes only a seed, orders and ticks.
- **Two builds of it:** WebAssembly for the game, and a native one with no graphics for the lab.
- **TypeScript** does the drawing, input, sound and shell. The simulation runs in a web worker, so a slow tick doesn't hold up the screen.
- **Regions run separately,** and pass messages between ticks in a fixed order, so the number of threads can't change the result. Round one uses one thread. In a browser more would need special headers from the host's page, so the game must always work with one.
- **It replays exactly** (in question since 31 December 2026, see [scale.md](scale.md)) from its seed and orders, the same in both builds. So whole numbers where it can, no `sin` and the like from a library, and limits on thinking counted in work done, never in time.
- **The world is in chunks** of 32×32 tiles, made when first reached and put away when quiet. Nothing assumes a width, or that everything is loaded. Only what changed is worked out again.
- **People cost nothing between events.** See below.
- **Levels of detail.** People far from anything that needs it are simulated more coarsely, but their record is always true, so detail can be filled in without contradicting it.
- **Looking doesn't change the outcome.** Dave dropped this on 31 December 2026: looking may settle what happened (see [scale.md](scale.md)). What it said: Taking control is an order, and is replayed like any other. Moving the camera has no effect on the simulation, including its level of detail.
- **Saves have a version from the first one,** and can be exported to a file, as a browser may delete what it stores.

In the prototype, on one machine, a path search over 4096×1024 tiles took 1.3 ms and relighting after one dig took 19 ms. A walking miner searches at every tile, about 7 times a second, so 100 of them would use a whole core on paths alone.

### What the world is made of

- **A tile** has a front, a wall behind it (none is open sky), how much water it holds, and who last dug or built it. Nobody means it is as it was generated. A tile's kind is one byte, and a second can be added if 256 run out. Anything bigger than a tile will be an object, listed by its chunk.
- **Damage isn't kept.** A dig is a start, an end and a digger. It can be added if half-dug tiles come to matter.
- **Endless to the left and right,** and it doesn't wrap. Undiggable rock starts 4,096 tiles down, which gives ores a scale of depth and stops water and falls from making chunks forever.
- **Positions are whole tiles.** A move is from, to, and the ticks it starts and ends. The drawing fills in between.
- **No stream of random numbers.** Each comes from the seed, the place or person, the tick and what it's for, so the order things are worked out in doesn't matter.
- **An order** comes from outside, names the tick it happens on, and is what a replay records. **A job** is an entry in a miner's queue, which an order, a behavior or a manager can put there.
- **A save** is the seed, the version of the generator, and what differs from what they make: changed chunks, people, orders waiting and the tick. Land that has only been seen isn't saved. Saves can break freely until the first release.

### Who is here now

Someone walking is a path and the tick they set off, and where they are is worked out from the current tick when anyone asks. To find them by place:

- **Each chunk lists who is in it.** Crossing into another chunk is an event, which moves them from one list to the next. So a walk costs one event a chunk, not one a tile.
- **The view** asks only the chunks on screen, and works out where to draw each person listed there. So does anything else that asks who is near.
- **When a tile changes,** only the people listed in that chunk check their path at once. Everyone else finds out on entering it, by comparing the chunk's count of changes with the one they planned by. That is also how it should feel: nobody knows a tunnel has collapsed until they get there.
- **Zoomed far out,** chunks add up their counts into bigger squares, and crowds are drawn from those.

The same goes for anything that carries on by itself, such as digging or a cart: a start, a rate, an end, and the chunk it's in.

## The lab

The native build runs many seeds for years of the world's time. Each run gives a time-lapse, a history ("year 3: the east shaft flooded") and numbers: time spent usefully, jobs abandoned, what got built, and how different the seeds turned out.

The first test is one society where everyone has needs, most have a role, and nobody is told exactly what to do: does everyone end up with somewhere to sleep, and do they then go on to improve things? Then the main test is the same seeds with no manager, a poor one and a good one. If the results don't clearly differ, management doesn't matter yet. Numbers find the broken worlds, and Dave judges the interesting ones by eye.

## Steps

1. **Core:** a chunked world, fixed ticks, orders, saves and replay, in both builds. Done when both give the same world from the same seed and orders, and it can be seen in the browser.
2. **Scale:** 1,000 simple miners digging and hauling in the round one world, inside 4 ms a tick, at 20 ticks a second. Then 10,000, to see what gives way first. This settles the architecture.
3. **The lab:** needs, roles, building and then managers, in that order. This is where it is now, and where most of the time goes, as it decides whether the worlds are worth watching. Done when both tests pass and the time-lapses are good to look at.
4. **You in it:** steering at each level, and the story of the second and third person. Households and children after that.

Something can be watched at the end of every step.

## Still open

Dave decides these. Move each into the design above once it's settled.

- Who makes the paths? Dave's idea: rather than everyone being good at finding their way, a few build tunnels, steps and bridges that the rest follow, as people do in the woods. Then a good route is something made, and worth making. Seeing only 12 tiles ahead leaves room for that. The few could be those who see further, as each has their own `sight`. Mending ways is done, and with ladders it's nearly enough for everyone to follow what's there. Still open: how others learn of a path they haven't seen, and what makes someone see further.
- What raises how much someone can carry: bags, or something else? For now it's 8 slots of 10, set in `core/src/items.hpp`, which takes about a minute of digging to fill. Each inventory keeps its own number of slots, so that something can add to it.
- Why does someone go back? Decided so far: a full bag, which is done, then wood, which is only at the surface, and sleep. Food is only on the surface, as fruit, and is one too now that grubs are gone. Sharing with others is still open.
- Which new materials are there, how deep, and what is each for? Coal is for torches, as in the prototype, and could be for smelting ore too. Needed for the game.
- Are the numbers for sleep and hunger right? How fast people tire, how much slower they work, and how much better each way to sleep is are first guesses, all in `core/src/needs.hpp`. Dave settled only that each way is better than the next.
- Do they die of no sleep? Dave said maybe. Of hunger they do.
- How many people should one farmer feed? The first guess was 5, but as they only plant and harvest, one feeds about 60, and with the trees too is busy for two thirds of the time. With 30 people it's a third. So a town needs only one or two, and any more mostly stand idle. Claude's suggestion is to make the work take longer, once there's cooking to tell how much of a pressing need food is by then.
- The one chest is temporary, Dave said on 28 December 2026. On 30 December he added that too much is centered on it (see "Small local tasks"). What comes next is open. With it, a deep miner spends most of their time walking. Is that the reason for a second chest, for someone whose job is hauling, or for carts? Ways are mended now, for those with ladders, and trips still take 57% of their time. Claude's suggestion is a place deep down with beds and a second chest, as the first thing that builders improve.
- How should the land feel to explore? The caves are small pockets, as in the prototype, all the way down. Bigger caverns, long tunnels, or places with a character of their own would each be a change to the generator.
- After the first release, what happens to a world when the generator changes: keep the old generators, or remake what nobody has touched? `changedBy` says which tiles those are.
- Who changed a tile that nobody touched directly? A tree is its planter's, and what comes down with a tree is marked as whoever cut it. Suggested for the rest: a roof that comes down is marked as whoever set it off, and a reserved number stands for the world itself, as 0 has to keep meaning untouched. Needed before anything falls or flows.
- How are goals written? Dave settled the idea: instructions, wrapped in goals, wrapped in broader ones. `build` and `home` are lists of what should be so, checked against the world at each step. Still open: whether a player writes one or picks from a list, and how a miner's own wants ("if hungry, eat") are put in order with the goals they're given. On 28 December Dave settled that needs come first when they press. A goal can want a field as well as a room or a way.
- What does taking control of a manager mean? Not needed until step 4.
