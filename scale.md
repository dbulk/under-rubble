# Scale

How Under Rubble could have a million people in it, or far more. Written by Dave and Claude on 31 December 2026. **It's an idea on paper and not a solution: none of it is built or tested, and a review found serious holes** (see [What the review found](#what-the-review-found)). What's Dave's direction and what's Claude's suggestion is marked. Where this and the [plan](plan.md) disagree, this is newer.

## In short

1. **Simulate in full only what the player sees.**
2. **Everywhere else, keep a few facts about each place,** such as "300 people, makes iron gear, short of wood", and move them on with odds.
3. **The odds come from measuring verbs:** how groups of people behave in given conditions, from many full simulations.
4. **What a place is drives both what flows out of it and what's found there.** Workers clad in iron arrive from the east for the same reason that there are forges when you go and look.
5. **When the player looks, make a place that fits** its facts and all they've seen before. From then on it's settled.

> You leave a village and come back. After a minute, it looks just as you left it. After ten years, only the big things have to match: the tower you built, the friend you made, that it's a mining village. The rest can be made up to fit.

It doesn't have to be real. It has to be interesting, hang together, and answer to what the player does.

## The goal

Dave:

- **Large scale is a core goal, and the novelty of the project.** So copying how other games do it can't be the answer.
- **Surprising and interesting results** that depend on the player's choices, from a world that at least appears to organize itself.
- **Scale isn't one number.** A million active characters is a good stand-in for it, and he'd like to go far beyond.
- **It's also how much there is to do:** in the order of 1,000 actions, dozens of kinds of bricks and hundreds of ways to craft.
- **Use advanced math, algorithms and hardware,** such as vectorized math and compute shaders, and not only a loop with parts bolted on.

What won't get there, also from Dave:

- **Brute force.** A million people in a 50 ms tick, one at a time, is 50 nanoseconds each.
- **Tuning today's game for scale.** Early on most of the work is finding ways. If the late game is about something else, that's the wrong problem.

## The ideas

### Observing settles things

Dave: a region that isn't watched may turn out differently than if it had been, and observing a result can be what determines it. **Observing isn't only moving the camera.** It's also any result that affects something else we observe. If the total population is known, a scan has to find each person. If the next region keeps producing workers, they have to turn up here.

Dave: contradictions are hard to make. If iron exists and workbenches can be destroyed, the player can't prove there was never a forge. **Only what can be proven wrong has to be avoided.**

What the player can prove, and what therefore always holds: what they saw, built, took, sent or destroyed, who they know, and totals they were shown.

### Verbs, not nouns

Dave: measure how groups of workers behave, and not what towns look like, and play it back fast. Claude: verbs can be combined, so a town nobody has seen is a new mix of known ones. Today's numbers won't carry over to a richer game, but the method does.

Two examples from Dave:

- **Building:** from what flows in and out and how many work on it, estimate how much gets built and of what kind. Which buildings and where is settled when it comes into view.
- **Travel:** someone nobody follows arrives after an average time, whatever the real route would have been.

Claude: always draw from the spread and don't use only the average. The surprises are in the spread.

### What a region is

Dave asked whether it has to be a fixed group of tiles, or is whatever we haven't observed and the time since. Claude: **it's better seen as a gap in what's been observed,** and what must be kept about it is what still matters from when it was last seen. That shrinks with time:

| Since it was seen | What still matters |
|---|---|
| seconds | nearly everything |
| an hour | stocks, tools, buildings, who lives there |
| years | what kind of place it is, what was built to last, what the player changed |

The model below uses fixed regions, as they're simpler. Dividing and merging them as needed isn't worked out.

### Quiet times

Dave: if a tick needs only 20 of its 50 ms, use the rest to work out what will probably be looked at next.

Claude: make **drafts**, and don't settle them. A draft is thrown away when the place has changed enough, and settles only when it's observed. If drafts were settled early, the player's later choices couldn't change them, and a faster computer would get a different world. Every roll comes from the seed, the place and its state, so a draft can be made again and needn't be saved.

### Where people are simulated in full

