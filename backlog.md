# Backlog

What to do next on Under Rubble, in order, and nothing else. This is the only task list for this game. Three files, each for one thing:

- **`../plan-under-rubble.md`** is the design: what the game should be, what Dave has decided and what's still open. Read it first. It wins over anything here.
- **This one** is tasks. Each says what to do and when it's done, and points to the plan for why.
- **[how-it-works.md](how-it-works.md)** is what's built and how well it does. Look things up there when changing something. How to build and run is in the [README](README.md).

## What to do now

- **Before starting anything, ask:** does it give people a better reason to choose, or something better to choose? If it only makes them better at being told, it can wait. The plan says how this went wrong before.
- Start from `dev`, or from an open PR's branch if the item builds on it. `gh pr list` shows them.
- An item is about one PR. If it's too big, do the first part, and leave the rest here.
- To finish one, run every check, delete it here in the same PR, and open the PR into `dev`. Merging is Dave's.
- If it changes how something works, change `how-it-works.md` too.
- When Dave decides something about the design, write it in the plan the same day, as a decision. What Claude only suggests is marked as that. Don't put design here.
- Put what's worth fixing in Small things, and carry on. Keep that list short.

## Next

Food comes first, so that roles have something at stake. On 28 December 2026 Dave asked for more to do with food, no more grubs, and fruit that's worth less, so that food is a pressing need. The order is Claude's proposal from that.

**No more work on finding ways.** It's good enough. Only touch it if it stops an item here from working.

1. **Fruit in place of saplings, and worth less.** One item, eaten or planted. It falls from the tree and lies on the ground, more of it falls when a tree is cut, and in the crown it's out of reach. Whoever cuts a tree plants one, but if hunger presses they eat first. A meal of it leaves people hungrier than now, at about 6000 and not 3000, so they need one twice as often, and grubs at about 7500. Those numbers are Claude's first guesses. Done when a chopped tree drops fruit that someone else can pick up, and a crowd that's too big for its woods visibly wears them out and slows down.
   - What lies on the ground is a place, and how many of what, listed by its chunk, and it falls when what's under it is dug. A `Thing` has no count. Loose piles, under Later, are the same with other materials, so make it once.
   - The design for this and the next three is under "Food, woods and losing" in the plan.
   - What they touch: the numbers are in `core/src/trees.hpp` and `core/src/needs.hpp`. `fell`, `replant`, `growTrees`, `bearFruit` and `canGrow` are in `core/src/sim.cpp`, and `fruitOn`, `useUp` and `Way::Where::tree` in `core/src/needs.cpp`. `core/lab/report.hpp` counts saplings, and its test checks that every tile is accounted for.
2. **Fruit in the bag and the chest,** as ways to meet hunger. Done when a miner 100 tiles down eats fruit they brought.
3. **Looking for food, and no more grubs.** Hungry people look beyond the trees in sight, as `Sim::towardsTrees` does for wood. Whoever finds the fruit gone when they get there looks for more. With nothing to eat, they get slower, to the worst there is. `needs.hpp` checks that every need has a way that can be had anywhere, and `attend`, `wayFor`, `settle` and `meet` count on it, so hunger has to do without. Done when a hungry crowd whose woods are gone finds others, and nobody can eat where there's no food.
4. **Starving kills.** The page shows how long the food will last before anyone dies of it. Done when a colony that's run badly dies out, one that's run well doesn't, and the player could see it coming.
5. **Roles, starting with builders who choose.** A role is an entry in a list too: what it cares about, and for each, how to tell how much it's needed and which goal sees to it. Choosing between them is the same code for every role, and a manager can later change how much each counts. A role is set on someone once, by an order, and stays until it's changed. The society keeps count of its people and its beds. By themselves, builders start a home if there are fewer beds than people, on a spot they pick and of what they can get themselves. Someone with no role only sleeps, eats and gathers food, and is idle otherwise, so they go to a free bed when they're tired and not only when they have to. Done when ten people who are given the role of builder, and told nothing else, make a bed for everyone and then stop, with no coal in the chest, and someone with no role builds nothing.
   - A home has to count as done without its torch. Now a builder waits at the chest for coal, for good if nobody mines.
   - People with no role still bring what builders are waiting for, until there are miners (10).
6. **Builders who mend and help.** Dave wants houses repaired as soon as there are builders. Before starting a home, a builder mends a finished one that's been broken into, or helps with one that's unfinished. A goal belongs to the society, and any builder can take on part of it, which covers joining in without a crew. The simulation forgets a home when its door is taken down (`made` in `core/src/sim.hpp`), and has to remember it for this. Done when a hole dug in a finished house gets closed and a door that's gone is put back, without anyone being told to, and two builders finish one home before starting another.
7. **Values to balance in a file of their own,** and not spread over the C++, so that they're easy to find and change. Dave asked for this on 28 December 2026. It comes before crops, which add more of them. It takes the numbers that are a matter of taste: needs and the ways to meet them, how long tiles take to dig, pickaxes, recipes, what a bag holds and how trees grow. What the rules count on stays in the C++, such as the kinds of tile and their order.
   - The core reads no files, so whoever starts a simulation passes the values in. Then the page and the lab can try others with no build. The checks that the compiler makes now, such as that every way to sleep helps, are made when they're read, with an error that says which value is wrong.
   - A run depends on them, so a save and a scenario have to say which they were made with, or they'd play back differently and not say why.
   - Done when changing how fast people tire in the file shows in `/core.html` without building the C++, and the same values still give the same hash in both builds.
