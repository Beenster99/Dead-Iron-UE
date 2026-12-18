# Workshop sounds

Every sound here is generated with ElevenLabs sound effects (paid plan, commercial use). On 10 December 2026 the last
files that were computed or cut from Dead Iron's recordings (jack_stroke, jack_creak, jack_lower, torque_beep,
telephone_ring, metal_drop, sprocket_clack, coupling_clunk, winch_squeal, cable_ping) were made again with ElevenLabs
under the same names and loudness (Tools/sound/make_elevenlabs.py), and sc_door_thump_* and sc_ping_0 were added. Their
old makers are deleted. The notes below say what each file is for; where they say "synthesised" or "made from Dead
Iron's", that was the earlier version.


The sandblaster and spray gun, copied unchanged from Torque Shed UE (Beenster99/torque-shed-ue,
Data/Audio/TS/synth: that project's own synthesised sounds).

| File | For |
|---|---|
| blast_0.wav | the sandblaster running (loops) |
| blast_on_0.wav | the sandblaster's trigger pulled |
| blast_off_0.wav | let go |
| spray_gun_0.wav | the spray gun and primer gun (loops) |
| jack_stroke_0..3.wav | a stroke of the trolley jack's handle |
| jack_creak_0..1.wav | her weight groaning onto the jack |
| jack_lower_0.wav | the jack's release valve letting her down |

The workshop's tool sounds (ratchet, pump, clink, drop, hit) are Dead Iron's own, already in
Data/Sounds/DeadIron/Tools (CC0: see that folder's CREDITS.md). Tools/ue_build_workshop.py imports
both into /Game/Workshop/Sounds.

The jack's sounds are made from Dead Iron's CC0 recordings (pump-C, ratchet-A, squeal-A, spray-B) by
Tools/workshop/make_jack_sounds.py: slowed, filtered and laid together.

The torque wrench's beep (torque_beep_0.wav: two short piezo pips when the reading reaches the set
torque) is synthesised by Tools/workshop/make_torque_sounds.py; no recording.

The parts book's telephone (telephone_ring_0.wav: the handset's click, the old British ringing tone
twice and the far end picking up, as heard in the earpiece) is synthesised by
Tools/shop/make_shop_sounds.py; no recording.

A part put down or dropped (metal_drop_0..3.wav: a steel part landing on concrete, its ring, a bounce
and a rattle) is made by Tools/workshop/make_drop_sounds.py from Dead Iron's CC0 hit-A and clink-A
recordings, with a synthesised plate ring.

The special machines' fault sounds (fault-finding stage D5), each an extra layer over her own sounds
while the fault is there, made from Dead Iron's CC0 tool recordings by Tools/fix/make_machine_sounds.py:

| File | For |
|---|---|
| sprocket_clack_0..1.wav | a worn sprocket: the track jumping a tooth under a hard pull |
| coupling_clunk_0..1.wav | a worn towing eye: the drawbar's play taken up pulling away or stopping |
| winch_squeal_0.wav | a slipping winch safety clutch |
| air_hiss_0.wav | a split air line palm coupling, with her engine running (loops) |
| cable_ping_0.wav | a frayed winch cable: a strand going under load |

The penetrating oil can (oil_squirt_on_0.wav: the actuator pressed and the spray catching;
oil_squirt_0.wav: the spray through its straw, looped while held; oil_squirt_off_0.wav: let go) is
synthesised by Tools/workshop/make_oil_sounds.py; no recording.

The pressure washer's sounds (Docs/Washer.md), each a layer of its own, made from Dead Iron's CC0 spray-B,
spin-A, pump-C and clink-A recordings by Tools/washer/make_washer_sounds.py:

