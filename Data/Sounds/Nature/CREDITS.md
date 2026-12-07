# The outdoors, recorded

The soundscape's recordings of the outdoors (Docs/Sound.md "The outdoors, recorded"), read loose by
`Sim/Ambience/NatureRecorded.cpp` (`LoadRecordedNature`) in place of the computed wind, trees, rain and bird calls.
The computed voices still set how hard it blows, the gusts, the trees' share and how hard it rains; the recordings
give the sound. Generated with ElevenLabs sound effects (paid plan, commercial use) on 7 December 2026, dry.
Loops are seamless, 5.6 s, levelled to -14 dBFS rms; each bird call is levelled to -20 dBFS while it sounds.

| File | For |
|---|---|
| wind_soft.wav, wind_strong.wav | the wind, crossfaded by how hard it blows |
| trees_leaves.wav, trees_needles.wav | broadleaves and conifers in the wind |
| rain_light.wav, rain_heavy.wav | rain on open ground, crossfaded by how hard it rains |
| rain_roof.wav | rain on a cab's or the shed's roof |
| bird_<kind>_0..2.wav | chaffinch, blackbird, wood pigeon, cuckoo, curlew, oystercatcher, tawny owl |
| thunder_0..1.wav | rolls of thunder (Weather/DISky.cpp), duller the further off |
