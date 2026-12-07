#include "Kit/DIFluidCan.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Game/DISoundReach.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitTable.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Net/UnrealNetwork.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundBase.h"
#include "Fix/DIEngineAudio.h"

namespace
{
// How long it shows pouring after the host's last word (the hands send every 0.2 s), how fast it tips
// over and back (a second's share), and how far down its neck points over the filler (degrees).
constexpr double PourHold = 0.45;
constexpr float TipRate = 3.5f;
constexpr float TipPitch = -68.f;
// How far above the neck its spout is held (cm), and the stream's thickness (cm across).
constexpr float SpoutAbove = 9.f;
constexpr float StreamCm = 1.2f;
} // namespace

ADIFluidCan::ADIFluidCan()
{
	PrimaryActorTick.bCanEverTick = true;
	// (After physics has put a lying can where it is, and after the holder has moved.)
	PrimaryActorTick.TickGroup = TG_PostPhysics;
}

void ADIFluidCan::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIFluidCan, PourUntil);
	DOREPLIFETIME(ADIFluidCan, PourTo);
}

double ADIFluidCan::Now() const
{
	const UWorld* W = GetWorld();
	const AGameStateBase* GS = W ? W->GetGameState() : nullptr;
	return GS ? GS->GetServerWorldTimeSeconds() : (W ? W->GetTimeSeconds() : 0.0);
}

void ADIFluidCan::HostPourAt(const FVector& At)
{
	if (!HasAuthority()) return;
	PourTo = At;
	PourUntil = Now() + PourHold;
}

bool ADIFluidCan::IsPouring() const { return PourUntil > 0.0 && Now() < PourUntil && Holder() != nullptr; }

bool ADIFluidCan::StreamShown() const { return Stream && Stream->IsVisible(); }

