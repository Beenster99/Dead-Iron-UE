// What the workshop sends over the wire: a part's paint and rust (Sim/Workshop/Finish's PartFinish), a
// part's bolts out, and the tools in a player's hands. See Docs/Workshop.md.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Workshop/Finish.h"
#include "DIWorkshopTypes.generated.h"

// The workshop's tools on foot. Which is in hand comes from the player's kit (Kit/UDIKitComponent: the hot bar).
UENUM()
enum class EDIWorkTool : uint8
{
	Hands,        // 1: take parts off, carry them, put them on, open panels
	Spanner,      // 2: bolts
	Screwdriver,  // 3: screws
	Jack,         // 4: under a wheel's axle end (hold to pump up, the other button to let down)
	Blaster,      // 5: sandblaster, back to bare metal
	Primer,       // 6: primer gun
	SprayGun,     // 7: colour (Z X the colour, B the finish), or a coat (N: clear, satin, black or silver enamel)
	Other,        // something not the workshop's in hand (a multimeter, a jerry can): the workshop's hands do nothing
	Count UMETA(Hidden)
};

// PartFinish as replicated.
USTRUCT()
struct FDIPartFinish
{
	GENERATED_BODY()

	UPROPERTY() FName Part;   // her place's id, "shell", or NAME_None on a loose part (its own)
	UPROPERTY() float Rust = 0.f;
	UPROPERTY() float Grime = 0.f;
	UPROPERTY() bool bBlasted = false;
	UPROPERTY() float BlastQ = 0.f;
	UPROPERTY() float Bare = 0.f;
	UPROPERTY() int8 Colour = -1;
	UPROPERTY() FName Finish;
	UPROPERTY() float PaintQ = -1.f;
	UPROPERTY() float Primer = 0.f;
	UPROPERTY() bool bPrimerTop = false;
	UPROPERTY() FName Coat;
	UPROPERTY() float CoatQ = 0.f;

	DeadIronWorkshop::PartFinish ToSim() const
	{
		DeadIronWorkshop::PartFinish F;
		F.Rust = Rust;
		F.Grime = Grime;
		F.bBlasted = bBlasted;
		F.BlastQ = BlastQ;
		F.Bare = Bare;
		F.Colour = Colour;
		F.Finish = Finish.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*Finish.ToString()));
		F.PaintQ = PaintQ;
		F.Primer = Primer;
		F.bPrimerTop = bPrimerTop;
		F.Coat = Coat.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*Coat.ToString()));
		F.CoatQ = CoatQ;
		return F;
	}
	static FDIPartFinish FromSim(FName InPart, const DeadIronWorkshop::PartFinish& F)
	{
		FDIPartFinish R;
		R.Part = InPart;
		R.Rust = float(F.Rust);
		R.Grime = float(F.Grime);
		R.bBlasted = F.bBlasted;
		R.BlastQ = float(F.BlastQ);
		R.Bare = float(F.Bare);
		R.Colour = int8(F.Colour);
		R.Finish = F.Finish.empty() ? NAME_None : FName(UTF8_TO_TCHAR(F.Finish.c_str()));
		R.PaintQ = float(F.PaintQ);
		R.Primer = float(F.Primer);
		R.bPrimerTop = F.bPrimerTop;
		R.Coat = F.Coat.empty() ? NAME_None : FName(UTF8_TO_TCHAR(F.Coat.c_str()));
		R.CoatQ = float(F.CoatQ);
		return R;
	}
	bool SameLook(const FDIPartFinish& O) const
	{
		return Part == O.Part && FMath::IsNearlyEqual(Rust, O.Rust, 0.002f) && Grime == O.Grime && bBlasted == O.bBlasted && BlastQ == O.BlastQ &&
			   Colour == O.Colour && Finish == O.Finish && PaintQ == O.PaintQ && Primer == O.Primer && bPrimerTop == O.bPrimerTop && Coat == O.Coat;
	}
};

// Which bolts of one of her places are out (bit i: bolt i).
USTRUCT()
struct FDIBoltsOut
{
	GENERATED_BODY()

	UPROPERTY() FName Part;
	UPROPERTY() int32 Mask = 0;
};

// A jack under one of her wheels and how far it's pumped up (m).
USTRUCT()
struct FDIJackAt
{
	GENERATED_BODY()

	UPROPERTY() int8 Wheel = -1;
	UPROPERTY() float Lift = 0.f;
};

// One piece of a part's work map (Sim/Workshop/WorkMap: where it was blasted, primed and painted):
// WorkMap::ChunkPoints points from Chunk * ChunkPoints, three bytes each (bare, primer, paint). Only
// pieces with something done on them are sent.
USTRUCT()
struct FDIWorkChunk
{
	GENERATED_BODY()

	UPROPERTY() FName Part;   // her place's id or "shell" (a loose part: its own id)
	UPROPERTY() int16 Chunk = 0;
	UPROPERTY() TArray<uint8> Bytes;
};

// The colour and finish of the painted areas on a part's work map (the one sprayed last).
USTRUCT()
struct FDIWorkPaint
{
	GENERATED_BODY()

	UPROPERTY() FName Part;
	UPROPERTY() int8 Colour = -1;
	UPROPERTY() FName Finish;
};
