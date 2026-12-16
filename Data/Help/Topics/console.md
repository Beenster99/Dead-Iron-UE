---
id: console
title: Console commands
section: Advanced
order: 10
keywords: console, cheat, debug, command, tilde, spawn, give, fault, weather, clock, ford, flood, spate
---
Press the console key (left of **1**, under Esc) and type a command. Most only work for the host.

| Command | What it does |
|---|---|
| `DI.Give <kind> [amount]` | Puts a thing in your hands, or a tool in hand |
| `DI.SpawnTruck [kind]` | Stands a truck (a Ranger unless you name one) 8 m in front of you |
| `DI.SpawnTrailer [kind]` | Stands a box trailer behind the truck you drive or look at (or 8 m in front of you) |
| `DI.Fault <condition>` | Deals the nearest truck that condition afresh: `batteries`, `fuel`, `stop`, `forded` (after a ford: drowned, water in the fuel, a damp starter) or `healthy` |
| `DI.Faults` | Logs what is wrong with every truck |
| `DI.Bench` | Lays out another set of the bench's things in front of you |
| `DI.Crane` | Stands an engine crane in front of you |
| `DI.TruckAge <0..1>` | How old trucks that arrive from now are: 0 sound, 1 a wreck (rust, slow bolts) |
| `DI.Recovery.Job <bogged, edge or hill>` | Makes the truck nearest you into that recovery job |
| `di.Weather <kind> [hours]` | That weather now (dry, showers, steady, heavy, fog, storm) |
| `di.Clock <hour>` | Sets the clock, 0 to 24 |
| `di.Date <day> [year]` | That day of the year (1 to 366) now, the hour kept: for seeing the seasons |
| `di.TimeScale <x>` | The clock's speed (1 is a 30 minute day) |
| `di.Forecast` | The forecast and the sky's numbers, to the log |
| `di.Fords` | Each ford's depth, current and danger (easy, risky, impassable), to the log |
| `di.Spate <burn 0..1> [river 0..1]` | Puts the burns and the river in spate now; they fall back with the weather |
| `di.WetLook 0` | Hides the puddles in the ruts and the wet tyre tracks (1 shows them again), to compare in a screenshot |
