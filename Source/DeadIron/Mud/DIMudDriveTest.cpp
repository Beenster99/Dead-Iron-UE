#include "Mud/DIMudDriveTest.h"

#include "Camera/CameraActor.h"
#include "DeadIron.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Mud/DIFlungMud.h"
#include "Mud/DIMudSubsystem.h"
#include "Sim/Mud/MudBody.h"
#include "UnrealClient.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"

ADIMudDriveTest::ADIMudDriveTest()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickGroup = TG_PostUpdateWork; // (the camera after she has moved this frame)
	SetReplicates(false);
}

void ADIMudDriveTest::StartIfAsked(UWorld* World)
{
	if (!FParse::Param(FCommandLine::Get(), TEXT("DIMudDriveTest"))) return;
	if (!World || World->GetNetMode() == NM_Client || TActorIterator<ADIMudDriveTest>(World)) return;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIMudDriveTest* Test = World->SpawnActor<ADIMudDriveTest>(ADIMudDriveTest::StaticClass(), FTransform::Identity, P);
	float For = 18.f;
	if (Test && FParse::Value(FCommandLine::Get(), TEXT("DIMudDriveFor="), For)) Test->DriveFor = FMath::Clamp(double(For), 18.0, 600.0);
}

// Her coat by area (cover over 0.07): the filmed wheel's tread, walls and rim, her arches (faces looking down),
// her near sill (the lowest third of her near side), her ends low, and her cab (none: the look draws no mud on
// her cab's parts, MudCabTag, whatever the coat under them).
static FString AreaCover(UDIMudSubsystem* Mud, const ADITruck* T, int32 NearFace, int32 Wheel)
{
	if (!Mud) return TEXT(" none");
	const double Arch = FMath::Max(Mud->Cover(T, 5, 0, 0.0, 1.0, 0.07), Mud->Cover(T, 5, 1, 0.0, 1.0, 0.07));
	const double Sill = Mud->Cover(T, NearFace, 0, 0.0, 0.3, 0.07);
	const double Ends = FMath::Max(Mud->Cover(T, 2, 0, 0.0, 0.6, 0.07), Mud->Cover(T, 3, 2, 0.0, 0.6, 0.07));
	return FString::Printf(TEXT(" tyre tread %.0f%%, tyre walls %.0f%%/%.0f%% (out/in), rim %.0f%%, arches %.1f%%, near sill %.1f%%, ends low %.1f%%, cab 0 (by rule)"),
		100.0 * Mud->WheelCover(T, Wheel, 0, 0.07), 100.0 * Mud->WheelCover(T, Wheel, 1, 0.07), 100.0 * Mud->WheelCover(T, Wheel, 3, 0.07),
		100.0 * Mud->WheelCover(T, Wheel, 2, 0.07), 100.0 * Arch, 100.0 * Sill, 100.0 * Ends);
}

// Each wheel's coat: how much of its tread, outer wall, rim dish and inner wall has mud on it (Over 0.07).
static FString WheelCovers(UDIMudSubsystem* Mud, const ADITruck* T)
{
	FString Out;
	for (int32 I = 0; I < FMath::Min(8, T->Wheels().Num()); ++I)
		Out += FString::Printf(TEXT(" wheel %d tread %.0f%% wall %.0f%% rim %.0f%% inner wall %.0f%%;"), I, 100.0 * Mud->WheelCover(T, I, 0, 0.07),
			100.0 * Mud->WheelCover(T, I, 1, 0.07), 100.0 * Mud->WheelCover(T, I, 2, 0.07), 100.0 * Mud->WheelCover(T, I, 3, 0.07));
	return Out;
}

void ADIMudDriveTest::Pass(const FString& What) { UE_LOG(LogDeadIron, Display, TEXT("DI TEST PASS muddrive:%s"), *What); }

void ADIMudDriveTest::Fail(const FString& What, const FString& Why)
{
	UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED muddrive:%s: %s"), *What, *Why);
	Quit();
}

