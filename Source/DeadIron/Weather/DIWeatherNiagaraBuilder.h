// Builds the Niagara rain, splashes, snow and ground mist (Docs/Weather.md "Rain and snow") by script, so
// they are made again the same way on any PC: Tools/ue_build_weather.py calls BuildWeatherNiagara after it
// has made their materials (M_DIRainDrop, M_DIRainRing, M_DISnowFlake, M_DIMist).
//
// Each system is GPU emitters made from the engine's Minimal emitter: a spawn rate read from a user
// parameter, the particle attributes the bodies need, and a Custom HLSL node at the end of the particle
// spawn and update stacks whose body comes from Tools/weather/niagara_weather.hlsl, with the cover
// picture (a texture) and the scene's depth (a collision query) on its pins. ADIWeatherFx sets the user
// parameters every frame.
//
// Editor only: in a game build BuildWeatherNiagara does nothing and says so.
#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DIWeatherNiagaraBuilder.generated.h"

UCLASS()
class UDIWeatherNiagaraBuilder : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	// Makes /Game/Weather/NS_DIRain, NS_DIRainSplash, NS_DISnow and NS_DIMist afresh, compiles and saves
	// them. Returns "" when all four compiled, else what went wrong (also logged).
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Weather")
	static FString BuildWeatherNiagara();

	// The lying snow's depth as Nanite tessellation's displacement on a material (Tools/weather/snow_surfaces.py:
	// Python can't reach the Displacement output or the tessellation switch): tessellation on, From's output
	// (0 .. 1 of FullCm) into Displacement, scaled FullCm from 0. False if it couldn't.
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Weather")
	static bool SetSnowDisplacement(class UMaterial* Material, class UMaterialExpression* From, float FullCm);
	// The ground's displacement (Tools/weather/snow_surfaces.py _displace): the lying snow up and the ruts (deep
	// mud, Docs/Ground.md) down, so its middle is Center (0.5) and Magnitude the whole span (cm).
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Weather")
	static bool SetGroundDisplacement(class UMaterial* Material, class UMaterialExpression* From, float MagnitudeCm, float Center);
	// A tessellated material's displacement faded out with distance (Docs/Performance.md), for one built before the
	// fade: true if it changed (then recompile and save it).
	UFUNCTION(BlueprintCallable, Category = "DeadIron|Weather")
	static bool FadeGroundDisplacement(class UMaterial* Material);
};
