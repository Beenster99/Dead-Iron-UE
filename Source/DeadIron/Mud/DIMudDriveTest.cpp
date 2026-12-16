#include "Mud/DIMudDriveTest.h"

#include "Camera/CameraActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "HAL/FileManager.h"
#include "ImageUtils.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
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
#if WITH_EDITOR
#include "ShaderCompiler.h"
#endif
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
	// (-DIMudDriveKind=drover etc: any truck kind, not only the Ranger; 0.17.0 playtest, 15 Dec 2026.)
	if (Test) Test->bFast = FParse::Param(FCommandLine::Get(), TEXT("DIMudDriveFast"));
	FString Kind;
	if (Test && FParse::Value(FCommandLine::Get(), TEXT("DIMudDriveKind="), Kind) && !Kind.IsEmpty()) Test->Kind = FName(*Kind.ToLower());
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
	// (-DIMudDriveRealGround: the estate's own ground as it is, wet as the weather made it, no bog: what a player
	// drives through. Its checks' least shares are the bog's, so there it reports more than it judges.)
	if (bOn && FParse::Param(FCommandLine::Get(), TEXT("DIMudDriveRealGround")))
	{
		UE_LOG(LogDeadIron, Display, TEXT("mud drive test: on the estate's own ground (no bog)"));
		return;
	}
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

// ---- The look check: her views clean and muddy, in her surfaces' own colour -------------------------------

bool ADIMudDriveTest::LookView(int32 View, FVector& Eye, FVector& At) const
{
	const ADITruck* T = Truck.Get();
	if (!T) return false;
	const FVector A = Ahead();
	const FVector Side(-A.Y, A.X, 0);
	const FVector Mid = T->GetActorLocation();
	if (View == 0)
	{
		// Her near rear wheel, side on, from about three of its radii out: its tyre, its rim, its arch above it.
		const TArray<FDIDrawnWheel>& Ws = T->Wheels();
		int32 Best = -1;
		double BestScore = 1e18;
		for (int32 I = 0; I < Ws.Num(); ++I)
		{
			const FVector E = Ws[I].Hub - Mid;
			if (FVector::DotProduct(E, Side) <= 0) continue;
			const double Score = FVector::DotProduct(E, A);
			if (Score < BestScore) { BestScore = Score; Best = I; }
		}
		if (Best < 0) return false;
		const double R = FMath::Max(0.25, double(Ws[Best].Radius)) * 100.0;
		Eye = Ws[Best].Hub + Side * R * 3.4 + FVector(0, 0, R * 0.35);
		At = Ws[Best].Hub + FVector(0, 0, R * 0.35);
		return true;
	}
	if (View == 1)
	{
		// Her near side from 6 m, low: her sill, her arches, her wheels.
		Eye = Mid + Side * 600.f + FVector(0, 0, 90.f);
		At = Mid + FVector(0, 0, 60.f);
		return true;
	}
	// Her cab, from her driver's eye, down at her floor, seat and dash.
	const DeadIronSim::CabSeat* S = T->Seat();
	if (!S) return false;
	Eye = T->DesignFrame().TransformPosition(DITruckFrame::ToUnreal(S->Eye));
	At = Eye + A * 60.f + Side * 10.f - FVector(0, 0, 70.f);
	return true;
}