| File | For |
|---|---|
| washer_motor_0.wav | its motor and pump running while the trigger is held (loops) |
| washer_jet_0.wav | the jet's hiss leaving the nozzle (loops) |
| washer_splash_0.wav | the jet drumming on her where it hits (loops) |
| washer_start_0.wav | the trigger squeezed: the gun's click, the motor starting |
| washer_stop_0.wav | the trigger let go: the motor winding down, the pressure let off |
| bolt_crack_0.wav, bolt_crack_1.wav | a rusted-in fixing cracking free under the spanner (its first undoing, by the part's rust): generated with ElevenLabs sound effects (paid plan, commercial use), soundscape sample pack 1, trimmed |
| pour_glug_0.wav .. pour_glug_3.wav | a can glugging as it pours into a filler: generated with ElevenLabs sound effects, soundscape sample pack 1, cut into gulps |
| cab_door_open_0/1.wav, cab_door_shut_0/1.wav | a cab door's latch and creak as it opens, its slam as it shuts: generated with ElevenLabs sound effects (paid plan, commercial use), 2 Dec 2026, trimmed |
| bonnet_open_0.wav, bonnet_shut_0/1.wav | a bonnet's or lid's catch and creak up, its clang down: generated with ElevenLabs sound effects, 2 Dec 2026, trimmed |
| door_creak_{cab,locker,tail,bonnet}_0..5.wav, door_slam_{cab,locker,tail,bonnet}_0..5.wav | every door's creak on the click and slam when it shuts (15 Dec 2026): made by Tools/sound/make_door_sounds.py only from the ElevenLabs takes above and in DeadIron/Chassis (cab door and bonnet slams, leaf spring squeaks, jack and chassis creaks, body rattles, the roller door's thump), cut, pitched, stretched, filtered and layered |

## The generators (gen_*.wav)

The small and field generators' sounds (Lights/ADIWorkPower, Docs/Lights.md "Power"): made with ElevenLabs'
sound effects on the project's own account (7 Dec 2026), from the prompts in Tools/lights/make_generator_sounds.py,
then levelled by it. The raw takes are kept in the project's files (soundscape/generators/raw).

| File | For |
|---|---|
| gen_small_run_0.wav | the small generator running (loops) |
| gen_field_run_0.wav | the field generator running (loops) |
| gen_rattle_0.wav | its frame rattling over the engine, louder under load (loops) |
| gen_crank_0.wav | the electric starter turning it over |
| gen_catch_0.wav | it catches and runs |
| gen_nocatch_0.wav | it turns over and doesn't catch |
| gen_stop_0.wav | switched off (or ran dry, cut out, tripped): it runs down |
| gen_switch_0.wav | its engine switch turned |

