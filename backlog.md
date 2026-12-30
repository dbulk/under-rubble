# Backlog

What to do next on Under Rubble, in order, and nothing else. This is the only task list for this game. Three files, each for one thing:

- **[plan.md](plan.md)** is the design: what the game should be, what Dave has decided and what's still open. Read it first. It wins over anything here.
- **This one** is tasks. Each says what to do and when it's done, and points to the plan for why.
- **[how-it-works.md](how-it-works.md)** is what's built and how well it does. Look things up there when changing something. How to build and run is in the [README](README.md).

## What to do now

- **Ask Dave, and don't pick for him.** He wants to be involved in the design. When something about how the game looks, plays or is put together isn't settled in the plan, ask as it comes up, before building it: say what the choice is, what each way would mean, and which you'd suggest. That goes for anything under "Still open", for a puzzle found halfway, and for when an item turns out to cost something it didn't say. A suggestion he hasn't answered isn't a decision. Details of the code that he'd never notice are Claude's to settle, and so is going ahead with what he has already agreed to.
- **Before starting anything, ask:** does it give people a better reason to choose, or something better to choose? If it only makes them better at being told, it can wait.
- **And does it scale?** Nothing new may go through everyone, every goal or the whole world. Look near by, or keep a running total.
- Start from `dev`, or from an open PR's branch if the item builds on it. `gh pr list` shows them.
- An item is about one PR. If it's too big, do the first part, and leave the rest here.
- To finish one, run every check, delete it here in the same PR, and open the PR into `dev`. Merging is Dave's.
- If it changes how something works, change `how-it-works.md` too.
- When Dave decides something about the design, write it in the plan the same day, as a decision. What Claude only suggests is marked as that. Don't put design here.
- Put what's worth fixing in Small things, and carry on. Keep that list short.

## Next

Food comes first. On 28 December 2026 Dave asked for more to do with food, no more grubs, and fruit that's worth less, so that food is a pressing need. On 29 December, after starving a few times, he put crops and then cooking and hunting ahead of the rest.

**No more work on finding ways.** It's good enough. Only touch it if it stops an item here from working.

1. **Builders get stuck tidying up.** Dave asked on 30 December 2026 for this to come first. In a run of his with 2 farmers, 2 builders and 6 miners, the builders spent the last 12 of 24 minutes taking back litter, and there were never more than 3 beds for 11 people. Two things went wrong together:
   - `Sim::tidyWay` in `core/src/goals.cpp` comes before anything new. For each piece they can't get to they make a way, up to `tidyingRounds` (3) deep, and that puts down more. In those 12 minutes the two took away 351 tiles and put down 312. Most of it was bridges through the air, 60 columns long.
   - The bridges were that long because the towers were 60 to 70 columns from the chest. `src/busywork.ts` has everyone dig a staircase as soon as they arrive, before anyone has a role, which left no level ground from about 28 columns left of the chest to 28 right.
   - Tried on that run: making no ways to litter gave 8 beds by minute 23, and no tidying at all 9. Tidying as now but with no orders to dig or walk gave all 11 by the end, with towers 9 to 19 columns from the chest. That's one run, so check any change over several seeds.
   - Claude's suggestion, which Dave hasn't settled, so ask first: while anyone is short of a bed, builders take back only what they can already reach, and only a few pieces before they look for work. And the busywork digs no staircases near the chest, or goes altogether, which is part of "Miners take over from the busywork" below. The catch is that bridges stay up for longer in a town that's short of beds.
   - The run is `/home/dave.guest/vmswap/under-rubble-1-28688.json`, played with `npm run scenario -- <file>`. It comes to its hash `94c0c6e34becf956` only with the rules as they were when this was written. After a change, compare beds and litter instead. Its dig orders are in the file, so it can test the tidying, but the busywork needs new runs.
   - Done when a crowd like that one, over several seeds, has a bed for everyone within the 24 minutes, and there's hardly more litter left after an hour than now (see "No litter" in [how it works](how-it-works.md)).
