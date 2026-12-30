# Structures

Working notes for a few PRs, to track what's settled and what's done. Remove this file when they're all in: what's decided goes to [the plan](plan.md), and what's built to [how it works](how-it-works.md). Marked **Dave** is what he asked for on 29 December 2026. The rest is Claude's proposal.

## The idea

**Dave:** a good house is no different from a good underground path at a high level. One architecture ties them together, and no system is solved apart from the others.

So everything people build is a **structure**, made of **parts** that join at **openings**:

- **A part** is a rectangle, with a list of what should be so in it. The goals have such lists already (`Want` in `core/src/goals.hpp`). A room, a stretch of tunnel, a shaft, a stairwell and a field are all parts, and differ only in their lists.
- **An opening** is where two parts meet, or a part meets the land: a door, a hatch, or a gap with nothing in it. It belongs to both sides, so nobody walls it up.
- **A structure** is parts joined by openings. It grows by adding a part at an opening that leads nowhere yet.

| | Parts | Openings |
|---|---|---|
| A tower | rooms, one on another | hatches between them, doors at the sides, a hatch on top |
| A street | pairs of towers with a stairwell between them | a door from each floor to the stairwell |
| A mine | a shaft, with level tunnels off it | gaps where they meet |
| A home deep down | a room at the end of a tunnel | a door |

What follows from that, for all of them and written once:

- **Mending:** each part is whole or broken by itself. A tower with no front door has one broken part, and not a whole building of lost homes.
- **Sharing work:** one builder to a small part. More hands means more parts at once.
- **Getting around:** openings are the ways through, and people go around what's between them. A good structure is one that shortens trips, whether it's a stairwell or a shaft.
- **Choosing what's next:** a new home, another floor, a stairwell or a tunnel are all a part to add somewhere, weighed by the time it saves people for the work it takes. That's already in the plan.
- **No litter:** tiles and ladders put down to get somewhere are either part of a structure, and kept and mended, or taken back.
- **Scale:** whoever adds or mends a part looks only at the parts near by.

## What's wrong now

What Dave sees, and why, from the code:

- [x] Too many on one house. Two shared each small home. Now it's one (#95).
- [x] Too far apart. Pairs of towers share a stairwell, with 4 columns before the next.
- [x] Never stacked. Builders add floors, by how far there is to climb and to walk.
- [x] One door. The ground floor has two, and every other floor has one to the stairwell.
- [ ] Sky bridges that are a mess and no way to get around. Probably what's placed to cross a gap or to climb, and left there. It's still so: with 30 builders there are ladders and strips of earth all around the towers.

## What a street looks like

**Dave:** stacked floors with hatches, doors on the upper floors too, a ladder to get to those, and a hatch on top. More than one door to a building.

The ladder goes in a stairwell one column wide between two towers. Doors on both sides open onto it at every floor, so one ladder serves two towers, and along the ground people walk straight through.

    ┌──H─┐   ┌──H─┐
    │ bed D # D bed │
    ├──H─┤ # ├──H─┤
    │ bed D # D bed │
    ├──H─┤ # ├──H─┤
    D     D # D     D
    ─────────────────      H hatch, D door, # ladder

The hatch on top is a way onto the roof, and where the next floor goes.

**Dave,** 29 December 2026: the ground floor is a passage with no bed, towers go in pairs with a few open columns between them, and spare builders wait for a floor. Trees in the way are cut.

## In order

Each is about one PR, and is judged by a picture of a town that a crowd built by itself, as well as by tests.

1. **Parts and openings.** Done. Each goal is one part that lists its openings, and a house is two of them. See "Parts and openings" in [how it works](how-it-works.md).
2. **Growing.** Done. Builders add floors, towers and stairwells by themselves. See "Builders" in [how it works](how-it-works.md).
3. **The same for ways underground.** Done. Miners dig a shaft with level tunnels off it, and steps and short shafts to what they see. Mending is the same code as for a house, but what a miner goes for next is code of its own. See "Mines" in [how it works](how-it-works.md).
4. **No litter.** What's placed on the way somewhere is taken back, or becomes part of a structure if others use it. **Dave,** 29 December 2026: yes, they clean up after themselves, but ladders in mines stay. Done when a crowd's town has no bridges to nowhere, and a mine keeps its ladders.
5. **Not all alike.** Widths and heights that vary with the seed and the place. Small and cheap once parts can be any size, and too early before that.

## Still open

Ask Dave about each before the step that needs it.

- For 4: is the line between what stays and what's taken back whether it's in a part of a structure? That's Claude's suggestion.