void ADIMudDriveTest::Quit()
{
	SetBog(false);
	Step = 1000;
	UE_LOG(LogDeadIron, Display, TEXT("MUD DRIVE TEST: done"));
	UKismetSystemLibrary::QuitGame(this, GetWorld() ? GetWorld()->GetFirstPlayerController() : nullptr, EQuitPreference::Quit, false);
}

void ADIMudDriveTest::SetBog(bool bOn)
{
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	if (!Trucks || bOn == bBog) return;
	if (bOn)
	{
		const ADITruck* T = Truck.Get();
		if (!T) return;
		// (The estate hands the trucks its own ground; elsewhere they read traces onto the level.)
		Bog.Inner = Trucks->GetTerrain() ? Trucks->GetTerrain() : &Trucks->Traces();
		const DeadIronSim::V3 At = DITruckFrame::FromUnreal(T->GetActorLocation());
		Bog.X = At.x;
		Bog.Z = At.z;
		Trucks->SetTerrain(&Bog);
	}
	else
		Trucks->SetTerrain(Bog.Inner == &Trucks->Traces() ? nullptr : Bog.Inner);
	bBog = bOn;
}

void ADIMudDriveTest::EndPlay(const EEndPlayReason::Type Reason)
{
	SetBog(false);
	Super::EndPlay(Reason);
}

FVector ADIMudDriveTest::Ahead() const
{
	// (Her actor's nose is its -Y: Vehicle/DITruckFrame.)
	const ADITruck* T = Truck.Get();
	return T ? FVector(-T->GetActorRightVector().X, -T->GetActorRightVector().Y, 0).GetSafeNormal() : FVector::ForwardVector;
}

void ADIMudDriveTest::Aim(const FVector& Eye, const FVector& At)
{
	UWorld* W = GetWorld();
	if (!Cam)
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		Cam = W->SpawnActor<ACameraActor>(ACameraActor::StaticClass(), Eye, (At - Eye).Rotation(), P);
		if (APlayerController* PC = W->GetFirstPlayerController())
		{
			if (Cam) PC->SetViewTargetWithBlend(Cam, 0.f);
		}
	}
	if (Cam) Cam->SetActorLocationAndRotation(Eye, (At - Eye).Rotation());
}