- **Only those with something to decide.** Dave: many are busy in any tick. The simulation still visits everyone in each one (`Sim::tick`).
- **Decisions can wait.** Dave: the tick is a hard limit, and what doesn't fit moves to later ones. This only covers busy moments: **the average must stay under the limit.** Claude: count the limit in work and not in time, or computers get different results, and make sure nobody waits forever.

## The model

The maths behind that, which is Claude's part. Each result is marked **true in the ideal model** (known maths, but not shown to hold for this game), **assumed** (true only if the game is made that way) or **unknown**. Nothing here is proven for the game.

### 1. What there is

The unseen world is divided into places $v$, called regions here, joined by edges $e = (u, v)$. Time goes in steps of $\Delta$, much longer than a tick. Going along an edge takes $d_e \ge 1$ steps.

| | | Example |
|---|---|---|
| $X_v(t)$ | the **state** of a region: a few traits and amounts | makes iron gear; 300 people; stock |
| $O_e(t)$ | what **flows out** along an edge | 12 workers in iron |
| $I_v(t)$ | what **arrives**: every $O_{uv}(t - d_{uv})$ | |
| $U_v(t)$ | what the **player** did there | dug out the ore |
| $D_v(t)$ | the **detail**: tiles, buildings, each person | |
| $F$ | the **facts**: all that has been shown | |

### 2. One law for everything

