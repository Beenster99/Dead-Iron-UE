# Engine voice sounds

Made by Tools/sound/make_voice.py, played by Sim/TruckSound/EngineVoice.

- `*_take.wav`: the person's own engine recordings (their idle mixes from the Engine clip mixer), which they recorded
  themselves. The voice uses them firing by firing; it never plays them through.
- `sim/<truck>/`: Engine Simulator renders from the EngineSoundSimulator project's v0.1.0 release pack
  (Beenster99/EngineSoundSimulator, engine-sim-community-ultimate, MIT). Only the steady loops, idle, cranks and catch
  are kept.