bool ADIMudDriveTest::Shoot(int32 View, FLookShot& Out, bool bSave)
{
	ADITruck* T = Truck.Get();
	FVector Eye, At;
	if (!T || !LookView(View, Eye, At)) return false;
	if (!LookCap)
	{
		LookColour = NewObject<UTextureRenderTarget2D>(this);
		LookColour->RenderTargetFormat = RTF_RGBA16f; // (linear: 8 bits would round a dark tyre's mud to black)
		LookColour->ClearColor = FLinearColor::Black;
		LookColour->InitAutoFormat(LookW, LookH);
		LookColour->UpdateResourceImmediate(true);
		LookDepth = NewObject<UTextureRenderTarget2D>(this);
		LookDepth->RenderTargetFormat = RTF_R32f;
		LookDepth->ClearColor = FLinearColor(1e9f, 1e9f, 1e9f, 1.f);
		LookDepth->InitAutoFormat(LookW, LookH);
		LookDepth->UpdateResourceImmediate(true);
		LookCap = NewObject<USceneCaptureComponent2D>(this, TEXT("LookCap"));
		LookCap->bCaptureEveryFrame = false;
		LookCap->bCaptureOnMovement = false;
		// (No state kept between shots: three views taken by one capture would cull by each other's occlusion.)
		LookCap->bAlwaysPersistRenderingState = false;
		LookCap->FOVAngle = LookFov;
		LookCap->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
		LookCap->SetupAttachment(GetRootComponent());
		LookCap->RegisterComponent();
	}
	// (Her alone: the mud in the air, the ground, the player are not her.)
	LookCap->ShowOnlyActors.Reset();
	LookCap->ShowOnlyActors.Add(T);
	FQuat Rot = (At - Eye).Rotation().Quaternion();
	// (After the drive: from where the clean shot was taken, as it was to her then, however she now leans in the
	// bog: the same view of her both times.)
	const FTransform Her = T->GetActorTransform();
	if (bSave && Clean[View].Colour.Num())
	{
		const FLookShot& C0 = Clean[View];
		Eye = Her.TransformPosition(C0.Her.InverseTransformPosition(C0.Eye));
		Rot = Her.GetRotation() * C0.Her.GetRotation().Inverse() * FRotationMatrix::MakeFromXZ(C0.Fwd, C0.Up).ToQuat();
	}
	LookCap->SetWorldLocationAndRotation(Eye, Rot);
	LookCap->TextureTarget = LookColour;
	LookCap->CaptureSource = ESceneCaptureSource::SCS_BaseColor;
	LookCap->CaptureScene();
	LookCap->TextureTarget = LookDepth;
	LookCap->CaptureSource = ESceneCaptureSource::SCS_SceneDepth;
	LookCap->CaptureScene();
	FTextureRenderTargetResource* C = LookColour->GameThread_GetRenderTargetResource();
	FTextureRenderTargetResource* D = LookDepth->GameThread_GetRenderTargetResource();
	if (!C || !D || !C->ReadLinearColorPixels(Out.Colour) || !D->ReadLinearColorPixels(Out.Depth)) return false;
	Out.Eye = Eye;
	Out.Her = Her;
	const FQuatRotationMatrix M(Rot);
	Out.Fwd = M.GetUnitAxis(EAxis::X);
	Out.Right = M.GetUnitAxis(EAxis::Y);
	Out.Up = M.GetUnitAxis(EAxis::Z);
	// (Saved as seen, after and clean, opaque: the capture's alpha is nothing to look at.)
	{
		const TCHAR* Names[LookViews] = {TEXT("wheel"), TEXT("side"), TEXT("cab")};
		const FString File = FPaths::ProjectSavedDir() / TEXT("Screenshots") / FString::Printf(TEXT("mud_look_%s%s.png"), Names[View], bSave ? TEXT("") : TEXT("_clean"));
		TArray<FColor> Px;
		Px.Reserve(Out.Colour.Num());
		for (const FLinearColor& L : Out.Colour) Px.Add(FLinearColor(L.R, L.G, L.B, 1.f).ToFColor(true));
		TArray64<uint8> Png;
		if (Px.Num() == LookW * LookH)
		{
			FImageUtils::PNGCompressImageArray(LookW, LookH, Px, Png);
			FFileHelper::SaveArrayToFile(Png, *File);
		}
	}
	return Out.Colour.Num() == LookW * LookH && Out.Depth.Num() == LookW * LookH;
}

