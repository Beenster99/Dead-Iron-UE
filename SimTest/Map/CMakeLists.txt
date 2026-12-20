# The estate's ground (Source/DeadIron/Sim/Map, Data/Maps/Estate): the ground contract, the real
# place, the yard, tracks and burns, the weather's softening, and a truck driving out of the yard.
di_sim_test(map_test map_test.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp)

# Map packs (Sim/Map/MapPack, Docs/Map.md "Map packs"): every map.json under Data/Maps reads, the estate's
# is the estate, ids, and the fingerprint the map baker's hosting checks a sent map by.
di_sim_test(map_pack_test map_pack_test.cpp
  ${DI_SIM}/Map/MapPack.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

# The ground as meshes built in the game (Sim/Map/GroundMesher, map baker M1): at full detail exactly the
# ground contract, coarser chunks on the same points, skirts, the layer weights.
di_sim_test(ground_mesher_test ground_mesher_test.cpp
  ${DI_SIM}/Map/GroundMesher.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

# The ground view check's judge (Sim/Map/GroundView, behind Map/DIGroundViewTest in the packaged game): holes
# seen through the ground, and a dark or orange ground, fail it.
di_sim_test(ground_view_test ground_view_test.cpp
  ${DI_SIM}/Map/GroundView.cpp
  ${DI_SIM}/Map/GroundMesher.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

# The yard rig (Sim/Map/YardRig, map baker): the estate's starts, bay and title camera carried to a baked
# map's yard at load.
di_sim_test(yard_rig_test yard_rig_test.cpp
  ${DI_SIM}/Map/YardRig.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

# A map sent to a friend (Sim/Map/MapTransfer, map baker M4): a pack as one blob and back, the same
# fingerprint, bad blobs refused.
di_sim_test(map_transfer_test map_transfer_test.cpp
  ${DI_SIM}/Map/MapTransfer.cpp
  ${DI_SIM}/Map/MapPack.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

# Picking a place on a map (Sim/Map/MapPicker, map baker): latitude, longitude and the National Grid,
# OpenStreetMap's tiles, the bake's square and its grid reference.
di_sim_test(map_picker_test map_picker_test.cpp
  ${DI_SIM}/Map/MapPicker.cpp)

# The map baker's progress (Sim/Map/BakeProgress, Docs/MapBaker.md "Baking"): bake.py's lines to the whole
# bake's bar and one per stage, bars that never go back, and the bake screen's fixed layout.
di_sim_test(bake_progress_test bake_progress_test.cpp
  ${DI_SIM}/Map/BakeProgress.cpp)

# The ways as years of traffic wore them (Sim/Map/WornWays, Docs/Ground.md "Worn ways"): several wheel lines, a
# crown, gulleys and potholes on every estate way, none in the yard, on decks or in fords, the same everywhere, and
# a truck rides them bumpier than a smooth way, less so really wet.
di_sim_test(worn_ways_test worn_ways_test.cpp
  ${DI_SIM}/Wet/WetTracks.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Ground/DigMap.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp)

# The ground types (environment plan E1, Docs/GroundTypes.md): the type map beside the ground, what each type
# does to a tyre (softness, the rain, grip, lumps), and a truck feeling them.
di_sim_test(ground_types_test ground_types_test.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp
  ${DI_SIM}/Vehicle/VehicleSpec.cpp
  ${DI_SIM}/Vehicle/Driveline.cpp
  ${DI_SIM}/Vehicle/Engine.cpp
  ${DI_SIM}/Vehicle/Truck.cpp)

# The map's trails (Sim/Map/Trails, Docs/Trails.md, Tools/map/make_trails.py): the estate's paths and sheep trails,
# their crossings of burns and their jumps read; the ground under them is their type and a built lip is in its
# heights; the bike's questions (the trail under it, the jump ahead) answer.
di_sim_test(trails_test trails_test.cpp
  ${DI_SIM}/Map/Trails.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)

# Puddles on the estate's own worn ways (Sim/Wet/PuddleWater): separate puddles after a couple of hours of rain,
# strips in a long downpour on soaked ground, separate again as they soak away.
di_sim_test(puddle_road_test puddle_road_test.cpp
  ${DI_SIM}/Wet/PuddleWater.cpp
  ${DI_SIM}/Ground/DigMap.cpp
  ${DI_SIM}/Map/EstateGround.cpp
  ${DI_SIM}/Map/WornWays.cpp
  ${DI_SIM}/Vehicle/SimJson.cpp)
