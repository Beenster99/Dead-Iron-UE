# Engine fault hints

The soundscape's recorded hints for engine faults (Docs/Sound.md "Engine fault hints"), read loose by
`Sim/TruckSound/FaultLayers` (`LoadFaultGrains`) and laid over a truck's own sounds, never in place of them. Each was
chosen by the project's owner from the soundscape sample packs on 2 December 2026.

| File | For | Source |
|---|---|---|
| nail.wav | a dribbling injector's hard knock on its cylinder's firing | generated with ElevenLabs sound effects (paid plan, commercial use), trimmed to 70 ms |
| gasket_tick.wav | a head gasket blown between two cylinders: a tick of escaping gas on both | generated with ElevenLabs, take 3, trimmed to 60 ms |
| exhaust_pop.wav | unburnt fuel banging in the exhaust after a misfire (weak spark), and on a rich engine's overrun | generated with ElevenLabs, 10 Dec 2026 (every sound from ElevenLabs), set to the loudness of the owner's recording it replaced |
| carb_spit.wav | a lean carburettor popping back through its intake | generated with ElevenLabs, trimmed to 120 ms |
| rich_burble.wav | a rich mixture's low woolly burble (loops) | generated with ElevenLabs (loop) |

Mono, 16-bit, 48 kHz. Prompts and the scripts that cut them: the project folder's soundscape/samples-1 and samples-2.
