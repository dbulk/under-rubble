# Under Rubble

A swarm of miners who build a world underground, like automata. You start as one, then there are two, then many. Each is run by ordinary game AI, and you choose how closely to steer: one miner, how a miner behaves, or a manager with a goal. The fun is in seeing an unpredictable world get built.

It is a slow burn both ways: a game to play over months, and one that goes a long way in development before its first release. There's no relic and no ending.

This file is what the game should be. **The design** is meant to last. **For now** holds details that fit today's game and will be replaced as it grows. What's built is in [how-it-works.md](how-it-works.md), what to do next is in [the backlog](backlog.md), and ideas about scale are in [scale.md](scale.md), which is newer and wins where the two disagree.

# The design

## Principles

1. **The first session gives a taste of the whole idea.** You steer one person, find a second, give them a behavior, and see them do something you didn't expect.
2. **Scale is the point.** A million people is a stand-in for it, and there's no built-in limit on people or on the world.
3. **What anyone does costs what's near them,** and never what's in the whole world.
4. **Cache what changes rarely, and not what changes often.** So no running totals of people or food for an area.
5. **You can take control of anyone, at any time.** No one is special. You are whoever you're steering, and losing one isn't the end.
6. **Built to extend.** Materials, jobs, needs, buildings and behaviors are data and separate modules, not special cases in the core.
7. **Foundations come before features.**

## What drives everyone

- **Their own needs come first.** Hungry, they go for food. Tired, they go to bed. There are poor ways and good ways to do both. Tired or hungry people work badly, and with no food they die.
- **Then their role.** Someone fed and rested does what their role is for, **whatever the town needs:** a builder builds even when there are enough beds, and a farmer farms even when there's enough food.
- **Nobody does another role's work.** If nobody mines, no stone houses get built, and that's the player's to fix, by making someone a miner.
- **Someone with no role** is idle, but for sleeping, eating and gathering food to eat.
- **The player sets the roles** early in the game. Later, managers do, from goals of their own, and a manager can have a manager.
- **One society for now.** Several can be talked about later.

## Small local tasks

- **People do small tasks, read from the world around them, that add up to a common goal.** Termites are where we want to be. Nobody shares out work, as coordination is the problem and blows up with scale.
- **There is no town.** What looks like one is only what people do near each other, so no rule may count by town, belong to one or ask which one someone is in.
- **They do what they can with what's at hand,** and don't go off for something while there's work that needs none of it.
- **Nothing should be centered on the one chest.** It and tight bags were there to make a challenge, and to keep digging down forever from being trivial.
- **A settlement has to encourage itself,** or it gets too dispersed. Several towns that grow into each other are fine, and only too much scattering isn't.
- **Any number of people can be in the same tile.** Only a solid tile can't be placed where someone is.
- **No tool to judge a town by.**

## Food, woods and losing

- **This is a game you can lose.** That's a possibility, and not what the game is about. There's no way out that's always there.
- **Losing is dying,** and not being stuck. When the last one dies, the game is over. Fewer people need less, so a colony can crash and come back.
- **It should feel like your fault.** You can see it coming, such as how long the food will last.
- **The start is dangerous, and safety is earned.** A colony that gets going builds up a big buffer and is hard to lose. Growing uses the buffer up, so overreaching is still your choice. Later you lose a part, such as a deep outpost that nobody feeds.
- **Nothing attacks the buffer to keep it tense:** no rot, raids or blights. In a safe colony the pull is wanting something, such as better homes or deeper ore.
- **Food is a pressing need,** and better food is worth working for. People learn to get more from it, such as by milling and baking grain, and the town can grow with that.
- **People think ahead about food.** Someone far from any sets off before they're starving.
- **The dead leave what they carried** where they fell.
- **The population grows.** A game never starts with hundreds of people at once, so it's fine if a sudden crowd starves.
- **A crowd can ruin its woods.** Trees live and die by themselves, and one that's cut bare comes back when it's left alone, much more slowly than people starve.

## The game

- **One way to give orders.** Everyone has a queue of jobs, and doesn't know who filled it: you, their own needs and role, or a manager.
- **Instructions are wrapped in goals, and those in broader ones,** like a small language for people working in a changing world.
- **Taking control** leaves a person's part of a goal for others to take. When you let go, they go back to their needs and their role.
- **Left alone, they get on with it,** so the world grows even if you only watch.
- **Upgrades** bring more to build, and better judgment that shows. A novice digs straight at ore and gets stuck. A veteran brings ladders and goes around water.
- **One architecture for all that's built.** A good house is no different from a good underground path at a high level.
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