2. **Cooking, and then hunting.** Cooked food is better than raw. Cooking could use coal, which miners bring, and needs no animals, so it can come first. The core has no animals yet, so hunting is several PRs: break it up when it's next, once Dave has settled what there is to hunt and who does it.
3. **Nobody goes through everyone.** Dave asked on 29 December 2026 for scale to be kept in mind always. What anyone does may cost what's near them, and never what's in the whole world: people, homes, beds or changed tiles. With 10,000 people who each make a home, a tick takes half a second, and most of that is `Sim::isLoose`, which goes through everyone's jobs for each tile that someone looks at. These still do it too:
   - `Sim::isLoose` and `Sim::food` go through everyone. `Sim::wanted` goes only through who is waiting or gathering now.
   - `Sim::underway`, `Sim::society` and `Sim::unfinished` go through all who build. The society should keep running totals, as the plan says.
   - `Sim::wayFor` goes through every bed and every home for each person who's tired.
   - `Sim::inspect` looks at each changed tile. That's only against the goals in its chunk now, but it looks a whole goal over again when one tile in it changes, which won't do for a tall building.
   - `Sim::growth` looks at each column out from the chest until it has found as many floors as there are beds missing, up to 200, and everyone who's waiting for a floor does so each second.
   - Done when a tick with 10,000 people and as many homes takes about ten times as long as one with 1,000, and a test counts the work so that it stays so. How the time goes up matters here, and not how fast it is.
4. **Values to balance in a file of their own,** and not spread over the C++, so that they're easy to find and change. Dave asked for this on 28 December 2026. The numbers for crops move into it with the rest, as Dave put crops first on 29 December. It takes the numbers that are a matter of taste: needs and the ways to meet them, how long tiles take to dig, pickaxes, recipes, what a bag holds and how trees grow. What the rules count on stays in the C++, such as the kinds of tile and their order.
   - The core reads no files, so whoever starts a simulation passes the values in. Then the page and the lab can try others with no build. The checks that the compiler makes now, such as that every way to sleep helps, are made when they're read, with an error that says which value is wrong.
   - A run depends on them, so a save and a scenario have to say which they were made with, or they'd play back differently and not say why.
   - Done when changing how fast people tire in the file shows in `/core.html` without building the C++, and the same values still give the same hash in both builds.
5. **Fewer broken walls.** Dave asked for it on 28 December 2026. People go much further around before they dig through a wall. Now that's only 10 seconds (`mending` in `core/src/sim.cpp`). They still can when there's no other way, so that nobody is stuck. Done when a wall is only broken when going around would take minutes.
6. **Miners take over from the busywork.** They choose for themselves already. What's left is that people with no role stop bringing things, and that the page says when builders are waiting and nobody is mining. Miners also take the place of `src/busywork.ts`, which keeps the crowd digging in `/core.html` and `npm run report` until people find things to do by themselves. Done when stone homes get finished with a few miners, without telling anyone to gather, and don't with no miners, and the busywork is gone.
7. **Draw `/core.html` with the prototype's art:** its tiles, light and digger (in `prototype/`: `looks.ts`, `textures.ts`, `light.ts`, `digger.ts` and `pose.ts`). Yellow squares make it hard to tell what's worth watching. Done when a crowd on screen looks like the prototype, and flat colors still show when zoomed far out.
8. **Making things better.** Once everyone has a bed, builders improve what's there, and miners weigh fetching more now against a better way to it, such as a shaft with ladders. Both go by the time it would save. Done when the same people choose differently in two different worlds, and the page can say why.
    - Dave settles what the first improvements are when this is near. Claude's suggestion is a place deep down with beds and a second chest, as trips to the chest take 40% of the crowd's time and a bed in a home is already the best sleep there is.

**Tools to try things with,** in `/core.html`, from Dave. Do one whenever it helps with an item above. Each is an order, so that a run still plays back to the same hash. What an order or the world needs to keep for one goes in its `fields()`:

- Set roles from a list: a section of the panel with everyone in it, a row each, and option circles for idle, builder and miner. Idle is the role `none`. Picking one gives the `role` order there is already, and the circles follow when a role changes some other way. Dave, 29 December 2026. Done when a crowd can be split into builders and miners with one click each, without the order form, and the list still scrolls smoothly with 1,000 people.
- Start with everyone split evenly among the roles: a choice beside the seed and the number of miners in the Run menu, and in the address, so that a mixed crowd is one click away. It gives a `role` order each, for every role in `ROLES` but `none`, so farmers join in once there are any. Dave, 29 December 2026. Done when starting with 30 people that way gives as many builders as miners, and a run saved from it plays back to the same hash.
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