$$P(X, O, D \mid U) = \prod_{t, v} \underbrace{K(X_v(t{+}1) \mid X_v(t), I_v(t), O_v(t), U_v(t))}_{\text{how it changes}} \; \prod_{t, e} \underbrace{R(O_e(t) \mid X_u(t))}_{\text{what flows out}} \; \prod_{t, v} \underbrace{\Lambda(D_v(t) \mid X_v(t), U_v)}_{\text{what's found inside}}$$

(As written, the detail is drawn anew at each step. What has been seen has to carry over, which is what $F$ is for.) $O_v$ is everything that leaves $v$, so that whoever goes is taken off its count. This is a dynamic Bayesian network. Two things follow:

- **No circles (true in the ideal model).** Since $d_e \ge 1$, a region at $t+1$ depends only on things at $t$ or before, even if two regions feed each other. So the world can always be carried forward, all regions at once.
- **Flow and view agree without checking each other (true in the ideal model).** At any one step, given $X_v(t)$, they're independent: $P(O, D \mid X) = P(O \mid X)\,P(D \mid X)$. Neither has to be worked out from the other, as they share a cause. That's for one step only: a place seen before also has to fit what was seen.

**$X$ has to be rolled once and shared.** If the flow and the view each rolled their own 80%, they'd disagree $2 \times 0.8 \times 0.2 = 32\%$ of the time.

### 3. Looking

To see something is to learn that an event $A$ is so. The facts grow to $F \cap A$, and the world's law becomes $P(\cdot \mid F \cap A)$.

- **A contradiction** is showing something with $P(A \mid F) = 0$. Nothing else is one. A worker with an iron pickaxe and no forge in sight is unlikely, not impossible. This is Dave's point that the player has no proof.
- **Never contradicting (true in the ideal model).** If each thing shown is drawn from $P(\cdot \mid F)$, then $P(F)$ stays above 0 forever.
- **The order of looking doesn't change the odds (true in the ideal model).** $P(A)\,P(B \mid A) = P(B)\,P(A \mid B)$. So looking settles *which* world this is, and never makes any world more likely. That's what's left of "looking doesn't change the outcome". It holds as far as the draws are exact. What the player does after looking can of course change things.

**Odds sharpen by themselves.** Say 90% of the workers from an iron region wear iron, and 5% from any other. One arrives in iron:

$$P(\text{iron region} \mid \text{seen}) = \frac{0.8 \times 0.9}{0.8 \times 0.9 + 0.2 \times 0.05} = 98.6\%$$

**Rolling early or late is the same (true in the ideal model).** A roll that nobody has seen can be made at any time without changing the odds of anything, which is known as the principle of deferred decisions. Keeping odds open and updating them for a whole web of regions is expensive, as they all become entangled. So Claude's suggestion:

- **Roll the state $X$ as time goes,** for every region. It's small, and the player can't tell it from odds left open.
- **Roll the detail $D$ only when it's looked at.** It's huge, and mostly never needed.

Then what's looked at comes after its cause. On a return visit, though, the new detail has to fit the old and all that happened since, and there's no method for that yet.

### 4. Where the odds come from: verbs

If someone writes the 80%, this is a world generator, and nothing organizes itself. It has to come out of $K$, and $K$ is built from verbs that are measured in the full simulation.

A **verb** $a$, for a group of $n$ people in conditions $c$ (tools, distance, stock, tiredness), is:

| | |
|---|---|
| $\pi_a(c)$ | the share of the group who choose it |
| $T_a$ | how long it takes once, with its spread |
| $Y_a$ | what it uses and makes once, with its spread |

**Playing one back.** With $m = n\,\pi_a(c)$ people repeating it for a time $h$, what they make comes to

$$M \approx \mathcal{N}\!\left(m h\, r,\; m h\, s^2\right), \qquad r = \frac{E[Y]}{E[T]}, \qquad s^2 = \frac{\mathrm{Var}(Y - rT)}{E[T]}$$

This is the central limit theorem for renewal-reward processes (**true in the ideal model**, for independent repeats, as $h$ grows). **It costs the same for 10 people or 10,000, and for a minute or ten hours.** Groups too small for it are drawn one by one, which is cheap as they're small.

**How long a jump can be.** Until conditions change enough to matter: the largest $h$ for which every $\pi_a$ and $r_a$ moves by less than some fraction, such as 5%. Chemistry simulations choose their steps this way (tau-leaping).

**Changes of character.** A region takes up a trait $z$ at a rate $q_z(c)$ that depends on its conditions:

$$P(\text{it happens within } h) = 1 - e^{-\int_0^h q_z(c(s))\, ds}$$

That's what 80% means: ore in the ground, coal coming in and smiths among the newcomers raise $q$, and over ten hours it adds up to 80%. The player changes the odds by changing the conditions.

**All verbs at once.** The shares and rates can be one formula with a table of weights: conditions $\times$ weights = how likely each activity is. So 1,000 verbs are 1,000 rows of data and one matrix multiplication, with no code for each.

**Measuring.** A rate is estimated by how often something happened divided by the time spent in those conditions. The error is about $1/\sqrt{\text{times seen}}$, so 400 times gives 5%.

### 5. Where organizing itself comes from

One region's change alters what flows to its neighbors, and so their conditions and their odds. Let $J_{uv}$ be how many times $v$ is expected to change because $u$ did, and $\rho$ the largest eigenvalue of $J$ in size. For changes that spread like a branching process:

- **$\rho < 1$:** each change dies out, after $1/(1-\rho)$ changes in all if every region is alike. The world is a patchwork of accidents.
- **$\rho > 1$:** one change can sweep the world. Everywhere may end up the same.
- **$\rho$ just under 1:** most changes stay local, and a few become large. This is where trades, clusters and eras would come from.

So **how interesting the world is may come down to a number we can measure and tune.** In a world of many regions this is close to a reaction-diffusion equation, a kind of PDE known for making patterns by itself. That the middle case is the most fun is a guess (**unknown**). It's also the clearest test that things organize themselves: with the flows between regions cut, the pattern should disappear.

### 6. How wrong it gets

**When a summary is exact.** Let $P$ be the full rules over some time, and $Q$ the summary's. If

$$\Lambda P = Q \Lambda$$

then filling in a region and living through that time gives the same odds as moving the summary on and then filling it in. This is intertwining (Rogers and Pitman, 1981). Ours will only be close.

**Errors needn't pile up (true in the ideal model).** Say one step adds an error of at most $\varepsilon$, and the rules forget the past at a rate $\gamma$: any two starting points come closer by a factor $1 - \gamma$ each step. Then

$$e_{t+1} \le (1 - \gamma)\, e_t + \varepsilon \quad\Rightarrow\quad e_t \le e_0 (1-\gamma)^t + \frac{\varepsilon}{\gamma}$$

So the error levels off, however long nobody looks. But what makes errors fade makes the player's choices fade just as fast. Boyen and Koller (1998) showed the same kind of result for approximate odds in networks like this one. **Where it's weak:** a region that can settle into two lasting states, thriving or starving, hardly forgets, so $\gamma$ is near 0 there and errors do build up.

**Whether a summary holds enough.** It does if the past adds nothing to it:

$$I\big(X(t{+}1);\ \text{past} \mid X(t), I(t), U(t)\big) = 0$$

This isn't enough alone, as a summary that never changes would pass. It also has to predict what flows out and what the player would find. If the past still helps to predict, something is missing from $X$. **How small $X$ can be with 1,000 things to do is one of the two largest unknowns.**

### 7. Finding everyone

- **Each person is counted once.** With rolled states, a total is the sum of the regions and of everyone on the way between them. Inside a region of $N$ people, split them down a tree of places: $N_{\text{left}} \sim \mathrm{Binomial}(N, p_{\text{left}})$, and the rest go right. The total is kept exactly, and finding one person takes about $\log_2$ of the number of places (**true in the ideal model**).
- **People of a kind are interchangeable** until someone is noticed. A person who has been seen is taken out of the count, given a name and followed as themselves. That needs the game not to tell two such people apart beforehand (**assumed**).
- **Leaving and coming back.** Filling in and then summing up must give the summary it came from: $\Pi(\Lambda(X)) = X$. Otherwise people could make things appear by looking away and back.

### 8. Is it quantum?

It's close in feel. Things are undecided until observed, observing settles them, and settling one thing settles others far away. The maths is ordinary probability, though. Quantum odds can cancel each other out, and nothing here does. That helps us: in quantum physics, results can't in general have been fixed in advance, while here they can, and nobody could tell. That's why rolling early is allowed.

## What it costs

Rough sums, with guesses for how many conditions, how often and how much per tile.

**Moving the world on:** regions × verbs × conditions. For a million people in 1,000 regions, with 1,000 verbs and 30 conditions, that's 30 million multiplications each time. Once every 10 seconds, it's 150,000 a tick: about 0.15 ms on one thread, or 1.5 ms if everything around it costs ten times as much. **No GPU needed.** A billion people would take 1,000 times that, which needs a GPU, and 4 GB if each region keeps 1,000 numbers.

**Filling in a view:** what's on screen. 20,000 tiles at 100 nanoseconds each are 2 ms. Making it believable is on top of that, and nobody knows how much it is. To keep it bounded, divide from the top, with each part fitting inside the last and nothing retried: town, districts, buildings, rooms. Each verb says as data what it leaves behind, such as "smelting: a furnace, slag, a coal pile", so there's one method and not a rule for each.

**Full simulation:** people in view, as now.

## Saving

Dave: what's been seen has to be saved, so saves will grow. Save far less often, look into compression, and maybe a fast database.

Now a save is the state of the world, written every 10 seconds, with only the changed chunks but everyone in full. All orders are kept beside it, and that list only grows.

| | Rough size, uncompressed |
|---|---|
| 1,000 regions with 1,000 numbers each | 4 MB |
| 10,000 screens seen, at 2 bytes a tile | 400 MB |
| A million people in full, at 100 bytes each | 100 MB, which this design avoids |

Claude: a save grows with what was seen and changed, and not with the population. It's read and written a place at a time, which the browser's IndexedDB does already. Questions about amounts are answered by the totals and flows. A real database is only worth it for questions about many named people and their past, so keep all saving behind one part of the code and decide later. The best compression is likely the game's own rules: save only how a place differs from what they'd fill in.

## What this changes in the plan

- **"Looking doesn't change the outcome"** is gone. Looking settles it, and may shift the odds too, unless the summary matches the full simulation exactly.
- **Exact replays from the seed and orders** need what was looked at recorded too.
- **The target** is a million as a stand-in, and beyond, in place of hundreds of thousands.
- **Building for 1,000 and stress testing at ten times that** can't show whether the design scales.

## How sure we are

- **Very:** the basic probability, as maths.
- **Fairly:** that amounts in places nobody sees, such as wood, food and rooms, can be worked out cheaply.
- **Not:** everything else, including that this gets to a million people with 1,000 things to do. It rests on the first two unknowns under "Still open".

## What the review found

By a fresh Claude session on 31 December 2026, told to find the holes. It's another language model and not an outside expert. It called the core idea fixable and oversold. None of this is fixed above:

1. **What the player sees never feeds back into a place's state.** You meet a friend and leave, the village starves, and nothing says whether they lived.
2. **Errors fade only as fast as choices do,** and the setting where small changes grow large is where errors grow too.
3. **Looking can shift the odds.** If a village starves more slowly in the summary, looking away saves it.
4. **A few conditions may not predict what people do,** which is the central bet. The same 1,000 people had 14 beds when they started spread out and 46 when they started together.
5. **Verbs aren't independent.** People share shafts, wood and bad luck, which the formula leaves out. Without shared luck, big groups hardly vary, so there'd be few surprises. The share of *choices* is also not the share of *time*, which the formula needs.
6. **People and goods don't add up yet.** Someone can leave by two roads at once, and two groups can spend the same wood.
7. **The same cost for any size** rarely applies: with 1,000 people and 1,000 verbs, it's about one person for each.
8. **Drafts can differ between computers,** unless they're made from a rounded state.
9. **Self-organization isn't shown.** It could end up a good world generator, as a place can't become a kind that nobody listed. A low $\rho$ isn't always safe either, and the link to reaction-diffusion is only asserted.
10. **Measuring is far bigger than it sounds:** about 12 million events for 1,000 verbs and 30 conditions, if conditions simply add up, and far more if they don't.
11. **The costs leave things out,** such as goods on the way, sharing out stock, and people off screen that those on screen depend on.

It held up: one state behind both what flows out and what's found, settling the state early and the detail late, travel time breaking circles, and splitting a known headcount.

## Still open

Nobody knows these yet, the most important first:

1. **Can people's behavior be predicted from a few conditions,** with 1,000 things to do that depend on each other? Groups may affect each other in ways the conditions miss.
2. **Is there little enough that never stops mattering?** That decides how small a region's state can be.
3. **How to fill in a place that looks lived in** and fits everything seen before, fast enough to follow the view.
4. **What happens at the edge** between full detail and a summary, and when a place goes from one to the other.
5. **When averages fail:** small groups, and towns that could go either way.
6. **When regions can be divided or merged.** Merging forgets who was next to whom, which clusters are made of.
7. **Is it fun?**

Dave decides these:

1. **How much replaying is worth keeping.** The tests and the lab count on it.
2. **Can the player gain by looking away?** Someone may get past an obstacle ten times faster when nobody follows them.
3. **What stays exactly as it was seen,** and for how long.
4. **Does everyone have a history,** or only once someone looks? The plan says anyone can be taken over at any time.
5. **WebGPU:** needed, or a bonus? Not every browser has it.

## Judging an idea

Claude's suggestion. Ask of any design that claims to scale:

1. What does its cost grow with? If it's the number of people, it isn't the answer.
2. Does it hold with 1,000 things to do, or only with what's in the game now?
3. Do the player's choices still change what happens out of view?
4. Can it still surprise?
5. What does it add to a save?
6. What about it is proven, what is tested, and what only sounds right?

## Sources

- X. Boyen and D. Koller, [Tractable Inference for Complex Stochastic Processes](https://arxiv.org/pdf/1301.7362), UAI 1998.
- L. C. G. Rogers and J. Pitman, *Markov functions*, 1981. Seen only through later papers, such as [this one](https://arxiv.org/pdf/1610.01524).
- D. Gillespie and L. Petzold, [Improved leap-size selection for accelerated stochastic simulation](https://cse.cs.ucsb.edu/sites/default/files/publications/leapsizeselection03.pdf), 2003.
- [Renewal-reward processes with a central limit theorem](https://arxiv.org/pdf/1408.1530). The formula for $s^2$ is the standard one, from memory, and agreed with a quick simulation to within 2%.

These were found after the idea, to support it. The reviewer read the relevant parts of the linked ones: they're real and relevant, but stretched. Their guarantees are for cleaner settings than ours.
