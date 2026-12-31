# Notebook of the ecosystem trials

What was asked, how it was tested, what came out, and what went wrong. Newest last. How the simulation works is in [tools/README.md](../README.md#a-trial-ecosystem-ecosim).

**The question behind all of it:** can critters live by rules that a player can say in a sentence, such as "eats anything red", change over generations, stay understandable, and still keep each other alive?

## Where this stands

Set aside on 31 December 2026, after six experiments. Start here to pick it up. The rest of this file is the evidence.

**What it is for.** Players should one day make critters by saying what they are like, and those should live in a world that goes on by itself: strange rules as fodder for evolution, but the same every time, and never a mystery. Nothing of it is in the game yet. The game's own eco-simulation is on hold in [ROADMAP.md](../../ROADMAP.md).

**What works**
- Rules as data. They mutate, cross, stay valid, and can still be read as a sentence after hundreds of generations.
- Evolution without anybody keeping score. Prey becomes less red when something eats red, and not in the control (1, 2).
- One seed, one history, with energy and minerals that come out exactly.
- A gut. It keeps diets apart without forbidding anything (4).

**What does not:** the three kinds don't last together. The best version keeps them for 100 years in nearly all worlds, and for 200 in about half (14 of 30 in experiment 5, 18 of 30 in 6). Mostly it is Emberling that is lost: it lives on red berries alone, the berries change, and it starves. On the small land Longfright was lost too, in 5 and 6 of those 30 worlds by year 200, and nobody has looked into why. Cornerjaw always lasts.

**Already tried, so don't start there**

| Idea | What came of it | In |
|---|---|---|
| Newcomers from outside | never settled | 1 |
| Small bodies cost more | no clear help | 2 |
| A place of its own for each food | no difference, 9 of 50 either way | 2, 3 |
| Diets that change slowly | delays the end | 2 |
| Diets that never change | works without a gut, but then diets don't evolve | 3, 4 |
| A gut in which half the room gives half the food, or with room for everything | better than the strict gut with berries that spread by themselves, 10 and 13 of 30; not tried with berries that need eaters | 4 |
| Minerals that must come back to the soil | no help | 4 |
| Berries that need their eaters | the best so far | 5 |
| A larger land | delays the end | 6 |
| Seeds that come out with the meal | worse, and why is not known | 6 |
| Berries free to need nobody | they stop needing Emberling | 6 |

**What to ask next,** most promising first
1. **A partner who can't be replaced.** Longfright carries seeds too. Let a gut for fibre digest them, as one for shell already grinds them, so that only Emberling carries them. This needs `"seeds": 1`. If all three then last, there is a rule of thumb for which mixes can live together: a partnership holds if neither side can easily replace the other.
2. **Why seeds that come out with the meal do worse.** Three things changed at once: where the seed falls, that it lives off droppings and not off its carrier's fat, and that one carrier holds several. Change one at a time.
3. **An Emberling that can turn to other food** before it starves. As it is, evolution takes it the other way: its gut goes from 80% for sugar to 98% within a hundred years, and then there is no way back.
4. **Any mix of critters.** These three were made for each other. For players, the question is how to tell beforehand whether a mix will last.

**What was agreed on**
- **Model how something works, never the result one hopes for.** No bonus for red berries. Let red be found, eaten and carried, and see.
- **Tune on seeds 1 to 4, on a control,** never on the version in question. Then change nothing more, fix what counts, and measure on seeds not used before: 1001 and up are free.
- **Change one thing at a time,** with a control beside it.
- **New laws can be turned off,** and then old seeds give their old histories. `run.py check` looks at one of the first and one of the last.
- **Write down what went wrong,** too.

**Where things are**
- `Rule.h`: traits and rules. `ecosim.cpp`: `Laws` explains every setting, and `World::step` says what happens in which order. Seeds are in `eat`, `live`, `drop` and `die`, plants in `growPlants` and `sow`.
- `world.json` is the best version so far, berries that need their eaters. The laws of experiment 6 are in it, turned off.
- `run.py` has a command for each question. `coats` is the best example for a new one: it writes its own table with `keep`. Give each new experiment a new name there, or it writes over an old table.
- `run.py tune` tries laws on the tuning seeds.
- A world of 64 by 64 takes about 30 seconds of one core for 100 years, and one of 128 by 128 about four times that. The runs use half the cores.
- Experiment 3 and the first design of 1 have no command any more, only their tables.

## How to read it

- **The critters.** *Emberling* eats what is over 50% red and smaller than itself. *Cornerjaw* eats what has right angles. *Longfright* eats green things that don't move, and fears what is much taller than itself.
- **"All three"** means that at least 30 of each kind are alive.
- **A year** is 240 steps, with a winter. A hundred years are roughly 150 to 280 generations.
- **Seeds.** Laws are tuned on seeds 1 to 4 or 1 to 8. What is reported comes from seeds that were not used before, and what counts was fixed beforehand, unless it says otherwise.
- **The control for colour** (`--shuffled`): everybody sees the red of another of the same kind. Just as much looks red, but one's own red makes no difference to oneself.
- **The tables** in `records/` have each kind in each world every 25 years, or every 10 for short runs. Numbers such as red, size and gut are in thousandths. `breadth` is how many kinds of things a diet covers, in thousandths; for berries that column holds the energy of a bush.
- **Doing it again.** One seed gives one history, on any computer. Later laws can be turned off in `world.json`, and then old seeds give their old histories. The exceptions are marked.

## 1. Do odd rules lead anywhere? 30 December 2026

**Asked:** is it repeatable, does anything evolve that nobody wrote, can the rules still be read, and do the three kinds live together?

**Red prey, first design: no answer.** Hunter and prey were to evolve side by side for 20 years. In none of the 32 pairs of worlds did both last in both. *Seeds 101–132, `01a_red_first_design.csv`.*

**Red prey, second design.** As with guppies in ponds: the hunters stay the same, in kind and number, and only the prey evolves. Prey went from 60% red to 48%, and stayed at 60% in the control (12 points less, 95% interval 8.5 to 15.1). In 27 of 32 worlds it ended just below 50%, which is where the hunter's rule stops. In the other five it never crossed that line. *Seeds 401–432. The table was written over by a later run, so only these numbers are left.*

**Living together: no.** After a hundred years only one kind was left in all 8 worlds, and newcomers from outside never settled. *Seeds 201–208, `01b_alone_or_strays.csv`.*

**Eating everything.** Where a wide diet cost nothing, Emberlings alone were left in all 8 worlds after 20 years. *Seeds 301–308, `01c_eating_costs_or_not.csv`.*

**What went wrong**
- The first law against eating everything counted how *much* of the world a diet covered, so eating grass was punished. It now counts *kinds* of things.
- Pickiness was measured at half hunger, so "or anything at all when I am starving" cost nothing. Evolution found that in several worlds. With the gap closed it still evolved, so it is worth its price.
- Results from before that gap was closed can't be repeated exactly.

## 2. Three laws to keep the peace. 30 December 2026

**Asked:** do costly small bodies, a place of its own for each food, and diets that change more slowly (one in 200 young instead of one in 12) keep all three kinds alive?

| All three alive, of 20 worlds | Year 25 | Year 50 | Year 100 |
|---|---|---|---|
| none of the three | 1 | 0 | 0 |
| all three laws | 10 | 6 | 3 |
| small bodies cheap | 7 | 3 | 1 |
| the same food everywhere | 16 | 12 | 6 |
| diets change fast | 2 | 1 | 0 |

**Answer:** a little. Slow diets matter most. *Seeds 501–520, `run.py long`, `02a_three_laws.csv`.*

**Red prey again,** under these laws: 43% where red is seen, 60% in the control, less red in all 30 pairs that could be compared. *Seeds 401–432, `run.py red`, `02b_red_under_new_laws.csv`.*

**What went wrong:** the four tuning worlds all kept their three kinds for 32 years, which flattered the laws.

## 3. A surprise that was chance, and one that was not. 30 December 2026

**Asked:** do places of their own do harm, as it seemed? And what if diets never change?

| All three alive, of 30 worlds | Year 25 | Year 50 | Year 100 |
|---|---|---|---|
| places kept | 24 | 17 | 6 |
| the same food everywhere | 24 | 15 | 3 |
| the same food everywhere, diets fixed | 28 | 28 | **28** |

**Answer:** places make no difference; over both rounds it is 9 of 50 either way. Diets that change are what ends the peace: they drift towards the same food, and the kinds begin to eat each other. *Seeds 601–630, `03_places_and_fixed_diets.csv`.*

## 4. A gut. 30 December 2026

The idea came from outside: let chemistry do the policing. What a critter goes for is its **diet**, and what it gets out of it is its **gut**, with room for 100 in all: fibre, sugar, meat, shell, and clearing poison. Half the room gives a quarter of the food. What is no good fills the stomach.

**Asked:** does a gut keep diets apart when diets may change?

| All three alive, of 30 worlds | Year 25 | Year 50 | Year 100 |
|---|---|---|---|
| no gut, diets change | 24 | 12 | 2 |
| no gut, diets fixed | 30 | 30 | 30 |
| gut, diets fixed | 30 | 10 | 0 |
| **gut, diets change** | 30 | 13 | **1** |
| half the room, half the food | 30 | 25 | 10 |
| room for everything | 30 | 24 | 13 |
| gut, and minerals that have to come back to the soil | 29 | 12 | 0 |

It looked like a failure, but only Emberling died out, and of hunger. It had come to live on berries alone, and the berries became less red. So, not planned beforehand, the same worlds were run with the control for colour, where hiding does not pay:

| Hiding does not pay | Year 100 |
|---|---|
| no gut, diets change | 2 of 30 |
| gut, diets fixed | 29 of 30 |
| **gut, diets change** | **28 of 30** |

**Answer:** yes, the gut keeps diets apart. What starved Emberling were berries that hid. *Seeds 701–730, `run.py gut` and `run.py hide`, `04a_gut.csv` and `04b_hiding_does_not_pay.csv`.*

**Also:** poison never went with red as a warning. The takeover expected with room for everything did not come. This world has more sun than the earlier ones, so its numbers don't compare with those of 1 to 3.

**What went wrong:** the first gut was so harsh that two kinds starved within six years. It was softened with fixed diets only, so that the version in question got no help.

## 5. Berries that need to be eaten. 31 December 2026

Real berries are red because they want to be found. Now bushes wither after about ten years, rarely spread by themselves, and grow from seeds that somebody ate and carried to where there is room. Nothing rewards red.

**Asked:** does it then pay to stay red, and does Emberling last?

| All three alive, of 30 worlds | Year 50 | Year 100 | Year 200 |
|---|---|---|---|
| berries spread by themselves | 13 | 3 | |
| **berries need their eaters** | 30 | **29** | 14 |
| bushes wither, but spread easily alone | 2 | 0 | |
| need them, diets fixed | 30 | 25 | |
| need them, no gut | 17 | 6 | |
| need them, own colour makes no difference | 30 | 22 | |

**Answer:** yes for a hundred years, and it is the need that matters, not the withering. Berries were 57% red after a hundred years, against 54%. But by year 200 half of the worlds had lost a kind. *Seeds 801–830, `run.py berries`, `05_berries.csv`.*

**What went wrong:** the deaths called `frost` were first read as cold instead of hunger. They are critters that ran out of fat while out in the frost, so they are hunger too, at the worst time of the year.

## 6. Berries that may stop needing anyone, and a larger land. 31 December 2026

Until now a seed was carried until there was room for it, and was lost if its carrier died. Now it can come out with the meal it came in with, or where the carrier dies, and grows if there is room. Two traits of berries can also change from bush to bush: how tough the coat of the seed is, and how easily a bush spreads by itself. Both cost growth. The coat is shell, like any other shell, so it fills the stomach of who can't digest it, and a gut for shell grinds the seed.

**Asked:** does the partnership between berries and Emberling hold when berries are free to leave it? And does a land four times as large help? What counts, fixed beforehand, is all three alive after 200 years.

| All three alive, of 30 worlds | Year 50 | Year 100 | Year 150 | Year 200 |
|---|---|---|---|---|
| seeds carried until there is room, as in 5 | 30 | 27 | 21 | **18** |
| the same, larger land | 30 | 30 | 28 | **17** |
| seeds come out with the meal | 26 | 24 | 16 | **6** |
| and coats and spreading change | 25 | 8 | 2 | **1** |
| and changing, larger land | 30 | 26 | 11 | **2** |

**Answer:** no, to both. *Seeds 901–930, `run.py coats`, `06_seeds_coats_and_land.csv`.*

- **Berries leave.** On the small land, new bushes that came from a carried seed fell from 213 a year in year 25 to 137 in year 200, and those from a bush itself rose from 103 to 229. Spreading by themselves went from 21 to 28, and coats from 11 to 19, on a scale to 100.
- **They have another carrier.** Longfright eats berries too, though it gets little out of them. Where coats and spreading change, its share of the berries eaten went from 12% in year 25 to 77% in year 200. Part of that is only because Emberling is gone.
- **Berries turn from red to green,** in all five versions: from 60% red and 45% green to 53 to 56% red and 54 to 61% green. Longfright goes for what is over 50% green, so berries drift out of the diet of one carrier and into that of the other. That this is why they turn green is a guess, not tested.
- **A larger land delays the end, and does not prevent it.** With changing berries, all three were there in 26 worlds instead of 8 after 100 years, but in 2 instead of 1 after 200. On the large land it was always Emberling that was lost, never Longfright.
- **Seeds that come out with the meal make it harder,** 6 worlds against 18. Why is not tested. Besides where the seed falls, it also lives off the droppings now instead of the fat of its carrier, and one carrier can hold several.
- **It is not a hard winter.** Where Emberlings last, they go into the frost with about 60% of their fat all along. What falls is their number: with changing berries on the large land from 407 in year 25 to 222 in year 100.

**With care:** "at least 30" is an easier line on the larger land. At the same density, 120, Emberling lasts there in 16 worlds without changing berries, and in 1 with them.

**What went wrong:** the first larger land had 62% stony ground instead of 34%, since the hills are measured against the highest one. That was found and mended before the run. Coats started at 20 of 100 at first, which was too much for Emberling in one of four tuning worlds; they start at 10. That was tuned on the version in question, which these trials otherwise avoid, and it helped that version, so its poor result is not due to it.

**Next to ask:** whether the partnership holds if Emberling is the only one who can carry seeds, or carries them better. That tells apart a partner who can be replaced from one who can't.