void ADIMudDriveTest::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	Age += DeltaSeconds;
	if (Step >= 1000) return;
	if (Age > 240.0) { Fail(TEXT("time"), FString::Printf(TEXT("stuck at step %d after 4 minutes"), Step)); return; }
	UWorld* W = GetWorld();
	APlayerController* PC = W ? W->GetFirstPlayerController() : nullptr;
	APawn* Me = PC ? PC->GetPawn() : nullptr;
	UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this);
	UDIMudSubsystem* Mud = UDIMudSubsystem::Get(this);
	ADITruck* T = Truck.Get();
	const double In = Age - StepAt;
	if (Step > 0 && !T) { Fail(TEXT("truck"), TEXT("the Ranger went")); return; }
	switch (Step)
	{
	case 0:
	{
		if (In < 10.0 || !Me || !Trucks || !Mud) return;
		for (; Tried < 72 && !Truck.IsValid(); ++Tried)
		{
			const int32 R = Tried / 12, I = Tried % 12;
			const float Yaw = I * 30.f;
			const FVector At = Me->GetActorLocation() + FRotator(0.f, Yaw + 90.f, 0.f).Vector() * (1500.f + R * 800.f);
			if (!Trucks->ClearFor(TEXT("ranger"), At, Yaw)) continue;
			Truck = Trucks->Spawn(TEXT("ranger"), At + FVector(0, 0, 50.f), Yaw);
		}
		if (!Truck.IsValid()) { Fail(TEXT("start"), TEXT("nowhere clear for a Ranger")); return; }
		Next();
		return;
	}
	case 1:
		if (In < 2.0 || !T->SimState()) return;
		Controls = FDITruckControls();
		Controls.bMaster = true;
		Controls.bStarter = true;
		Controls.bHandbrake = true;
		T->HostSetControls(Controls);
		Next();
		return;
	case 2:
	{
		Aim(T->GetActorLocation() + FVector(0, 0, 200) - Ahead() * 900.f, T->GetActorLocation());
		if (!T->SimState()->Engine.Running)
		{
			if (In > 30.0) Fail(TEXT("start"), TEXT("her engine didn't start in 30 s"));
			return;
		}
		Pass(TEXT("start"));
		if (ADIFlungMud* Drawn = TActorIterator<ADIFlungMud>(W) ? *TActorIterator<ADIFlungMud>(W) : nullptr)
		{
			if (Drawn->DrawnByNiagara()) Pass(TEXT("niagara"));
			else { Fail(TEXT("niagara"), TEXT("the flung mud isn't drawn by NS_DIMudFling (run Tools/ue_build_mud.py)")); return; }
		}
		Mud->CleanTruck(T);
		SetBog(true);
		Controls.bStarter = false;
		Controls.bHandbrake = false;
		Controls.Gear = 1;
		Controls.Range = 0; // (crawling first: her tyres load up)
		Controls.bFourWD = true;
		Controls.bDiffLock = true;
		Controls.Throttle = 0.85f;
		T->HostSetControls(Controls);
		StartAt = T->GetActorLocation();
		GlobsAtStart = Mud->GlobsThrown();
		Next();
		return;
	}
	case 3:
	{
		// Beside her rear wheel on the camera's side, a little behind it, low: the tyre and what it throws.
		const FVector A = Ahead();
		const FVector Side(-A.Y, A.X, 0);
		const FVector Mid = T->GetActorLocation();
		const TArray<FDIDrawnWheel>& Wh = T->Wheels();
		// Her rearmost wheels, and of those the one on the camera's side (the near-side rear wheel).
		double Rearmost = 1e30;
		for (const FDIDrawnWheel& D : Wh) Rearmost = FMath::Min(Rearmost, FVector::DotProduct(D.Hub - Mid, A));
		FVector Hub = Mid;
		double Best = -1e30;
		for (const FDIDrawnWheel& D : Wh)
		{
			if (FVector::DotProduct(D.Hub - Mid, A) > Rearmost + 60.0) continue;
			const double Out = FVector::DotProduct(D.Hub - Mid, Side);
			if (Out > Best) { Best = Out; Hub = D.Hub; }
		}
		// Out from her side, a little behind the tyre and low: what comes off the back of its tread and up
		// into her arch, and her sill and rear panel behind it.
		Aim(Hub + Side * 210.f - A * 170.f + FVector(0, 0, 25.f), Hub - A * 40.f + FVector(0, 0, 45.f));
		// (No HUD over the pictures: the pointer's label named her in the middle of them.)
		if (PC && PC->GetHUD()) PC->GetHUD()->bShowHUD = false;
		// Each second: each wheel's bits let go a second and how fast they leave it, and how many fly (GPU).
		if (Mud && In - FlingLogAt >= 1.0)
		{
			const double Span = FlingLogAt < 0 ? 0.0 : In - FlingLogAt;
			FlingLogAt = In;
			FlingBitsAt.SetNumZeroed(Wh.Num());
			FString Line;
			for (int32 I = 0; I < Wh.Num(); ++I)
			{
				int32 Bits = 0;
				double Exit = 0.0;
				if (!Mud->WheelFling(T, I, Bits, Exit)) continue;
				const bool bNear = Wh[I].Hub.Equals(Hub, 1.0);
				Line += FString::Printf(TEXT(" wheel %d%s %.0f/s at %.1f m/s (spin %.1f rad/s);"), I, bNear ? TEXT(" (filmed)") : TEXT(""),
					Span > 0 ? (Bits - FlingBitsAt[I]) / Span : 0.0, Exit, Wh[I].Spin);
				FlingBitsAt[I] = Bits;
			}
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: %.0f s, let go:%s %d bits flying (GPU)"), In, *Line, Mud->LiveBits());
		}
		if (Mud)
		{
			MostBits = FMath::Max(MostBits, Mud->InAir());
			MostGlobs = int32(Mud->GlobsThrown() - GlobsAtStart);
			Mud->ReadAge(T); // (her coat read back as she goes)
		}
		if (In > 3.0) { FrameTime += DeltaSeconds; ++Frames; }
		// A daub on her near side up by her bed's rail at the start, read back at the end: the coat's own way
		// from the CPU to the GPU and back works, whatever the flung mud does.
		if (In > 1.0 && DaubAt.IsZero() && Mud)
		{
			const FTransform D = T->DesignFrame();
			// (On her far side: out of the pictures, which show only the flung mud.)
			const FVector Out = FVector::DotProduct(Side, D.GetUnitAxis(EAxis::X)) > 0 ? -D.GetUnitAxis(EAxis::X) : D.GetUnitAxis(EAxis::X);
			const FVector At = T->GetActorLocation() + Out * 120.0 + FVector(0, 0, 150.0);
			Mud->Daub(T, At, Out);
			// (Kept in her own frame: she drives on.)
			DaubAt = D.InverseTransformPosition(At);
			DaubN = D.InverseTransformVectorNoScale(Out);
		}
		// Her cover at 0, 30, 60 and 120 s in the bog (as far as she drives).
		{
			static const double Marks[4] = {0.0, 30.0, 60.0, 120.0};
			const int32 NearFace = FVector::DotProduct(FVector(-Ahead().Y, Ahead().X, 0), T->DesignFrame().GetUnitAxis(EAxis::X)) > 0 ? 1 : 0;
			int32 Filmed = 0;
			double BestW = -1e30;
			for (int32 I = 0; I < Wh.Num(); ++I)
			{
				const double S = FVector::DotProduct(Wh[I].Hub - T->GetActorLocation(), FVector(-Ahead().Y, Ahead().X, 0)) - FVector::DotProduct(Wh[I].Hub - T->GetActorLocation(), Ahead());
				if (S > BestW) { BestW = S; Filmed = I; }
			}
			AreaCover(Mud, T, NearFace, Filmed); // (keeps her coat read back)
			if (CoverMarks < 4 && Marks[CoverMarks] <= DriveFor && In >= Marks[CoverMarks] + (CoverMarks ? 0.0 : 0.5))
			{
				UE_LOG(LogDeadIron, Display, TEXT("mud drive test: cover at %.0f s:%s"), Marks[CoverMarks], *AreaCover(Mud, T, NearFace, Filmed));
				++CoverMarks;
			}
		}
		// A frame sequence in slow motion (a fifth of the speed, a picture every fourth frame) at 15 s, her foot
		// down: globs leaving the tread, flying, striking her arch, mudguard and sill, and their splats staying.
		if (SeqShot < 0 && In >= 15.0)
		{
			SeqShot = 0;
			SeqFrame = 0;
			UGameplayStatics::SetGlobalTimeDilation(this, 0.2f);
		}
		if (SeqShot >= 0 && SeqShot < 12)
		{
			if (SeqFrame++ % 4 == 0)
			{
				FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("mud_drive_seq_%02d.png"), SeqShot), false, false);
				++SeqShot;
			}
			if (SeqShot >= 12) UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
		}
		// Three stages of 6 s: crawling in low first (her tyres load up), low third, then high second with
		// her foot down (the loaded tyres spin up in the bog and sling it off).
		const int32 Stage = FMath::Min(2, int32(In / 6.0));
		if (Stage != Staged)
		{
			Staged = Stage;
			Controls.Range = Stage < 2 ? 0 : 1;
			Controls.Gear = Stage == 0 ? 1 : Stage == 1 ? 3 : 2;
			Controls.Throttle = Stage == 0 ? 0.85f : 1.f;
			T->HostSetControls(Controls);
		}
		// (Past 18 s she drives round in a circle, so she stays in the bog.)
		if (In > 18.0 && Controls.Steer == 0.f)
		{
			Controls.Steer = 0.7f;
			Controls.Gear = 2;
			Controls.Throttle = 0.8f;
			T->HostSetControls(Controls);
			bShotThisStage = false;
		}
		// (The player looks at the sky: no truck's name over the pictures.)
		if (PC) PC->SetControlRotation(FRotator(80.f, 0.f, 0.f));
		// A picture each stage: when the most is in the air (500 bits or more, 1100 in the last), else at the stage's end.
		const int32 Bits = Mud ? Mud->InAir() : 0;
		if (!bShotThisStage && In > 1.0 && (Bits >= (Stage < 2 ? 500 : 1100) || In > 6.0 * (Stage + 1) - 0.3))
		{
			bShotThisStage = true;
			++Shots;
			FScreenshotRequest::RequestScreenshot(FString::Printf(TEXT("mud_drive_wheel_%d.png"), Shots), false, false);
			float Soft = 0.f, Spin = 0.f;
			for (const FDIDrawnWheel& D : Wh) { Soft = FMath::Max(Soft, D.Soft); Spin = FMath::Max(Spin, FMath::Abs(D.Spin)); }
			// How much each tread carries (the log: what the picture should show coming off it).
			{
				FString Loads;
				for (int32 I = 0; I < Wh.Num(); ++I) Loads += FString::Printf(TEXT("%s%.2f"), I ? TEXT(", ") : TEXT(""), Mud->TreadLoad(T, I));
				UE_LOG(LogDeadIron, Display, TEXT("mud drive test: the treads carry %s (0 clean, 1 caked)"), *Loads);
				UE_LOG(LogDeadIron, Display, TEXT("mud drive test: her wheels' coats so far:%s"), *WheelCovers(Mud, T));
			}
			const double Gone = FVector::Dist2D(T->GetActorLocation(), StartAt) / 100.0;
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: %.0f s in, %.1f m from the start, wheels on ground %.2f soft, spinning %.1f rad/s, %d clods and globs thrown so far, about %d bits in the air, %.2f litres on her"),
				In, Gone, Soft, Spin, MostGlobs, Bits, FMath::Max(0.0, Mud->CoatVolume(T)) * 1000.0);
		}
		if (In < DriveFor) return;
		Controls.Throttle = 0.f;
		Controls.Brake = 1.f;
		Controls.bHandbrake = true;
		Controls.Gear = 0;
		T->HostSetControls(Controls);
		Next();
		return;
	}
	case 4:
	{
		// Her side from 6 m once she has stopped and the last of it has landed: what built up on her.
		const FVector A = Ahead();
		const FVector Side(-A.Y, A.X, 0);
		const FVector Mid = T->GetActorLocation();
		Aim(Mid + Side * 520.f - A * 160.f + FVector(0, 0, 40.f), Mid - A * 120.f + FVector(0, 0, 20.f));
		if (In > 3.0 && Shots == 3)
		{
			++Shots;
			FScreenshotRequest::RequestScreenshot(TEXT("mud_drive_body.png"), false, false);
		}
		// Her coat read back from the GPU after she stopped (what the body picture shows).
		if (Mud) Mud->ReadAge(T);
		if (In < 4.0 || (Mud && Mud->ReadAge(T) > 0.5 && In < 8.0)) return;
		SetBog(false);
		const double Litres = Mud ? FMath::Max(0.0, Mud->CoatVolume(T)) * 1000.0 : 0.0;
		if (Mud)
		{
			FString Regions;
			for (int32 Face = 0; Face < 6; ++Face)
				for (int32 Layer = 0; Layer < (Face <= 1 ? 2 : (Face <= 3 ? 3 : 2)); ++Layer)
					Regions += FString::Printf(TEXT(" %d.%d:%.1f%%"), Face, Layer, 100.0 * Mud->Cover(T, Face, Layer, 0.0, 1.0, 0.07));
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: coat cover by face.layer (0 -x side, 1 +x, 2 -z end, 3 +z, 4 top, 5 under; near side %d):%s"), FVector::DotProduct(Side, T->DesignFrame().GetUnitAxis(EAxis::X)) > 0 ? 1 : 0, *Regions);
		}
		UE_LOG(LogDeadIron, Display, TEXT("mud drive test: the daub on her side reads %.2f thick (read back %.1f s ago)"), Mud ? Mud->ThickAt(T, T->DesignFrame().TransformPosition(DaubAt), T->DesignFrame().TransformVectorNoScale(DaubN)) : -1.0,
			Mud ? Mud->ReadAge(T) : -1.0);
		// Where it lies: her sill and lower side on the camera's side (her outer skin, the lowest third), her
		// arches and underside (faces looking down), and her upper side (none expected yet).
		const int32 NearFace = FVector::DotProduct(Side, T->DesignFrame().GetUnitAxis(EAxis::X)) > 0 ? 1 : 0;
		const double Sill = Mud ? Mud->Cover(T, NearFace, 0, 0.0, 0.3) : 0.0;
		const double Upper = Mud ? Mud->Cover(T, NearFace, 0, 0.6, 1.0) : 0.0;
		const double Arches = Mud ? FMath::Max(Mud->Cover(T, 5, 0, 0.0, 1.0), Mud->Cover(T, 5, 1, 0.0, 1.0)) : 0.0;
		const double Inner = Mud ? FMath::Max(Mud->Cover(T, NearFace, 1, 0.0, 0.5), Mud->Cover(T, 1 - NearFace, 1, 0.0, 0.5)) : 0.0;
		const double Back = Mud ? FMath::Max(Mud->Cover(T, 2, 0, 0.0, 0.6), Mud->Cover(T, 3, 2, 0.0, 0.6)) : 0.0;
		UE_LOG(LogDeadIron, Display, TEXT("mud drive test: her wheels' coats:%s"), Mud ? *WheelCovers(Mud, T) : TEXT(" none"));
		UE_LOG(LogDeadIron, Display, TEXT("mud drive test: her coat covers %.0f%% of her near sill (lowest third), %.0f%% of her near upper side, %.0f%% of her undersides (arches), %.0f%% of her inner side faces low (arch walls), %.0f%% of her ends low"),
			Sill * 100.0, Upper * 100.0, Arches * 100.0, Inner * 100.0, Back * 100.0);
		const double Moved = FVector::Dist2D(T->GetActorLocation(), StartAt) / 100.0;
		const double Fps = Frames > 0 && FrameTime > 0 ? Frames / FrameTime : 0.0;
		UE_LOG(LogDeadIron, Display, TEXT("mud drive test: moved %.1f m, most %d bits in the air (%d globs), %.2f litres on her, %.0f fps while driving"), Moved, MostBits, MostGlobs, Litres, Fps);
		if (MostBits < 300 || MostGlobs < 30) { Fail(TEXT("fling"), FString::Printf(TEXT("only %d bits in the air at once (%d clods and globs thrown)"), MostBits, MostGlobs)); return; }
		Pass(FString::Printf(TEXT("fling %d bits in the air at most, %d clods and globs thrown"), MostBits, MostGlobs));
		if (Litres <= 0.01 || Sill + Arches + Inner + Back < 0.02)
		{
			Fail(TEXT("coat"), FString::Printf(TEXT("%.3f litres stuck to her, %.0f%% of her sill, %.0f%% of her arches"), Litres, Sill * 100.0, Arches * 100.0));
			return;
		}
		Pass(FString::Printf(TEXT("coat %.2f litres (sill %.0f%%, arches %.0f%%, arch walls %.0f%%, ends %.0f%%, upper side %.0f%%)"), Litres, Sill * 100.0, Arches * 100.0, Inner * 100.0,
			Back * 100.0, Upper * 100.0));
		if (Moved < 3.0) { Fail(TEXT("moved"), FString::Printf(TEXT("she went %.1f m"), Moved)); return; }
		Pass(FString::Printf(TEXT("moved %.1f m at %.0f fps"), Moved, Fps));
		UE_LOG(LogDeadIron, Display, TEXT("MUD DRIVE TEST: PASS"));
		Quit();
		return;
	}
	default:
		return;
	}
}
