# The trucks' speed: why they crawl, and a plan

The owner, 16 November 2026: "Still feel like the trucks are too slow. The big six-wheeler overhead cab crawls around ... it's like a 1980s truck, and I just can't believe it's so slow. Is there some kind of friction setting that's too high? ... I want the trucks to go a little bit more than 40, or a little like realistic based on the real trucks. But to be able to go into low range and then crawl up and down hills is required. What's the cause? And come up with a plan to fix it."

**Status:** the owner's answer, 16 Nov 2026: "No gentler roads, go for realism on all other points." **Stages 1 and 2 are built (change set 87)**, with two changes from the tables below found on the way (see "As built" at the end); stage 3 is not to be done.

## What was measured

Every vehicle was driven by a test driver (flat out, changing up near the top of the revs and down when they sag, at most once every 2 s) for two minutes up the estate's track from the yard (seed 12345, the drive the tests use), new, and as worn as a start truck gets; and flat out on the flat test field. In km/h:

| | gearing's top (4th, high range) | first gear, low range | flat field: 0-40, top | estate track: top reached | where she sat on the track |
|---|---|---|---|---|---|
| Ranger (7 t, 150 hp) | 65 | 3.5 | 8 s, 62 | 30 | 3rd |
| Surveyor (9.8 t, 207 hp) | 49 | 2.6 | 9 s, 48 | 38 | 4th, labouring |
| Carrier (9.5 t, 226 hp) | 53 | 2.9 | 8 s, 52 | 40 (29 worn) | 4th |
| **Drover (17.5 t, 223 hp)** | 52 | 2.8 | 12 s, 50 | **22** | **3rd, flat out** |
| Scout (1.6 t, 68 hp) | 95 | 6.6 | | 53 | 4th |
| Wayfarer (1.95 t, 128 hp) | 134 | 9.7 | | 60 | 4th |

And the track: of its first 1.2 km from the yard, **only 14 % is gentler than 6 %; 44 % is steeper than 9 %, and 10 % steeper than 12 %.**

## The cause

**Not friction.** On firm ground the trucks roll at 1.5 % of their weight (right for truck tyres on gravel); the track's own softness (0.04) adds little; the engines' friction is a real diesel's since change set 84. On the flat they all pull to their gearing's top quickly (the Drover 0 to 40 in 12 s).

**Three things, in order:**

1. **The gearbox.** Four gears with big steps between them, the biggest from third to top (2.1 to 1). On a hill a heavy truck can't hold top gear, so she falls back to third, whose top is 23 to 31 km/h, and stays there flat out. The Drover sat in third at 20 km/h for most of the climb; each time the driver tried fourth her revs fell from 2,400 to about 1,000 and she could not pull. The 1980s trucks the Drover and the Carrier are modelled on had six speeds or more (as well as a two-speed transfer box), so there was always a gear near the speed the hill allowed.
2. **The gearing's top is low.** 49 to 53 km/h flat out in top for the three big trucks, 65 for the Ranger. Their real counterparts did about 75 to 85 (a 1980s six-wheeled recovery truck or plant lorry), 70 (a 1960s army 4x4), 50 to 55 (a 1950s heavy recovery tractor).
3. **The estate's track is steep almost everywhere.** On a 9 % grade a 17.5-tonne truck with 223 hp cannot go faster than about 30 km/h even with the perfect gear: that is the physics, and right. With the gearbox she has, she gets 20.

Smaller: **worn tyres.** A start truck often has a tyre or two soft or flat (her wear). The worn Carrier's top on the track fell from 40 to 29. The foot pump (key 5) puts them right; the mechanic (H) already says when she is down on a tyre.

## The plan

**Stage 1: each kind her own gearbox, with as many gears as her kind had.** The Drover and the Carrier (1980s) get six forward gears; the Wayfarer (1980s) five; the Ranger, the Surveyor and the Scout keep four (their era), but with even steps between them. The H-gate grows a plane for the extra gears (R | 1 2 | 3 4 | 5 6), drawn and felt in the hand as now; the gear plate on the dash shows her own pattern; the desktop keys and the controller's bumpers step through her own gears; the readout names them. In the trucks, the long stick stays (the owner likes it); the gate is wider by one plane, so the cab study is run again for it.

