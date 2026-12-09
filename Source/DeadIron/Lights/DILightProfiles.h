// Every lamp in the game as a real light fitting (Docs/Lighting.md "Lamps"; plan stage Q2, best first).
//
// Data/Lights/photometry.json describes each fitting (a 1970s sealed-beam headlamp dipped or on main beam, a
// driving lamp, a fog lamp, a work lamp, the tripod's LED floods, the under-light's LED bar, the shed's
// aluminium dome pendants, a fluorescent batten, a yard area flood, a bulkhead, the cab's festoon lamp, a
// hand torch); Tools/lights/make_ies.py writes its IES photometric file from regulation and data-sheet
// figures, and Tools/lights/ue_import_ies.py imports it as /Game/Lights/IES/IES_<id>. Apply puts the profile
// on a light with Unreal's "use IES brightness" (real candela), scaled to the lumens asked for, with the
// fitting's colour temperature, size (soft shadows), reach, ray-traced shadows (MegaLights) and its light in
// the volumetric fog. If a profile isn't imported it lights the same peak candela without a beam shape and
// says so in the log once.
#pragma once

#include "CoreMinimal.h"

class ULocalLightComponent;

struct FDIFixture
{
	FName Id;
	FString Name;
	double RatedLumens = 1000.0;
	double PeakCd = 1000.0;      // at RatedLumens (Data/Lights/IES/index.json)
	double SpreadDeg = 80.0;     // off its axis where its light falls under 0.5% of the peak
	double TempK = 4000.0;
	double SourceRadiusCm = 2.0;
	double SourceLengthCm = 0.0;
	double ReachCm = 1500.0;
	double AimDown = 0.0;        // degrees the profile is turned down inside its file (the light turns down to match)
	double LensNits = 1000.0;    // its lens or bulb, drawn while lit (cd/m2)
	double FogScatter = 1.0;     // how much it lights volumetric fog (1 real; indoor fittings less: the estate's fog fills the shed too)
};

namespace DILightProfiles
{
	// The fitting (null: not in photometry.json).
	const FDIFixture* Find(FName Id);
	// A shed upgrade's light by its model (shed_tube, yard_floodlight), a truck upgrade's beam by its outer cone.
	FName ForModel(const FString& Model);
	FName ForCone(double OuterDeg, bool bWork);

	// Puts the fitting on the light (see above). Lumens <= 0: the fitting's own rated lumens. Returns true with
	// its profile on, false when it lit without one (the profile isn't imported: Tools/lights/ue_import_ies.py).
	bool Apply(ULocalLightComponent* Light, FName Fixture, double Lumens = -1.0, bool bShadows = true);
	// Dims or brightens a light Apply set up: Level 1 is the lumens it was given (a lamp on low volts less).
	void SetLevel(ULocalLightComponent* Light, FName Fixture, double Lumens, float Level);
	// The turn a profiled light needs in its own frame (its aimDown and the profile's roll, Data/Lights/
	// photometry.json "ue"), to put after the way the lamp points: Rel.GetRotation() * Turn(Fixture).
	FQuat Turn(FName Fixture);
	// How bright its lens or bulb is drawn while lit (nits; 0 if it isn't a fitting).
	float LensNits(FName Fixture);
	// For the log and the checks.
	FString Describe(const ULocalLightComponent* Light);
}
