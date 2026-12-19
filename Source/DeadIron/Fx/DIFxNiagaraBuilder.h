// Builds the Niagara exhaust (smoke, steam, heat haze; Docs/Exhaust.md) and flung mud (globs, spray,
// drips; Docs/Mud.md) by script, so they are made again the same way on any PC with nobody at the editor:
// Tools/ue_build_exhaust.py calls BuildExhaustNiagara after it has made M_DIExhaustSmokeFx and
// M_DIHeatHazeFx; Tools/ue_build_mud.py calls BuildMudNiagara after it has made the mud's meshes and
// M_MudFlung; Tools/shed/ue_shed.py calls BuildShedAirNiagara after it has made M_DIShedAir.
//
// The same way as the weather's (Weather/DIWeatherNiagaraBuilder): GPU emitters made from the engine's
// Minimal emitter, a spawn count or rate read from a user parameter, the particle attributes the bodies
// need, and a Custom HLSL node at the end of the particle spawn and update stacks whose body comes from
// Tools/exhaust/niagara_exhaust.hlsl or Tools/mud/niagara_mud.hlsl, with the data interfaces it reads
// (arrays of what the CPU simulation has in the air this frame) on its pins. Sprite or mesh renderers.
//
// Editor only: in a game build the Build functions do nothing and say so.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DIFxNiagaraBuilder.generated.h"

UCLASS()
class UDIFxNiagaraBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// Makes /Game/Exhaust/NS_DIExhaust afresh, compiles and saves it. "" when it compiled, else what went wrong.
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Fx")
	static FString BuildExhaustNiagara();

	// Makes /Game/Mud/NS_DIMudFling afresh, compiles and saves it. "" when it compiled, else what went wrong.
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Fx")
	static FString BuildMudNiagara();

	// Makes /Game/Shed/NS_DIShedAir afresh (the shed's hazy air: volume-domain sprites the volumetric fog takes in,
	// Tools/shed/niagara_shed_air.hlsl; M_DIShedAir is Tools/shed/ue_shed.py's), compiles and saves it.
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Fx")
	static FString BuildShedAirNiagara();

	// Makes /Game/Wildlife/NS_DIMidges afresh (a cloud of midges dancing over a burn or the bog, or round someone
	// standing still there: Docs/Wildlife.md, Tools/wildlife/niagara_midges.hlsl; M_DIMidge is Tools/map/ue_wildlife.py's),
	// compiles and saves it.
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Fx")
	static FString BuildMidgesNiagara();
};