- **The simulation is in C++,** and knows nothing of browsers. It has two builds: WebAssembly for the game, and a native one with no graphics for the lab. TypeScript does the drawing, input, sound and shell.
- **It replays from its seed and orders,** the same in both builds, with whole numbers where it can, and limits counted in work done and not in time. How much of that to keep is open, as looking may settle what happened (see [scale.md](scale.md)).
- **No stream of random numbers.** Each comes from the seed, the place or person, the tick and what it's for, so the order things are worked out in doesn't matter.
- **The world is in chunks** of 32×32 tiles, made when first reached and put away when quiet. It's endless to the left and right, and undiggable rock starts 4,096 tiles down.
- **What carries on by itself is a start, a rate and an end,** and not counted up each tick: a walk, a dig, hunger, a tree growing. Positions are whole tiles, and the drawing fills in between.
- **A tile** has a front, a wall behind it, how much water it holds, and who last changed it. Anything bigger than a tile is an object, listed by its chunk.
- **Each chunk lists who is in it,** and the view asks only the chunks on screen. When a tile changes, only people in that chunk check their path at once. Everyone else finds out when they get there, which is also how it should feel.
- **An order** comes from outside and names the tick it happens on. **A job** is an entry in someone's queue.
- **A save** is the seed and what differs from what it makes. Saves can break freely until the first release.

## The lab

The native build runs many seeds for years of the world's time, and gives a time-lapse, a history ("year 3: the east shaft flooded") and numbers. Numbers find the broken worlds, and Dave judges the interesting ones by eye. The main test is the same seeds with no manager, a poor one and a good one: if the results don't clearly differ, management doesn't matter yet.

## Steps

1. **Core,** which is done.
2. **Needs, roles, building and then managers,** in that order. This is where it is now, and where most of the time goes, as it decides whether the worlds are worth watching.
3. **You in it:** steering at each level, and the story of the second and third person. Households and children after that.

What's released is still a prototype in TypeScript, in `prototype/`. Its rules, tests and art are there to learn from. Build nothing more on it.

# For now

Dave settled these for today's game. The numbers are first guesses.

## Food and farming

- Fruit is one item, to eat, plant or carry, and a poor food for the early game. It falls, and more falls when a tree is chopped.
- Grain is both the food and the seed, and the first comes from wild plants. Hungry people may eat the seed.
- Fields go on level earth under open sky, 4 to 8 columns wide. The town goes around them, and they go between towers where there's room, up to the step outside a door.
- A field is harvested once half of it is ripe, and what's picked is planted again in the same visit, and the rest goes to the chest in one trip.
- Only seed, land near by and time limit farmers. They balance fields and trees by how much food and how much wood there is in the chest: ripe and unplanted fields come first, then whichever there's less of. They go by its stock, and not by where it is.
- Farmers only plant trees, and whoever needs wood cuts it. Trees go in gaps that no tower or field needs, and not in a grove. Whoever cuts a tree plants one, but if hunger presses they eat first.

## Building

- **Towers stand alone,** and not in pairs.
- **No two towers need be alike.** They differ by the place: 3 to 7 wide inside, floors 3 or 4 high, how far apart they stand, and earth, stone or planks.
- **A builder claims land for one tower, and levels it first.** Nothing is claimed for a town. They prefer stone for it, but don't need it, and start before they have what the rest takes.
- **Farmers level the ground for their fields.**
- **How high a tower gets** goes by time: people add a floor until the climb to it, times a weight, costs more than the walk to a new tower. A row up counts as 6 steps, which Dave set for more and shorter towers. **Each tower also has a most,** from 5 to 12 floors and normally distributed, as they were still too tall (31 December 2026). Later it can change with the game.
- **Houses have ways through,** so that people don't go around or through the walls.
- **Walls aren't broken lightly.** Nobody is forbidden to, but they do it only when going around would take far too long, and builders mend it.
- **Nobody digs out what the main chest stands on.**

## Mines and getting around

- **Miners build the ways underground,** in a mix of stairs, level tunnels and shafts, by the time they save for the work they take. A mine is a shared way down near the town, with tunnels off it towards ore. A shaft gets a ladder all the way.
- **Miners bring what builders ask for first,** and then some of everything, with rarer materials counting for more.
- **A bare wall can be climbed,** ten times as slowly as a ladder. So a missing ladder costs time and traps nobody.
- **In the open they fill holes, cross small gaps and climb by ladder.** They don't build up and across through the sky.
- **People clean up after themselves above ground.** What someone put down only to get somewhere they take back when they're done, if they can walk to it, and they never build anything to tidy up. Below ground everything stays.
- **Falls will take hit points,** and more the further it is.
- **Bags are small only for now.** A slot should hold 99 in the end. What should make people choose what to carry is more things that they want, and not a lack of room.

# Still open

Dave decides these. Move each into the design once it's settled.

- **How does someone choose among a thousand things to do,** without a rule for each? Food against wood is the smallest case of it.
- What comes after the one chest: many stores, someone whose job is hauling, or carts? What does a store cost, and how much does it hold?
- How do people join, and what sets how many can live there?
- Who makes the paths? Dave's idea is that a few build ways that the rest follow, as people do in the woods. How do others learn of one they haven't seen?
- What raises how much someone can carry: bags, or something else?
- Why does someone go back up? So far: a full bag, wood, food and sleep.
- Which new materials are there, how deep, and what is each for?
- Are the numbers for sleep and hunger right, and do people die of no sleep?
- How should the land feel to explore? The caves are small pockets all the way down.
- How are goals written: does a player write one, or pick from a list?
- What does taking control of a manager or a parent mean?
- Who changed a tile that nobody touched directly, such as when a roof comes down? Needed before anything falls or flows.
- After the first release, what happens to a world when the generator changes?
