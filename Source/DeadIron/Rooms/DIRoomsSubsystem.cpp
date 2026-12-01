#include "Rooms/DIRoomsSubsystem.h"

#include "CollisionQueryParams.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/HUD.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Rooms/DIJetFx.h"
#include "Rooms/DIRoomHaze.h"
#include "Rooms/DIRoomsTest.h"
#include "Sim/Workshop/Coverage.h"
#include "Sim/Workshop/Finish.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DISprayJob.h"
#include "Workshop/DIWorkshopHands.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIRooms, Log, All);

namespace DIRoomsDetail
{
using DeadIronSim::V3;
using namespace DeadIronRooms;

V3 ToV3(const FVector& P) { return V3(P.X, P.Y, P.Z); }
FVector ToF(const V3& P) { return FVector(P.x, P.y, P.z); }

const TArray<Room>& Table()
{
	static TArray<Room> Rs;
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Rooms/rooms.json"));
		FString Text;
		if (!FFileHelper::LoadFileToString(Text, *Path))
		{
			UE_LOG(LogDIRooms, Warning, TEXT("[DeadIron] rooms: no %s (Tools/rooms/make_rooms.py writes it): no blast or paint room"), *Path);
			return Rs;
		}
		std::string Err;
		for (const Room& R : ReadRooms(std::string(TCHAR_TO_UTF8(*Text)), &Err)) Rs.Add(R);
		if (Rs.Num() == 0) { UE_LOG(LogDIRooms, Warning, TEXT("[DeadIron] rooms: %s didn't read: %s"), *Path, UTF8_TO_TCHAR(Err.c_str())); }
	}
	return Rs;
}

const TCHAR* MarkerOf(ERoom K) { return K == ERoom::Blast ? TEXT("DIRoomBlast") : TEXT("DIRoomPaint"); }

// A loose part's place on the rules' hooks (any int that's its own).
int32 IdOf(const ADILoosePart* L) { return L ? int32(L->GetUniqueID() & 0x7fffffff) : -1; }

bool BoundsOf(const ADILoosePart* L, FVector& Lo, FVector& Hi)
{
	const UStaticMeshComponent* C = L ? L->MeshComponent() : nullptr;
	const UStaticMesh* M = C ? C->GetStaticMesh() : nullptr;
	if (!M) return false;
	const FBox B = M->GetBoundingBox();
	Lo = B.Min;
	Hi = B.Max;
	return true;
}

HangPose PoseOfPart(const ADILoosePart* L)
{
	FVector Lo(-10), Hi(10);
	BoundsOf(L, Lo, Hi);
	return PoseOf(ToV3(Lo), ToV3(Hi));
}

double Axis(const FVector& V, int32 K) { return K == 0 ? V.X : (K == 1 ? V.Y : V.Z); }
} // namespace DIRoomsDetail
using namespace DIRoomsDetail;

UDIRoomsSubsystem* UDIRoomsSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIRoomsSubsystem>() : nullptr;
}

bool UDIRoomsSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const
{
	return WorldType == EWorldType::Game || WorldType == EWorldType::PIE;
}

TStatId UDIRoomsSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIRoomsSubsystem, STATGROUP_Tickables); }

void UDIRoomsSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	Find();
	if (InWorld.GetNetMode() != NM_DedicatedServer) HudHandle = AHUD::OnHUDPostRender.AddUObject(this, &UDIRoomsSubsystem::DrawGauge);
	ADIRoomsTest::StartIfAsked(&InWorld);
}

void UDIRoomsSubsystem::Deinitialize()
{
	AHUD::OnHUDPostRender.Remove(HudHandle);
	Super::Deinitialize();
}