void ADIFluidCan::BuildShape()
{
	const FName K = Kind();
	if (!Mesh || K.IsNone() || DrawnFor == K) return;
	const DeadIronKit::ItemKind* Row = DIKit::Kind(K);
	Vessel = DIFluidDraw::VesselOf(K, Row ? float(Row->Capacity) : 10.f);
	if (!Vessel)
	{
		// (A kind with no can shape: drawn as any kit thing.)
		Super::BuildShape();
		return;
	}
	DrawnFor = K;
	// The root: a box round the can, for its collision, its weight and the put-down square; never seen.
	FVector Lo(1e9, 1e9, 1e9), Hi(-1e9, -1e9, -1e9);
	for (const DeadIronFluid::Vec& P : Vessel->Shell.P)
	{
		Lo = Lo.ComponentMin(DIFluidDraw::ToVector(P));
		Hi = Hi.ComponentMax(DIFluidDraw::ToVector(P));
	}
	for (const DeadIronFluid::Vec& P : Vessel->Cap.P) Hi = Hi.ComponentMax(DIFluidDraw::ToVector(P));
	Middle = (Lo + Hi) * 0.5;
	if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"))) Mesh->SetStaticMesh(Cube);
	Mesh->SetWorldScale3D((Hi - Lo) / 100.f);
	Mesh->SetVisibility(false);
	Mesh->SetCastShadow(false);
	if (GetNetMode() == NM_DedicatedServer) return;

	// What is seen: the plastic, its cap and the fluid, under Body (set each frame: Tick).
	Body = NewObject<USceneComponent>(this, TEXT("CanBody"));
	Body->SetupAttachment(Mesh);
	Body->SetUsingAbsoluteScale(true);
	Body->RegisterComponent();
	// The plastic: diesel's can green, the water's bottle clear with a blue tint, the oil's bottle a
	// milky natural with its label and cap in oil-can gold.
	FLinearColor Tint(0.86f, 0.85f, 0.8f), LabelColour(0.75f, 0.6f, 0.08f), CapColour(0.03f, 0.03f, 0.03f);
	float Opacity = 0.3f, Roughness = 0.32f;
	if (K == TEXT("petrol"))
	{
		// (Petrol's can is red, as on every forecourt.)
		Tint = FLinearColor(0.5f, 0.04f, 0.03f);
		LabelColour = Tint;
		Opacity = 0.55f;
	}
	else if (K == TEXT("jerry"))
	{
		Tint = FLinearColor(0.1f, 0.3f, 0.12f);
		LabelColour = Tint;
		Opacity = 0.55f;
	}
	else if (K == TEXT("water"))
	{
		Tint = FLinearColor(0.8f, 0.9f, 0.97f);
		LabelColour = Tint;
		CapColour = FLinearColor(0.08f, 0.25f, 0.6f);
		Opacity = 0.14f;
		Roughness = 0.12f;
	}
	else if (K == TEXT("gearOil"))
	{
		// (Gear oil: a smaller natural bottle, its label and cap a deep red.)
		LabelColour = FLinearColor(0.45f, 0.06f, 0.04f);
		CapColour = LabelColour;
	}
	else if (K == TEXT("brakeFluid"))
	{
		// (Brake fluid: a small white bottle with a blue label and cap.)
		Tint = FLinearColor(0.92f, 0.92f, 0.9f);
		LabelColour = FLinearColor(0.08f, 0.2f, 0.55f);
		CapColour = LabelColour;
		Opacity = 0.4f;
	}
	else if (K == TEXT("drainTub"))
	{
		// (The drain tub: black plastic, solid; open, so what's in it shows from above.)
		Tint = FLinearColor(0.035f, 0.035f, 0.04f);
		LabelColour = Tint;
		Opacity = 0.82f;
		Roughness = 0.55f;
	}
	else if (K == TEXT("wasteDrum"))
	{
		// (The waste oil drum: dark green plastic, solid.)
		Tint = FLinearColor(0.05f, 0.14f, 0.07f);
		LabelColour = Tint;
		Opacity = 0.7f;
		Roughness = 0.5f;
	}
	else CapColour = LabelColour;
	bool bSeeThrough = false;
	// (The drain tub and waste drum are opaque plastic: a see-through shell sorted against the floor under
	// it z-fought, 0.11.0. The tub is open, so what's in it is still drawn and seen from above.)
	const bool bOpaque = K == TEXT("drainTub") || K == TEXT("wasteDrum");
	UMaterialInterface* Plastic = bOpaque ? DIFluidDraw::Solid(this, Tint) : DIFluidDraw::Plastic(this, Tint, LabelColour, Opacity, Roughness, bSeeThrough);
	Shell = DIFluidDraw::Make(this, Body, Vessel->Shell, Plastic, TEXT("CanShell"));
	CapMesh = DIFluidDraw::Make(this, Body, Vessel->Cap, DIFluidDraw::Solid(this, CapColour), TEXT("CanCap"));
	if (Shell) Shell->SetCastShadow(!bSeeThrough);
	if (bSeeThrough || K == TEXT("drainTub")) DIFluidDraw::MakeLiquid(this, Body, *Vessel, K, Liquid);
	// The stream poured from its neck (a thin rod of the fluid's colour, shown while it pours).
	Stream = NewObject<UStaticMeshComponent>(this, TEXT("PourStream"));
	Stream->SetupAttachment(Mesh);
	Stream->SetUsingAbsoluteLocation(true);
	Stream->SetUsingAbsoluteRotation(true);
	Stream->SetUsingAbsoluteScale(true);
	if (UStaticMesh* Cyl = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"))) Stream->SetStaticMesh(Cyl);
	Stream->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	Stream->SetCastShadow(false);
	StreamLook = DIFluidDraw::Solid(this, DIFluidDraw::FluidColour(K));
	if (StreamLook) Stream->SetMaterial(0, StreamLook);
	Stream->SetVisibility(false);
	Stream->RegisterComponent();
	if (Body) Body->SetWorldTransform(RestPose());
}

FLinearColor ADIFluidCan::LiquidColour() const { return DIFluidDraw::FluidColour(Kind()); }

FTransform ADIFluidCan::RestPose() const
{
	// The can's frame (its bottom's middle) in the box: the box's middle less the can's middle.
	const FTransform Box = Mesh->GetComponentTransform();
	return FTransform(Box.GetRotation(), Box.GetLocation() - Box.GetRotation().RotateVector(Middle), FVector::OneVector);
}

FTransform ADIFluidCan::PourPose() const
{
	// Tipped toward the filler from where its holder stands, its neck pointing down over it.
	FVector From = GetActorLocation();
	if (const APawn* P = Holder()) From = P->GetActorLocation();
	FVector Dir = FVector(PourTo) - From;
	Dir.Z = 0.0;
	if (!Dir.Normalize()) Dir = GetActorForwardVector();
	const FQuat Rot = FRotator(TipPitch, Dir.Rotation().Yaw, 0.f).Quaternion();
	// Its spout above the neck, a little back toward the holder.
	const FVector Spout = DIFluidDraw::ToVector(Vessel->Spout);
	const FVector Want = FVector(PourTo) + FVector(0, 0, SpoutAbove) - Dir * 2.0;
	return FTransform(Rot, Want - Rot.RotateVector(Spout), FVector::OneVector);
}

FVector ADIFluidCan::SpoutWorld() const
{
	if (!Body || !Vessel) return GetActorLocation();
	return Body->GetComponentTransform().TransformPosition(DIFluidDraw::ToVector(Vessel->Spout));
}

void ADIFluidCan::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!Body || !Vessel || !Mesh) return;
	// Tipped over the filler while it pours, upright again after.
	const bool bPour = IsPouring();
	Blend = FMath::FInterpConstantTo(Blend, bPour ? 1.f : 0.f, DeltaSeconds, TipRate);
	// Heard glugging as it pours (a can's pour comes in gulps as air gets back in), on every machine, while
	// there is something in it to pour.
	if (bPour && Blend > 0.8f && Amount() > 0.01f)
	{
		GlugIn -= DeltaSeconds;
		if (GlugIn <= 0.f)
		{
			USoundBase* S = UDIEngineAudio::SoundOf(TEXT("Workshop"), FString::Printf(TEXT("pour_glug_%d"), FMath::RandRange(0, 3)));
			if (S) DISoundReach::PlayAt(this, S, SpoutWorld(), DeadIronSim::EReach::Hand, 0.6f, FMath::FRandRange(0.92f, 1.08f));
			// (The next as this one ends, give or take: one gulp after another, not a pile of them.)
			GlugIn = S ? S->GetDuration() * FMath::FRandRange(0.85f, 1.f) : 1.f;
		}
	}
	else
		GlugIn = 0.f;
	const FTransform Rest = RestPose();
	if (Blend <= 0.f) Body->SetWorldTransform(Rest);
	else
	{
		const FTransform Pour = PourPose();
		const float A = FMath::SmoothStep(0.f, 1.f, Blend);
		FTransform X;
		X.Blend(Rest, Pour, A);
		X.SetScale3D(FVector::OneVector);
		Body->SetWorldTransform(X);
	}
	// Its cap comes off to pour (it is put back on after).
	if (CapMesh) CapMesh->SetVisibility(Blend < 0.25f);
	// The fluid: its level and its slosh.
	const DeadIronKit::ItemKind* Row = Info();
	const float Fill = Row && Row->Capacity > 0 ? Amount() / float(Row->Capacity) : 0.f;
	DIFluidDraw::Update(Liquid, Fill, LiquidColour(), DeltaSeconds);
	// The stream, from its neck down into the filler, while it pours and has something in it.
	if (Stream)
	{
		const bool bShow = bPour && Blend > 0.8f && Amount() > 0.01f;
		if (bShow)
		{
			const FVector Top = SpoutWorld();
			const FVector Bottom = FVector(PourTo);
			FVector Along = Top - Bottom;
			const double Len = FMath::Max(1.0, Along.Size());
			Along /= Len;
			// (A faint wobble, as a poured stream has.)
			const float Wob = 1.f + 0.12f * FMath::Sin(float(GetWorld()->GetTimeSeconds()) * 23.f);
			Stream->SetWorldLocationAndRotation((Top + Bottom) * 0.5, FRotationMatrix::MakeFromZ(Along).ToQuat());
			Stream->SetWorldScale3D(FVector(StreamCm * Wob / 100.f, StreamCm * Wob / 100.f, Len / 100.0));
		}
		if (Stream->IsVisible() != bShow) Stream->SetVisibility(bShow);
	}
}
