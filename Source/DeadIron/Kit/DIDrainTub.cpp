#include "Kit/DIDrainTub.h"

#include "Components/StaticMeshComponent.h"
#include "EngineUtils.h"
#include "Engine/World.h"
#include "Kit/DIFluidDraw.h"
#include "Kit/DIKitTable.h"
#include "Net/UnrealNetwork.h"
#include "Sim/Kit/Items.h"

const FName ADIDrainTub::TubKind(TEXT("drainTub"));
const FName ADIDrainTub::DrumKind(TEXT("wasteDrum"));

void ADIDrainTub::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIDrainTub, Oil);
}

float ADIDrainTub::Room() const
{
	const DeadIronKit::ItemKind* Row = Info();
	return Row ? FMath::Max(0.f, float(Row->Capacity) - Amount()) : 0.f;
}

FVector ADIDrainTub::MouthWorld() const
{
	// The drum's funnel is its neck (its spout); the tub's open top is its box's top middle.
	if (IsDrum()) return SpoutWorld();
	if (!Mesh) return GetActorLocation();
	return Mesh->Bounds.Origin + FVector(0.0, 0.0, Mesh->Bounds.BoxExtent.Z);
}

float ADIDrainTub::MouthRadius() const
{
	if (IsDrum()) return 9.f;
	if (!Mesh) return 20.f;
	// (Its box is round the tub: the rim is most of the way out to its sides.)
	return 0.9f * float(FMath::Min(Mesh->Bounds.BoxExtent.X, Mesh->Bounds.BoxExtent.Y));
}

float ADIDrainTub::HostCatch(float OilLitres, float CoolantLitres)
{
	if (!HasAuthority()) return 0.f;
	OilLitres = FMath::Max(0.f, OilLitres);
	CoolantLitres = FMath::Max(0.f, CoolantLitres);
	const float Want = OilLitres + CoolantLitres;
	const float Took = FMath::Min(Want, Room());
	if (Took <= 0.f) return 0.f;
	const float Had = Amount();
	const float OilIn = OilLitres * (Took / Want);
	Oil = Had + Took > 0.f ? (Oil * Had + OilIn) / (Had + Took) : 1.f;
	HostSetAmount(Had + Took);
	return Took;
}

float ADIDrainTub::HostTipInto(ADIDrainTub* Into, float Litres)
{
	if (!HasAuthority() || !Into || Into == this) return 0.f;
	const float Out = FMath::Min(FMath::Max(0.f, Litres), Amount());
	if (Out <= 0.f) return 0.f;
	const float In = Into->HostCatch(Out * Oil, Out * (1.f - Oil));
	HostSetAmount(Amount() - In);
	return In;
}

float ADIDrainTub::HostEmpty()
{
	if (!HasAuthority()) return 0.f;
	const float Was = Amount();
	HostSetAmount(0.f);
	Oil = 1.f;
	return Was;
}

ADIDrainTub* ADIDrainTub::UnderPoint(UWorld* World, const FVector& From, float Below)
{
	if (!World) return nullptr;
	ADIDrainTub* Best = nullptr;
	double BestZ = -1e18;
	for (TActorIterator<ADIDrainTub> It(World); It; ++It)
	{
		ADIDrainTub* T = *It;
		if (!T || T->Holder() || T->FittedTo()) continue;
		const FVector Mouth = T->MouthWorld();
		// Under the hole, near enough straight down, and the highest one there (it is the one it falls into).
		if (Mouth.Z > From.Z + 2.0 || Mouth.Z < From.Z - Below) continue;
		if (FVector::Dist2D(Mouth, From) > T->MouthRadius()) continue;
		if (Mouth.Z > BestZ)
		{
			BestZ = Mouth.Z;
			Best = T;
		}
	}
	return Best;
}

FLinearColor ADIDrainTub::LiquidColour() const
{
	// Used oil near black; coolant green; a mix between.
	return FMath::Lerp(DIFluidDraw::FluidColour(TEXT("coolant")), DIFluidDraw::FluidColour(TEXT("usedOil")), FMath::Clamp(Oil, 0.f, 1.f));
}