**Stage 2: her own top speed, with the crawl kept.** Each kind's overall gearing set for her kind's real top speed, and her low range raised to match so that first gear in low range is still a walking-pace crawl:

| | top, now | top, proposed | first low, now | first low, proposed | gears |
|---|---|---|---|---|---|
| Ranger | 65 | 70 | 3.5 | about 3.5 | 4, evenly stepped |
| Surveyor | 49 | 55 | 2.6 | about 2.6 | 4, evenly stepped |
| Carrier | 53 | 80 | 2.9 | about 3 | 6 |
| Drover | 52 | 80 | 2.8 | about 3 | 6 |
| Scout | 95 | 95 | 6.6 | about 4 | 4 |
| Wayfarer | 134 | 135 | 9.7 | about 5 | 5 |

(The two cars' first gear in low range is fast for crawling: 6.6 and 9.7 km/h. Real ones of their kind crawl at about 4 to 5.)

Expected: on the 9 % climbs the Drover from about 20 km/h to about 28; on the flat the big trucks to 75 to 80.

**Stage 3, the owner's call: gentler valley roads.** The estate's tracks are laid with a grade limit of 11 % everywhere, so nearly all the drive is a climb. The valley roads could be held to about 6 %, leaving the hill track beyond the far gate as steep as now (where low range belongs). Changing it changes every estate's map for the same seed number.

**How each is checked:** the drive above made into a test (each vehicle up the estate's track: she must reach a set speed on the climbs, and on the flat field her new top), the low-range crawl and the hill starts in the existing tests, the gear tests for every gear, and the cab study for the wider gate. In the headset and on desktop: the owner.

## Questions for the owner

1. **Stages 1 and 2 together?** (Stage 2 alone would raise the tops but make the gaps between the four gears bigger, so the climbs would get no better.)
2. **The gear counts and tops in the table**, or other numbers?
3. **Stage 3, gentler valley roads**: yes or no?

## As built (change set 87)

| | gears | step between gears | top | first low | on the estate's climb from the yard (mean, a test driver): before, after |
|---|---|---|---|---|---|
| Ranger | 5 | 1.60 | 70 | 3.5 | 27, 32 |
| Surveyor | 5 | 1.61 | 55 | 2.6 | 30, 28 |
| Carrier | 6 | 1.55 | 80 | 3.0 | 29, 34 (worn 25, 32) |
| Drover | 6 | 1.56 | 80 | 3.0 | 19, 24 |
| Scout | 4 | 1.82 | 95 | 6.6 | 44, 44 |
| Wayfarer | 5 | 1.56 | 134 | 9.7 | 53, 56 |

**Changed from the plan:**
- **The Ranger and the Surveyor have five gears, not four.** Evenly stepped over their range, four gears are 1.82 apart: the very gap the owner found too long from second to third (change set 83). Army and recovery trucks of their time often had five.
- **The cars' crawl is kept** (6.6 and 9.7 km/h at full revs in first low): checked against real short 4x4s and wagons of their kind, that is what they did. The plan's "about 4 to 5" was wrong.
- **The Drover has a 1980s recovery truck's engine**: a 14 litre turbocharged six of about 290 hp (1160 N m at 1300 rpm) where she had an 11 litre of 225. With six gears alone her climb went from 19 to 20 km/h: traced, she was in fourth at 1,750 rpm on full fuel and full boost, making 150 of her 166 kW: power-bound, not gear-bound. 225 hp is a 1960s heavy recovery truck's; the 1980s ones she is modelled on had 290 to 305.

The Surveyor is a little slower on the climb than before (30 to 28): her old fourth, now her fifth, was taller; on the climb she runs in her fourth. She is the 1950s one, the slow one by design.

The gear stick: the gate takes each box's gears (`gearSlots`, `gatePattern` in `controls/GearStick.ts`); the cab study was run again for the wider gates (the Wayfarer's short stick 2 cm further left, for her fifth). The gear plates of the Drover, the Wayfarer and the Scout were behind the dash's map (they had been since those cabs were drawn): moved clear; the Scout's lies on her tunnel beside the stick.