void UDIRoomsSubsystem::Find()
{
	UWorld* W = GetWorld();
	if (!W) return;
	const TArray<Room>& T = Table();
	if (T.Num() == 0)
	{
		bLooked = true;
		return;
	}
	for (const Room& R : T)
	{
		bool bHave = false;
		for (const FDIRoomInWorld& Have : Rooms) bHave |= Have.Room.Id == R.Id;
		if (bHave) continue;
		for (TActorIterator<AActor> It(W); It; ++It)
		{
			if (!It->ActorHasTag(MarkerOf(R.Kind))) continue;
			FDIRoomInWorld In;
			In.Room = R;
			In.Frame = FTransform(FRotator(0.0, It->GetActorRotation().Yaw, 0.0), It->GetActorLocation());
			if (W->GetNetMode() != NM_DedicatedServer)
			{
				FActorSpawnParameters SP;
				SP.ObjectFlags |= RF_Transient;
				In.Haze = W->SpawnActor<ADIRoomHaze>(ADIRoomHaze::StaticClass(), In.Frame, SP);
				if (In.Haze) In.Haze->SetBox(ToF(R.Inside.Lo), ToF(R.Inside.Hi));
			}
			UE_LOG(LogDIRooms, Log, TEXT("[DeadIron] rooms: %s at %s yaw %.0f, %d hooks"), UTF8_TO_TCHAR(R.Id.c_str()),
				*In.Frame.GetLocation().ToCompactString(), In.Frame.Rotator().Yaw, int32(R.Hooks.size()));
			Rooms.Add(In);
			break;
		}
	}
	bLooked = Rooms.Num() == T.Num();
}

int32 UDIRoomsSubsystem::RoomAt(const FVector& World) const
{
	for (int32 I = 0; I < Rooms.Num(); ++I)
	{
		const FDIRoomInWorld& R = Rooms[I];
		Box B = R.Room.Inside;
		// (A little give: a hand at the door, a part's middle on the wire.)
		B.Lo = B.Lo - V3(2, 2, 10);
		B.Hi = B.Hi + V3(2, 2, 10);
		if (B.Has(ToV3(R.Frame.InverseTransformPosition(World)))) return I;
	}
	return -1;
}

ERoom UDIRoomsSubsystem::KindAt(const FVector& World) const
{
	const int32 I = RoomAt(World);
	return I >= 0 ? Rooms[I].Room.Kind : ERoom::None;
}

bool UDIRoomsSubsystem::HookWorld(int32 R, int32 H, FVector& OutAt, FVector& OutOut) const
{
	if (!Rooms.IsValidIndex(R) || H < 0 || H >= int32(Rooms[R].Room.Hooks.size())) return false;
	const Hook& K = Rooms[R].Room.Hooks[size_t(H)];
	OutAt = Rooms[R].Frame.TransformPosition(ToF(K.At));
	OutOut = Rooms[R].Frame.TransformVectorNoScale(ToF(K.Out)).GetSafeNormal();
	return true;
}

Hangers UDIRoomsSubsystem::HangersOf(int32 R) const
{
	static const Room Empty;
	Hangers H(Rooms.IsValidIndex(R) ? Rooms[R].Room : Empty);
	if (!Rooms.IsValidIndex(R) || !GetWorld()) return H;
	for (TActorIterator<ADILoosePart> It(GetWorld()); It; ++It)
		if (It->IsHung() && It->HungRoom() == R) H.Hang(It->HungHook(), IdOf(*It), It->Mass(), PoseOfPart(*It).HalfAlong);
	return H;
}

bool UDIRoomsSubsystem::HookAlong(const FVector& Eye, const FVector& Dir, bool bFree, int32& OutRoom, int32& OutHook) const
{
	OutRoom = OutHook = -1;
	double Best = 1e30;
	for (int32 R = 0; R < Rooms.Num(); ++R)
	{
		const FTransform& F = Rooms[R].Frame;
		const V3 E = ToV3(F.InverseTransformPosition(Eye)), D = ToV3(F.InverseTransformVectorNoScale(Dir).GetSafeNormal());
		const int32 H = HangersOf(R).Nearest(E, D, bFree);
		if (H < 0) continue;
		const double Along = (Rooms[R].Room.Hooks[size_t(H)].At - E).Dot(D);
		if (Along < Best)
		{
			Best = Along;
			OutRoom = R;
			OutHook = H;
		}
	}
	return OutRoom >= 0;
}

FString UDIRoomsSubsystem::HangRefusal(const ADILoosePart* L, int32 R, int32 H) const
{
	if (!L || !Rooms.IsValidIndex(R)) return TEXT("Point at a hook");
	Hangers Hs = HangersOf(R);
	Hs.Unhang(IdOf(L));
	const HangPose P = PoseOfPart(L);
	const std::string Why = Hs.Refusal(H, L->Mass(), P.HalfAlong, std::string(TCHAR_TO_UTF8(*L->Label().ToLower())));
	if (!Why.empty()) return UTF8_TO_TCHAR(Why.c_str());
	// It mustn't reach the floor.
	if (Rooms[R].Room.Hooks[size_t(H)].At.z - P.Drop < Rooms[R].Room.Inside.Lo.z + 3.0)
		return FString::Printf(TEXT("The %s is too long to hang there: it'd sit on the floor"), *L->Label().ToLower());
	return FString();
}