8. **Crops and farmers.** Crops are planted, grown and harvested, as trees are, and are a much better way to meet hunger than fruit. Farmers are the second role, and the test of whether roles are a system: a second entry, and no change to how anyone chooses. If it takes one, fix that first. Goals will have to want things that aren't about a room, such as a field. Done when a crowd too big for its woods goes hungry with too few farmers, and more of them fixes it.
9. **Ways through a house, and fewer broken walls.** Dave asked for both on 28 December 2026. Houses tend to have a door on both sides, or a hatch above and below, wherever there's somewhere for it to lead, so that a house isn't in anyone's way. A goal has one door now, on the side that `fromRight` says. Then people go much further around before they dig through a wall. Now that's only 10 seconds (`mending` in `core/src/sim.cpp`). They still can when there's no other way, so that nobody is stuck. These can be two PRs, doors first. Done when a house between the chest and where people dig has a way in at both ends, a crowd passes through it by its doors, and a wall is only broken when going around would take minutes.
10. **Miners who choose.** They bring what builders are waiting for, or else what the chest is shortest of, until told otherwise. Builders never mine, and people with no role stop bringing things. The page says when builders are waiting and nobody is mining. What's needed is a running total, in place of `Sim::wanted`, which goes through everyone. They also take the place of `src/busywork.ts`, which keeps the crowd digging in `/core.html` and `npm run report` until people find things to do by themselves. Done when stone homes get finished with a few miners, without telling anyone to gather, and don't with no miners, and the busywork is gone.
11. **Draw `/core.html` with the prototype's art:** its tiles, light and digger (in `prototype/`: `looks.ts`, `textures.ts`, `light.ts`, `digger.ts` and `pose.ts`). Yellow squares make it hard to tell what's worth watching. Done when a crowd on screen looks like the prototype, and flat colors still show when zoomed far out.
12. **Cooking, and then hunting.** Cooked food is better than raw. Cooking could use coal, which miners bring, and needs no animals, so it can come first. The core has no animals yet, so hunting is several PRs: break it up when it's next, once Dave has settled what there is to hunt and who does it.
13. **Making things better.** Once everyone has a bed, builders improve what's there, and miners weigh fetching more now against a better way to it, such as a shaft with ladders. Both go by the time it would save. Done when the same people choose differently in two different worlds, and the page can say why.
    - Dave settles what the first improvements are when this is near. Claude's suggestion is a place deep down with beds and a second chest, as trips to the chest take 40% of the crowd's time and a bed in a home is already the best sleep there is.
    - The shaft is a goal, so whoever digs it works out how many ladders it needs, and gets them with `obtain`. With no wood in reach they cut steps, so nobody is stuck for want of it.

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

3. **Digging with a plan.** A crowd left digging makes a mesh, with no places in it. Have them share main shafts with ladders, dig level tunnels off them, and turn off for ore they see. It builds on the shaft in 13 under Next. Done when a picture from the lab shows shafts, tunnels and rooms, and not all alike.
4. **Rooms that are for something.** A room can be built and recognized, but nothing says what it's for. It could go by what's in it, such as a bed or a second chest. Done when miners can be told to make one, and others find and use it.

**Living**

5. **Curiosity.** People of the same role don't all want the same things, so two in the same spot may do different things, such as look into a cave.
6. **Loose piles.** What someone digs with no room for it is left lying there, and not lost. Miners can also drop what they carry, by an order that takes a material, and later by their own choice, such as to make room for something better. They don't pick up again what they've just dropped. Fruit on the ground is one already, from 1 under Next. Building where one lies mustn't leave anyone stuck, so it's pushed up or picked up. Done when nothing that's dug is lost, anyone can be told to drop something, and anyone with room who comes to a pile picks it up.

7. **More ways to live:** plumbing and elevators.

8. **Woods that live and die.** The design is under "Food, woods and losing" in the plan. Each stretch of columns where the generator can put a tree has an endless series of lives, worked out from the seed and the tick. Near people, fallen fruit left on earth under open sky can sprout. A spot that someone changes goes in a list, and goes back to the series when it's been left alone for long enough, an hour or more. Wood from trees that die waits for loose piles (6). Done when a wood nobody touches is still there after hours of play, with other trees in it, one that's cut bare comes back, and looking at either changes nothing.

**The game itself on the C++,** with the prototype's art, in place of the prototype. Then remove the prototype and its tests. Worlds it saved are dropped. `src/keeper.ts` keeps every order so that a run can be saved as a scenario, and they only ever grow, so the game shouldn't keep them. This is a milestone, to be broken into items when it's nearer.

**Taking control** of someone, letting go, and setting how they behave need controls in the game. This is a placeholder, to be broken up when it's nearer. It's step 4 in the plan.

**Managers** come once there are several roles to balance. They set what the player sets until then.

## Small things

Only what's worth fixing for its own sake. Rare failures at doing what they're told don't go here, unless they stop an item above.

- Nothing falls yet: a ladder, the chest and the top of a tree stay up when what holds them is dug. Falling doesn't hurt anyone either.
- Pools, which the prototype has, wait until water moves. They fill caves across the edges of chunks, so they are the hardest thing to make in any order.
- A budget for searching in each tick, for when one does run long. Whoever is left over waits, and goes first in the next. Count it in tiles looked at and never in time, so that replays come out the same, and keep the line in saves.
- Before the first release, keep a copy of a saved world that can't be used, as the prototype does, and let a world be saved to a file.
- Under Works, the panel in `/core.html` counts only how tired someone is, and not the dark.
- `/core.html` doesn't show someone placing a tile until it's there, as it does for digging.
- When one order in a file is wrong, the lab only prints its usage. It should say which.
- CI keeps every version of the C++ tools image in the repo's packages, at about a gigabyte each. They're free for now, but old ones have to be deleted by hand.
