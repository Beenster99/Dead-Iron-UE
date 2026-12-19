#include "Shed/DIShedAir.h"

#include "DeadIron.h"
#include "Lights/DIWorkPower.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

ADIShedAir::ADIShedAir()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 0.f;
	bReplicates = false;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	Tags.Add(TEXT("DINotGround"));
}

void ADIShedAir::Tick(float Dt)
{
	Super::Tick(Dt);
	UWorld* W = GetWorld();
	if (!W) return;
	if (!Fx)
	{
		// (The shed's walls and its floor: looked for every couple of seconds until they're there.)
		const double Now = W->GetTimeSeconds();
		if (Now - Looked < 2.0) return;
		Looked = Now;
		const ADIWorkPower* P = ADIWorkPower::Find(this);
		if (!P || !P->ShedSpace(Origin, Across, Box, Height)) return;
		UNiagaraSystem* Sys = LoadObject<UNiagaraSystem>(nullptr, TEXT("/Game/Shed/NS_DIShedAir.NS_DIShedAir"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Sys)
		{
			if (!bSaid) { UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] shed air: /Game/Shed/NS_DIShedAir missing (Tools/shed/ue_shed.py): no haze in the shed")); }
			bSaid = true;
			SetActorTickEnabled(false);
			return;
		}
		SetActorLocation(Origin);
		Fx = NewObject<UNiagaraComponent>(this, TEXT("Air"));
		Fx->SetupAttachment(RootComponent);
		Fx->SetAsset(Sys);
		Fx->SetAutoActivate(false);
		Fx->RegisterComponent();
		// About one lump to every 4 m² of floor (each 4.5-7 m across, so every point of the air is inside several),
		// 60 to 400. (19 Dec, lighting round 3: 34 lumps 2.4-4.2 m across read as separate misty balls; many big thin
		// overlapping ones read as one even haze, thickest where more of them overlap.)
		const double Floor = (Box.Z - Box.X) * (Box.W - Box.Y) / 10000.0;
		Target = FMath::Clamp(int32(Floor / 4.0), 60, 400);
		Fx->SetVariablePosition(TEXT("Origin"), Origin);
		Fx->SetVariableVec3(TEXT("Across"), Across);
		Fx->SetVariableVec4(TEXT("Box"), FVector4(Box));
		Fx->SetVariableFloat(TEXT("Height"), float(Height));
		Fx->SetVariableFloat(TEXT("Life"), float(LifeS));
		Fx->Activate(true);
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] shed air: %d lumps of haze in %.0f m² of shed, %.1f m high (NS_DIShedAir)"), Target, Floor, Height / 100.0);
	}
	// All of them on its first frame (part way through their lives), then one for each that goes.
	int32 Make = 0;
	if (!bStarted)
	{
		Make = Target;
		bStarted = true;
		Fx->SetVariableFloat(TEXT("Start"), 1.f);
	}
	else
	{
		Owed += Target * Dt / LifeS;
		Make = int32(Owed);
		Owed -= Make;
		Fx->SetVariableFloat(TEXT("Start"), 0.f);
	}
	Fx->SetVariableInt(TEXT("AirCount"), Make);
	Fx->SetVariableFloat(TEXT("Dt"), Dt);
}