bool ADIMudDriveTest::LookCheck()
{
	ADITruck* T = Truck.Get();
	if (!T) return false;
	enum EArea { Tyre, Rim, Arch, Sill, Upper, Cab, Areas };
	const TCHAR* AreaName[Areas] = {TEXT("tyre"), TEXT("rim"), TEXT("arch"), TEXT("sill"), TEXT("upper side"), TEXT("cab")};
	// The least share of each turned to mud that the eye must see after 18 m of bog, sunk ~15% of a wheel
	// (four runs gave tyre 51-63%, arch 11-16%, sill 0-10%, rim 1.5-5%): her tyres caked (a quarter at
	// least), her arches spattered, her sill a little (what her front wheels throw low is a few lumps).
	// Her rims: reported, not asked for: the bog reaches a rim's dish only sunk past ~40% of a wheel. Her cab:
	// none, at most a stray pixel or two in a thousand. (15 Dec 2026: the tyre's walls are mudded only as deep as it
	// sank, the person's rule; sunk 2-3 cm on this ground its tread and a thin shoulder edge show: +21%, was +35% with
	// the walls spattered right in. A seventh at least.)
	const double Least[Areas] = {0.14, 0.0, 0.05, 0.02, 0.0, 0.0};
	const double Most[Areas] = {1.0, 1.0, 1.0, 1.0, 1.0, 0.002};
	int32 Seen[Areas] = {}, Mud[Areas] = {};
	const TArray<FDIDrawnWheel>& Ws = T->Wheels();
	double FootZ = 1e18;
	for (const FDIDrawnWheel& W : Ws) FootZ = FMath::Min(FootZ, W.Hub.Z - W.Radius * 100.0);
	const FBox Box = T->GetComponentsBoundingBox(false);
	const double Height = FMath::Max(50.0, Box.Max.Z - FootZ);
	const double TanH = FMath::Tan(FMath::DegreesToRadians(LookFov * 0.5)), Aspect = double(LookW) / LookH;
	// Mud to the eye: an earth's brown (Tools/mud/mud_tint.hlsl: peat to clay, wet or dry, its green ~0.8 of its
	// red, its blue ~0.6), not her black tyres, her green paint nor her rust (redder: its green half its red).
	auto LooksMud = [](const FLinearColor& A)
	{
		// (No darker than the wettest, thickest mud, ~0.05: her black rubber is warm enough to pass for it.)
		if (A.R < 0.022f || FMath::Max3(A.R, A.G, A.B) > 0.4f) return false;
		const float G = A.G / A.R, B = A.B / A.R;
		return G > 0.66f && G < 0.92f && B > 0.45f && B < 0.78f;
	};
	// Each shot's pixels of her, by area, and how many look like mud: after the drive less before it (the two
	// needn't be framed alike: she has moved, settled and turned her wheels between them).
	int32 SeenB[Areas] = {}, MudB[Areas] = {};
	int32 CabPast[2][2] = {}; // (before, after) x (not mud, mud): her cab view's pixels out past her glass
	auto Count = [&](const FLookShot& S, int32 V, int32* SeenA, int32* MudA, const FTransform& Now)
	{
		for (int32 Y = 0; Y < LookH; ++Y)
			for (int32 X = 0; X < LookW; ++X)
			{
				const int32 I = Y * LookW + X;
				const float D = S.Depth[I].R;
				if (D <= 0.f || D > 1e5f) continue;
				const double Nx = ((X + 0.5) / LookW * 2.0 - 1.0) * TanH, Ny = (1.0 - (Y + 0.5) / LookH * 2.0) * TanH / Aspect;
				// (Where on her, as she stands now.)
				const FVector P = Now.TransformPosition(S.Her.InverseTransformPosition(S.Eye + (S.Fwd + S.Right * Nx + S.Up * Ny) * D));
				int32 Area = Upper;
				if (V == 2)
				{
					// (Inside her cab only: what her driver's eye sees past 1.5 m is out through her glass (her
					// bonnet, her wings, the ground), and the mud on it is her outside's. Counted for the log.)
					if (((S.Fwd + S.Right * Nx + S.Up * Ny) * D).Size() > 150.0)
					{
						++CabPast[&S == &Clean[2] ? 0 : 1][LooksMud(S.Colour[I]) ? 1 : 0];
						continue;
					}
					Area = Cab;
				}
				else
				{
					int32 Found = -1;
					for (const FDIDrawnWheel& W : Ws)
					{
						const double R = FMath::Max(0.25, double(W.Radius)) * 100.0, Hw = FMath::Max(0.1, double(W.Width)) * 50.0;
						const FVector Ax = FVector::CrossProduct(FVector::UpVector, W.Forward).GetSafeNormal();
						const FVector E = P - W.Hub;
						const double Al = FVector::DotProduct(E, Ax), Rr = (E - Ax * Al).Size();
						if (Rr <= R * 1.06 && FMath::Abs(Al) <= Hw + 4.0) { Found = Rr > R * 0.6 ? Tyre : Rim; break; }
						if (Rr <= R * 1.7 && E.Z > 0.0 && FMath::Abs(Al) <= Hw + 25.0) Found = Arch;
					}
					Area = Found >= 0 ? Found : (P.Z - FootZ < Height * 0.35 ? Sill : Upper);
				}
				++SeenA[Area];
				if (LooksMud(S.Colour[I])) ++MudA[Area];
			}
	};
	FString Report;
	const FTransform Now = T->GetActorTransform();
	{
		// (For the log: any of her parts hidden now, which the shots won't see.)
		FString Hidden;
		int32 NHidden = 0;
		TArray<UPrimitiveComponent*> Prims;
		T->GetComponents(Prims);
		for (const UPrimitiveComponent* C : Prims)
			if (C && !C->IsVisible() && !HiddenClean.Contains(C->GetFName()) && ++NHidden <= 40) Hidden += C->GetName() + TEXT(" ");
		UE_LOG(LogDeadIron, Display, TEXT("mud drive test: look: she stands at %s turned %s; %d parts hidden since she was clean: %s"), *Now.GetLocation().ToString(),
			*Now.Rotator().ToString(), NHidden, *Hidden);
	}
	for (int32 V = 0; V < LookViews; ++V)
	{
		FLookShot After;
		if (!Shoot(V, After, true) || Clean[V].Colour.Num() != After.Colour.Num()) { Report += FString::Printf(TEXT(" view %d not taken;"), V); continue; }
		Count(After, V, Seen, Mud, Now);
		Count(Clean[V], V, SeenB, MudB, Now);
	}
	bool bOk = true;
	for (int32 Ar = 0; Ar < Areas; ++Ar)
	{
		const double Share = (Seen[Ar] ? double(Mud[Ar]) / Seen[Ar] : 0.0) - (SeenB[Ar] ? double(MudB[Ar]) / SeenB[Ar] : 0.0);
		const bool bCounts = Seen[Ar] >= 200;
		const bool bBad = bCounts && ((Least[Ar] > 0.0 && Share < Least[Ar]) || Share > Most[Ar]);
		Report += FString::Printf(TEXT(" %s +%.1f%% of %d px (mud-coloured before %.1f%%; %s%.1f%%)%s;"), AreaName[Ar], 100.0 * Share, Seen[Ar],
			SeenB[Ar] ? 100.0 * MudB[Ar] / SeenB[Ar] : 0.0, Most[Ar] < 1.0 ? TEXT("at most ") : TEXT("least "),
			100.0 * (Most[Ar] < 1.0 ? Most[Ar] : Least[Ar]), bBad ? TEXT(" SHORT") : (bCounts ? TEXT("") : TEXT(" (too few seen)")));
		bOk = bOk && !bBad;
		// (Her tyre, her sill and her cab must be in view: the check means nothing without them.)
		if ((Ar == Tyre || Ar == Sill || Ar == Cab) && !bCounts) bOk = false;
	}
	UE_LOG(LogDeadIron, Display, TEXT("mud drive test: her cab view past 1.5 m (out through her glass, not counted): mud-coloured %d of %d px before, %d of %d after"),
		CabPast[0][1], CabPast[0][0] + CabPast[0][1], CabPast[1][1], CabPast[1][0] + CabPast[1][1]);
	UE_LOG(LogDeadIron, Display, TEXT("mud drive test: what the eye sees, mud by area (mud_look_*.png):%s"), *Report);
	if (!bOk) Fail(TEXT("look"), FString::Printf(TEXT("the mud seen falls short or is where it mustn't be:%s"), *Report));
	else Pass(FString::Printf(TEXT("look%s"), *Report));
	return bOk;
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
	if (Step > 0 && !T) { Fail(TEXT("truck"), *FString::Printf(TEXT("the %s went"), *Kind.ToString())); return; }
	switch (Step)
	{
	case 0:
	{
		if (In < 10.0 || !Me || !Trucks || !Mud) return;
		// A yard of trucks first (the person's 0.13.0 game had 11 to 15; the coat atlas has a tile for 8): she
		// comes after them all, so her coat needs a farther one's tile (UDIMudSubsystem::ShareTiles). In 0.13.0
		// a truck after the eighth had no coat at all.
		if (!bCrowded)
		{
			bCrowded = true;
			int32 Have = Trucks->AllTrucks().Num(), Added = 0;
			for (int32 K = 0; K < 48 && Have < UDIMudSubsystem::Tiles / 2 + 2; ++K)
			{
				const float Yaw = K * 37.f;
				const FVector At = Me->GetActorLocation() + FRotator(0.f, Yaw, 0.f).Vector() * (6000.f + (K % 4) * 1500.f);
				if (!Trucks->ClearFor(Kind, At, Yaw)) continue;
				if (Trucks->Spawn(Kind, At + FVector(0, 0, 50.f), Yaw)) { ++Have; ++Added; }
			}
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: %d trucks parked 60-105 m off first, %d in all, coat tiles for %d"), Added, Have, UDIMudSubsystem::Tiles / 2);
			return;
		}
		for (; Tried < 72 && !Truck.IsValid(); ++Tried)
		{
			const int32 R = Tried / 12, I = Tried % 12;
			const float Yaw = I * 30.f;
			const FVector At = Me->GetActorLocation() + FRotator(0.f, Yaw + 90.f, 0.f).Vector() * (1500.f + R * 800.f);
			if (!Trucks->ClearFor(Kind, At, Yaw)) continue;
			Truck = Trucks->Spawn(Kind, At + FVector(0, 0, 50.f), Yaw);
		}
		if (!Truck.IsValid()) { Fail(TEXT("start"), *FString::Printf(TEXT("nowhere clear for a %s"), *Kind.ToString())); return; }
		Next();
		return;
	}
	case 1:
		if (In < 6.0 || !T->SimState()) return;
#if WITH_EDITOR
		// (Her materials drawn as they are, not the stand-in while their shaders compile: a clean shot taken then
		// was flat olive with no rust, and her rust after the drive was counted as mud. 15 Dec 2026.)
		if (GShaderCompilingManager && GShaderCompilingManager->IsCompiling() && In < 120.0) return;
#endif
		// Her views clean, before she drives (the look check's other half, once she's done).
		if (!bLookClean)
		{
			bLookClean = true;
			{
				TArray<UPrimitiveComponent*> Prims;
				T->GetComponents(Prims);
				for (const UPrimitiveComponent* C : Prims)
					if (C && !C->IsVisible()) HiddenClean.Add(C->GetFName());
			}
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: look, clean: she stands at %s turned %s"), *T->GetActorLocation().ToString(), *T->GetActorRotation().ToString());
			for (int32 V = 0; V < LookViews; ++V)
				if (!Shoot(V, Clean[V], false))
				{
					UE_LOG(LogDeadIron, Warning, TEXT("mud drive test: her clean view %d wasn't taken"), V);
				}
		}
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
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: %.0f s, let go:%s %d bits flying (GPU); %lld of bow wave so far"), In, *Line, Mud->LiveBits(), Mud->BowsThrown());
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
		// Her wheel lit as she sets off (her coat just cleaned, her tyres not yet loaded): what a fresh truck's tyres
		// look like before any mud builds up (mud_drive_start.png).
		if (!bStartShot && In >= 0.3)
		{
			bStartShot = true;
			FScreenshotRequest::RequestScreenshot(TEXT("mud_drive_start.png"), false, false);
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
			// (-DIMudDriveFast: up through the high gears, foot down, straight on: her mud at speed, the air she drags
			// drawing her spray onto her sides and back. 0.17.0.)
			if (bFast)
			{
				Controls.Range = 1;
				Controls.Gear = Stage + 2;
				Controls.Throttle = 1.f;
			}
			T->HostSetControls(Controls);
		}
		// A wall along her far side, 65 cm out from it, 1.5 m tall, from behind her rear wheels to ahead of her front ones
		// (the person's rule 4: mud sticks to a building's wall): the bow wave and her tyres' side fans strike it, and it
		// must keep their mud (FDIMudStuck's decals). (Not behind her: her mudflaps catch what her rear tyres throw
		// back. Her far side, so it isn't between her and the camera.) Put up at 13 s, her foot down: she has crawled 8 m
		// from her start by then, and throws little before it.
		if (UStaticMesh* Cube = Wall || In < 13.0 ? nullptr : LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"), nullptr, LOAD_NoWarn | LOAD_Quiet))
		{
			Wall = NewObject<UStaticMeshComponent>(this, TEXT("MudWall"));
			Wall->SetStaticMesh(Cube);
			Wall->SetMobility(EComponentMobility::Static);
			Wall->ComponentTags.Add(TEXT("DINotGround"));
			Wall->SetCollisionProfileName(TEXT("BlockAll"));
			// (Put in its place before it is registered, on nothing: a static part can't be moved after.)
			Wall->SetRelativeLocationAndRotation(Mid - Side * (133.f + 65.f + 10.f) + A * 150.f - FVector(0, 0, 50.f), A.Rotation());
			Wall->SetRelativeScale3D(FVector(9.0f, 0.2f, 1.9f));
			Wall->RegisterComponent();
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: the wall stands at %s, along her far side"), *Wall->GetComponentLocation().ToCompactString());
		}
		// (Past 18 s she drives round in a circle, so she stays in the bog.)
		if (In > (bFast ? 40.0 : 18.0) && Controls.Steer == 0.f)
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
				// (How deep each is down in the ground: its walls are mudded that far in from the shoulder.)
				FString Sunk;
				for (int32 I = 0; I < Wh.Num(); ++I) Sunk += FString::Printf(TEXT("%s%.1f cm (%.0f%%)"), I ? TEXT(", ") : TEXT(""), Wh[I].Sink * 100.f, Wh[I].Radius > 0.f ? 100.f * Wh[I].Sink / Wh[I].Radius : 0.f);
				UE_LOG(LogDeadIron, Display, TEXT("mud drive test: her wheels down in the ground %s"), *Sunk);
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
		// (Then lit, close on her near rear wheel and the panels behind and above it, from a little behind: her
		// streaks at the end of the drive, as a player standing there sees them, mud_drive_close.png. 0.17.0.)
		FVector CloseEye, CloseAt;
		// (Last, low behind her near rear wheel looking forward and up into its arch: the mud that gathers in the arch
		// and packs its tread, mud_drive_arch.png; the person, 15 Dec 2026: "a build up of mud on the inside of the
		// wheel arches".)
		FVector ArchHub = FVector::ZeroVector;
		double ArchR = 45.0;
		{
			double Rearmost = 1e30, Best = -1e30;
			for (const FDIDrawnWheel& D : T->Wheels()) Rearmost = FMath::Min(Rearmost, FVector::DotProduct(D.Hub - Mid, A));
			for (const FDIDrawnWheel& D : T->Wheels())
			{
				if (FVector::DotProduct(D.Hub - Mid, A) > Rearmost + 60.0) continue;
				const double Out = FVector::DotProduct(D.Hub - Mid, Side);
				if (Out > Best)
				{
					Best = Out;
					ArchHub = D.Hub;
					ArchR = FMath::Max(20.0, D.Radius * 100.0);
				}
			}
		}
		if (EndShots >= 2 && !ArchHub.IsZero())
		{
			Aim(ArchHub - A * (ArchR * 2.6) + Side * (ArchR * 0.9) + FVector(0, 0, -ArchR * 0.35), ArchHub + A * (ArchR * 0.1) + FVector(0, 0, ArchR * 1.15));
		}
		else if (EndShots >= 1 && LookView(0, CloseEye, CloseAt))
			Aim(CloseEye - A * 90.f + FVector(0, 0, 30.f), CloseAt + A * 40.f);
		else
			Aim(Mid + Side * 520.f - A * 160.f + FVector(0, 0, 40.f), Mid - A * 120.f + FVector(0, 0, 20.f));
		// (Counted apart from the drive's wheel shots: those are not all taken on every drive.)
		if (In > 2.4 && EndShots == 0)
		{
			++EndShots;
			FScreenshotRequest::RequestScreenshot(TEXT("mud_drive_body.png"), false, false);
		}
		else if (In > 3.4 && EndShots == 1)
		{
			++EndShots;
			FScreenshotRequest::RequestScreenshot(TEXT("mud_drive_close.png"), false, false);
		}
		else if (In > 4.4 && EndShots == 2)
		{
			++EndShots;
			FScreenshotRequest::RequestScreenshot(TEXT("mud_drive_arch.png"), false, false);
		}
		// Her coat read back from the GPU after she stopped (what the body picture shows).
		if (Mud) Mud->ReadAge(T);
		if (In < 5.0 || (Mud && Mud->ReadAge(T) > 0.5 && In < 8.0)) return;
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
		// The mud on her tyres is wet through, its tread's as wet as its walls' (the person, 0.18.0: "why is the mud on the
		// tread such a different colour from the tyre wall - they should be the same. Dark & wet").
		if (Mud)
		{
			FString Wets;
			double DriestTread = 2.0, MostApart = 0.0;
			for (int32 I = 0; I < FMath::Min(8, T->Wheels().Num()); ++I)
			{
				const double Tr = Mud->WheelWet(T, I, 0), Wa = Mud->WheelWet(T, I, 1);
				Wets += FString::Printf(TEXT(" wheel %d tread %.2f wall %.2f;"), I, Tr, Wa);
				if (Tr >= 0.0) DriestTread = FMath::Min(DriestTread, Tr);
				if (Tr >= 0.0 && Wa >= 0.0) MostApart = FMath::Max(MostApart, FMath::Abs(Tr - Wa));
			}
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: how wet her tyres' mud is (0 dry, 1 wet):%s"), *Wets);
			// (Told, but the checks after it still run: their lines are wanted alongside.)
			if (DriestTread <= 1.0 && (DriestTread < 0.6 || MostApart > 0.25))
			{
				UE_LOG(LogDeadIron, Error, TEXT("DI TEST FAILED muddrive:tyrewet: her treads' mud %.2f wet at the driest, %.2f apart from its walls'"), DriestTread, MostApart);
			}
			else
			{
				Pass(FString::Printf(TEXT("tyrewet treads %.2f wet at the driest, %.2f apart from the walls"), DriestTread > 1.0 ? -1.0 : DriestTread, MostApart));
			}
		}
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
		// The wall along her far side: her mud stuck to it, 253 splats when this was set (14 Dec 2026); a fifth of that at least.
		// (On the estate's own wet grass she rides on top and pushes no bow wave out to her sides, so as not to throw lumps
		// all round her there: 9 splats, 14 Dec 2026, from her tyres' spray alone; some, not none.)
		{
			const ADIFlungMud* Drawn = TActorIterator<ADIFlungMud>(GetWorld()) ? *TActorIterator<ADIFlungMud>(GetWorld()) : nullptr;
			const int32 OnWall = Drawn ? Drawn->Stuck().Count() : 0;
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: %s"), Drawn ? *Drawn->Stuck().Describe() : TEXT("no flung mud"));
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: %s"), Drawn ? *Drawn->Clumps().Describe() : TEXT("no flung mud"));
			UE_LOG(LogDeadIron, Display, TEXT("mud drive test: arch lumps by wheel:%s"), Drawn ? *Drawn->Clumps().ArchWhere(T) : TEXT(" no flung mud"));
			// (Her tread lumps sit in her treads, all round each tyre: 0.18.0 drew them as a band sheared across the wheel's
			// face, the ring carried by a scaled wheel mesh.)
			if (Drawn)
			{
				int32 Lumps = 0, Off = 0;
				Drawn->Clumps().TreadFit(T, Lumps, Off);
				UE_LOG(LogDeadIron, Display, TEXT("mud drive test: %d tread lumps drawn, %d off her treads"), Lumps, Off);
				if (Lumps > 0 && Off > Lumps / 20)
				{
					Fail(TEXT("tread"), FString::Printf(TEXT("%d of %d tread lumps drawn off her tyres' treads"), Off, Lumps));
					return;
				}
				Pass(FString::Printf(TEXT("tread %d lumps in her treads, %d off"), Lumps, Off));
			}
			const int32 Least = FParse::Param(FCommandLine::Get(), TEXT("DIMudDriveRealGround")) ? 3 : 50;
			if (!Wall || OnWall < Least)
			{
				Fail(TEXT("wall"), FString::Printf(TEXT("only %d splats of mud stuck to the wall beside her (at least %d)"), OnWall, Least));
				return;
			}
			Pass(FString::Printf(TEXT("wall %d splats stuck to the wall beside her"), OnWall));
		}
		if (!LookCheck()) return;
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