The roller doors' and the overhead hoist's recorded layers (the person, 3 Dec 2026: "roller door sound need
improving. hoist sound improvement."): generated with ElevenLabs sound effects (paid plan, commercial use),
7 Dec 2026, levelled by Tools/shed/make_shed_sounds.py (raw takes in the project files, soundscape/shed-sounds/raw):

| File | For |
|---|---|
| door_motor_0.wav | a roller door's geared motor running (loops) |
| door_rattle_0.wav | its steel curtain's slats rattling over the barrel (loops) |
| door_stop_0.wav | its bottom rail landing on the floor |
| hoist_lift_0.wav | the chain hoist lifting or lowering: motor whine, the chain through it (loops) |
| hoist_travel_0.wav | the hoist's trolley rolling on the beam (loops) |
| hoist_brake_0.wav | the hoist's brake catching as it stops |
| sc_*.wav | the soundscape's recordings (Game/DISoundBank, levels in soundscape.json): a cab lever, the winch slipping, a panel crumpling, a hook, a line or plank breaking, a spade, the ratchet, a spanner's clink, a rusty thread's squeal, a bolt's ring, the oil can, the foot pump, a meter probe, the wire brush, a spray, the primer, a tool out of the roll, the bleed screw's air, froth and fuel, a part set down, the jack's stroke, creak and letting down, a hoist's heavy clunk: generated with ElevenLabs sound effects (paid plan, commercial use), 7 Dec 2026, dry, three takes each (the ratchet sliced into single clicks), trimmed and levelled |
| blast_*, spray_gun_0, air_hiss_0, washer_*, oil_squirt_*, hoist_*, door_*, gen_* | replaced 7 Dec 2026 (the person: new sounds across the game): generated with ElevenLabs sound effects (paid plan, commercial use), dry, set to the loudness of the files they replaced, running sounds made seamless loops. The earlier computed versions can be made again with their scripts' `--force` |
| comp_run_0.wav (loop), comp_start_0.wav, comp_stop_0.wav, comp_switch_0.wav | the air compressor: its piston pump running, its motor starting, cutting out at pressure with the unloader's hiss, its red switch (0.13.0 playtest: "No sounds for the compressor"): generated with ElevenLabs sound effects (paid plan, commercial use), 9 Dec 2026, levelled by Tools/bench/make_air_sounds.py |
| impact_run_0.wav (loop), impact_burst_0/1.wav, impact_free_0.wav, air_couple_0.wav | the air impact wrench hammering, short bursts on a nut, running free, and its hose's coupler going on: generated with ElevenLabs sound effects (paid plan, commercial use), 9 Dec 2026, levelled by Tools/bench/make_air_sounds.py |
| sc_switch_*.wav | a cab switch flicked (master, lamps, wipers, cab light, starter button, heater...): generated with ElevenLabs sound effects (paid plan, commercial use), 9 Dec 2026, Tools/fix/make_cab_sounds.py, three takes, trimmed to the click and levelled |
| glass_smash_*, plastic_crack_*, can_split_*, loose_splash_* | loose things breaking and going into water (Docs/Physics.md "Breakage", "Floating"): a lamp's glass smashing, a battery's case cracking, a jerry can's seam splitting and glugging out, a plank, can or heavy thing dropped in a river: generated with ElevenLabs sound effects (paid plan, commercial use), 9 Dec 2026, levelled by Tools/physics/make_loose_sounds.py |
| weld_strike_0.wav, weld_arc_0.wav (loop), weld_stop_0.wav, sand_0.wav (loop) | the MIG welder's arc striking, its frying crackle, the arc breaking, and the air sander running on filler (0.16.0: "the welder has no sound"). STAND-INS, synthesised by Tools/sound/make_standins.py (14 Dec 2026) while the ElevenLabs credits were used up, at the person's word; listed in Tools/sound/standin_sounds.sha256. Their ElevenLabs prompts are in Tools/sound/make_elevenlabs.py, to replace them when credits return |
| sc_handwinch_in_0..3.wav, sc_handwinch_out_0..2.wav, sc_shear_pin_0..1.wav | the hand winch (Docs/Recovery.md "The hand winch"): a swing of its forward lever, its reverse lever letting a stroke out, its shear pin snapping: generated with ElevenLabs sound effects (paid plan, commercial use), 16 Dec 2026, Tools/sound/make_elevenlabs.py, sliced and levelled; raw takes in project files soundscape/handwinch-raw |
| fill_spread_0.wav (loop) | body filler spread with a plastic spreader: cut from the soundscape's ElevenLabs takes of 2 Dec 2026 (paid plan, commercial use; project files soundscape/samples-1/clips/tool_filler_spread_t1..3), crossfaded into a loop and levelled |
| sc_bag_fill_loop.wav (loop), sc_bag_vent_loop.wav (loop), sc_bag_creak_0.wav, sc_bag_hose_0..2.wav, sc_bag_lay_0/1.wav | the lifting bag (Docs/Recovery.md "The lifting bag"): exhaust or air rushing into it, its valve letting it down, its rubber creaking under a truck, the hose's cone going onto an exhaust, the bag thrown down: generated with ElevenLabs sound effects (paid plan, commercial use), 16 Dec 2026, prompts in Tools/sound/make_elevenlabs.py, loops held level (steady), levelled |