FTransform UDIRoomsSubsystem::HangTransform(const ADILoosePart* L, int32 R, int32 H, uint8 Turn) const
{
	FVector At, Out;
	if (!L || !HookWorld(R, H, At, Out)) return L ? L->GetActorTransform() : FTransform::Identity;
	FVector Lo(-10), Hi(10);
	BoundsOf(L, Lo, Hi);
	const HangPose P = PoseOf(ToV3(Lo), ToV3(Hi));
	// Its thin side faces the way the hook does, turned Turn eighths about the vertical; up stays up.
	const FVector O = FRotator(0.0, 45.0 * (Turn % 8), 0.0).RotateVector(FVector(Out.X, Out.Y, 0.0).GetSafeNormal());
	FVector Img[3];
	Img[P.Up] = FVector::UpVector;
	Img[P.Thin] = O;
	Img[P.Along] = FVector::CrossProduct(FVector::UpVector, O);
	if (FVector::DotProduct(FVector::CrossProduct(Img[0], Img[1]), Img[2]) < 0.0) Img[P.Along] = -Img[P.Along];
	const FMatrix M(Img[0], Img[1], Img[2], FVector::ZeroVector);
	const FQuat Q = M.ToQuat();
	// Its top's middle at the hook, a centimetre under it; on a wall hook, its back off the wall.
	FVector Top = FVector(P.Top.x, P.Top.y, P.Top.z);
	const double HalfThin = (Axis(Hi, P.Thin) - Axis(Lo, P.Thin)) / 2.0;
	FVector Hook = At - FVector(0, 0, 1);
	if (Rooms[R].Room.Hooks[size_t(H)].Kind == EHook::Wall) Hook += Out * FMath::Max(0.0, HalfThin - 7.0);
	return FTransform(Q, Hook - Q.RotateVector(Top));
}

bool UDIRoomsSubsystem::HostHang(ADILoosePart* L, int32 R, int32 H, FString& OutWhy)
{
	OutWhy = HangRefusal(L, R, H);
	if (!OutWhy.IsEmpty()) return false;
	L->HostHang(R, H, 0, HangTransform(L, R, H, 0));
	UE_LOG(LogDIRooms, Log, TEXT("[DeadIron] rooms: the %s hung on hook %d of %s"), *L->Label(), H, UTF8_TO_TCHAR(Rooms[R].Room.Id.c_str()));
	return true;
}

void UDIRoomsSubsystem::HostTurn(ADILoosePart* L, int32 By)
{
	if (!L || !L->IsHung()) return;
	const uint8 Turn = uint8((int32(L->HungTurn()) + By % 8 + 8) % 8);
	L->HostHang(L->HungRoom(), L->HungHook(), Turn, HangTransform(L, L->HungRoom(), L->HungHook(), Turn));
}

bool UDIRoomsSubsystem::HostAdjustJob(const FVector& World, DeadIronWorkshop::Job& J, FString& OutWhy, FString& OutNote) const
{
	const int32 I = RoomAt(World);
	const ERoom K = I >= 0 ? Rooms[I].Room.Kind : ERoom::None;
	const std::string Why = Check(K, J.Act);
	OutWhy = UTF8_TO_TCHAR(Why.c_str());
	if (!Why.empty()) return false;
	static const Air Open;
	const std::string Note = Adjust(K, I >= 0 ? Rooms[I].Air : Open, J);
	OutNote = UTF8_TO_TCHAR(Note.c_str());
	return true;
}

void UDIRoomsSubsystem::NoteFiring(const FVector& World, uint8 Firing)
{
	if (!Firing) return;
	const int32 I = RoomAt(World);
	if (I < 0) return;
	(Firing == 2 ? Rooms[I].Blasting : Rooms[I].Spraying)++;
}

double UDIRoomsSubsystem::DustAt(const FVector& World) const
{
	const int32 I = RoomAt(World);
	return I >= 0 ? Rooms[I].Air.Haze() : 0.0;
}

void UDIRoomsSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W) return;
	if (!bLooked)
	{
		LookAgainIn -= DeltaTime;
		if (LookAgainIn <= 0)
		{
			LookAgainIn = 2.0;
			Find();
		}
	}
	FeedJets(DeltaTime);
	for (FDIRoomInWorld& R : Rooms)
	{
		R.Air.Step(DeltaTime, R.Room.Kind, R.Blasting, R.Spraying);
		R.Blasting = R.Spraying = 0;
		if (R.Haze) R.Haze->Show(float(R.Air.Dust), float(R.Air.Mist), R.Room.Kind == ERoom::Paint);
	}
}

void UDIRoomsSubsystem::FeedJets(float Dt)
{
	UWorld* W = GetWorld();
	const bool bDraw = W->GetNetMode() != NM_DedicatedServer;
	TSet<TWeakObjectPtr<UDIWorkshopHands>> Seen;
	for (TActorIterator<APawn> It(W); It; ++It)
	{
		UDIWorkshopHands* H = It->FindComponentByClass<UDIWorkshopHands>();
		if (!H) continue;
		const uint8 F = H->FiringNow();
		TWeakObjectPtr<ADIJetFx>* Have = Jets.Find(H);
		if (!F && (!Have || !Have->IsValid())) continue;
		Seen.Add(H);
		// Where the nozzle is and where it's pointed: the owner's own aim, or the pawn's as replicated.
		FVector Eye, Dir;
		if (!H->LocalAim(Eye, Dir))
		{
			Eye = It->GetPawnViewLocation();
			Dir = It->GetBaseAimRotation().Vector();
		}
		const FVector Right = FVector::CrossProduct(FVector::UpVector, Dir).GetSafeNormal();
		const FVector Nozzle = Eye + Dir * 42.0 + Right * 13.0 - FVector(0, 0, 14.0);
		NoteFiring(Nozzle, F);
		if (!bDraw) continue;
		ADIJetFx* Fx = Have ? Have->Get() : nullptr;
		if (!Fx && F)
		{
			FActorSpawnParameters SP;
			SP.ObjectFlags |= RF_Transient;
			Fx = W->SpawnActor<ADIJetFx>(ADIJetFx::StaticClass(), FTransform(Nozzle), SP);
			Jets.Add(H, Fx);
		}
		if (!Fx) continue;
		// What it meets: the job's own hit on the sprayer's machine, else the world's.
		FDIJetAim A;
		A.Nozzle = Nozzle;
		A.Dir = Dir;
		A.bFiring = F != 0;
		A.bGrit = F == 2;
		A.Colour = H->JetColourNow();
		const FDISprayJob* J = H->LiveJob();
		FVector At;
		if (J && J->Hit(At))
		{
			A.bHit = true;
			A.At = At;
			A.Normal = -Dir;
		}
		else
		{
			FCollisionQueryParams Q(SCENE_QUERY_STAT(DIJetAim), false);
			Q.AddIgnoredActor(*It);
			FHitResult Hit;
			if (W->LineTraceSingleByChannel(Hit, Nozzle, Nozzle + Dir * 220.0, ECC_Visibility, Q))
			{
				A.bHit = true;
				A.At = Hit.ImpactPoint;
				A.Normal = Hit.ImpactNormal;
			}
		}
		Fx->Feed(A, Dt);
	}
	// Jets whose tool has gone: let what's in the air settle, then away.
	for (auto It = Jets.CreateIterator(); It; ++It)
	{
		ADIJetFx* Fx = It.Value().Get();
		if (!Fx)
		{
			It.RemoveCurrent();
			continue;
		}
		if (!Seen.Contains(It.Key()))
		{
			FDIJetAim Off;
			Fx->Feed(Off, Dt);
		}
		if (!Fx->Busy() && (!It.Key().IsValid() || !It.Key()->FiringNow()))
		{
			Fx->Destroy();
			It.RemoveCurrent();
		}
	}
}

void UDIRoomsSubsystem::DrawGauge(AHUD* Hud, UCanvas* Canvas)
{
	if (!Hud || !Canvas || !GEngine) return;
	const APlayerController* PC = Hud->GetOwningPlayerController();
	const APawn* P = PC ? PC->GetPawn() : nullptr;
	const UDIWorkshopHands* H = P ? P->FindComponentByClass<UDIWorkshopHands>() : nullptr;
	const FDISprayJob* J = H ? H->LiveJob() : nullptr;
	if (!J) return;
	UFont* Font = GEngine->GetSmallFont();
	// The mini game's gauge, over the prompts: how far off you are against the tool's sweet spot, how
	// much of the part is done, how good it's coming out.
	const bool bBlast = J->Job().Act == DeadIronWorkshop::EAct::Blast;
	// No gauge for the blaster (the person, 0.5.2: "remove mini game for sandblasting (I dont want a
	// proximity readout)"): the prompt line says how much is bare.
	if (bBlast) return;
	const DeadIronWorkshop::Tool T = bBlast ? DeadIronWorkshop::Tool::Blaster() : DeadIronWorkshop::Tool::Gun();
	const double Near = DeadIronWorkshop::Spray::Near * T.NearScale / T.Band, Far = DeadIronWorkshop::Spray::Far * T.FarScale * T.Band;
	const double Span = Far * 1.6;
	const float W = 380.f, X0 = (Canvas->ClipX - W) * 0.5f, Y0 = Canvas->ClipY * 0.64f;
	auto Px = [&](double D) { return X0 + W * float(FMath::Clamp(D / Span, 0.0, 1.0)); };
	Hud->DrawRect(FLinearColor(0.f, 0.f, 0.f, 0.55f), X0 - 8.f, Y0 - 24.f, W + 16.f, 74.f);
	Hud->DrawRect(FLinearColor(0.75f, 0.18f, 0.12f, 0.85f), X0, Y0, Px(Near) - X0, 10.f);
	Hud->DrawRect(FLinearColor(0.22f, 0.7f, 0.25f, 0.9f), Px(Near), Y0, Px(Far) - Px(Near), 10.f);
	Hud->DrawRect(FLinearColor(0.85f, 0.62f, 0.15f, 0.85f), Px(Far), Y0, X0 + W - Px(Far), 10.f);
	FVector At;
	FVector Eye, Dir;
	if (J->Hit(At) && H->LocalAim(Eye, Dir))
	{
		const float N = Px(FVector::Dist(Eye, At) - 45.0);   // (from the nozzle, not the eye)
		Hud->DrawRect(FLinearColor::White, N - 2.f, Y0 - 5.f, 4.f, 20.f);
	}
	Canvas->SetDrawColor(FColor(230, 230, 230));
	Canvas->DrawText(Font, TEXT("too close"), X0, Y0 - 20.f);
	Canvas->DrawText(Font, TEXT("sweet spot"), Px((Near + Far) * 0.5) - 30.f, Y0 - 20.f);
	Canvas->DrawText(Font, TEXT("too far"), X0 + W - 44.f, Y0 - 20.f);
	// Covered, and how good.
	const float C = FMath::Clamp(J->Covered(), 0.f, 1.f);
	// (The mark where it finishes by itself: 80 % for primer and paint, Finish.h AutoDoneShare.)
	const DeadIronWorkshop::EAct Act = J->Job().Act;
	const float Mark = Act == DeadIronWorkshop::EAct::Coat ? DeadIronWorkshop::Spray::Done : float(DeadIronWorkshop::AutoDoneShare(Act));
	Hud->DrawRect(FLinearColor(0.15f, 0.15f, 0.15f, 0.9f), X0, Y0 + 20.f, W, 8.f);
	Hud->DrawRect(C >= Mark ? FLinearColor(0.3f, 0.8f, 0.35f) : FLinearColor(0.85f, 0.85f, 0.85f), X0, Y0 + 20.f, W * C, 8.f);
	Hud->DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.8f), X0 + W * Mark - 1.f, Y0 + 17.f, 2.f, 14.f);
	const float Q = J->Quality();
	const TCHAR* Grade = Q > 0.92f ? TEXT("A") : (Q > 0.8f ? TEXT("B") : (Q > 0.65f ? TEXT("C") : TEXT("D")));
	const double Dust = DustAt(P->GetActorLocation());
	const FString Line = FString::Printf(TEXT("%s %.0f%%   finish %s%s"), bBlast ? TEXT("Bare metal") : TEXT("Covered"), C * 100.f, Grade,
		Dust > 0.55 ? TEXT("   dust's thick: let it settle") : (Dust > 0.3 && !bBlast ? TEXT("   dusty: grit in the paint") : TEXT("")));
	Canvas->DrawText(Font, Line, X0, Y0 + 32.f);
}
