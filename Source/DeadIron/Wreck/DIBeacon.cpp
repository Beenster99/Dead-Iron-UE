#include "Wreck/DIBeacon.h"

#include <cmath>

#include "Camera/PlayerCameraManager.h"
#include "CanvasItem.h"
#include "DeadIron.h"
#include "Diagnosis/DIDiagnosisSubsystem.h"
#include "Engine/Canvas.h"
#include "Engine/Font.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerState.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Net/UnrealNetwork.h"
#include "Ping/DIPing.h"
#include "Sim/Chart/Grid.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Wreck/DIWreckSubsystem.h"

namespace
{
const FLinearColor WreckRed(0.85f, 0.12f, 0.08f);
bool HoldsClipboard(const AActor* Pawn)
{
	const UDIKitComponent* K = UDIKitComponent::Of(Pawn);
	const ADIKitItem* C = K ? K->Carrying() : nullptr;
	return C && C->Kind() == UDIDiagnosisSubsystem::ClipboardKind;
}
} // namespace

ADIBeacon::ADIBeacon()
{
	bReplicates = true;
	bAlwaysRelevant = true;
	SetReplicatingMovement(false);
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.TickInterval = 1.f;
	RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("At"));
}

void ADIBeacon::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIBeacon, Kind);
	DOREPLIFETIME(ADIBeacon, Label);
	DOREPLIFETIME(ADIBeacon, Who);
	DOREPLIFETIME(ADIBeacon, Colour);
}

const TCHAR* ADIBeacon::Word(EDIBeaconKind K)
{
	switch (K)
	{
	case EDIBeaconKind::Wreck: return TEXT("Wreck");
	case EDIBeaconKind::Cross: return TEXT("Cross here");
	case EDIBeaconKind::Bog: return TEXT("Bog");
	case EDIBeaconKind::Gate: return TEXT("Gate");
	case EDIBeaconKind::Rocky: return TEXT("Rocky");
	case EDIBeaconKind::Note: return TEXT("Note");
	default: return TEXT("Note");
	}
}

FString ADIBeacon::Title() const { return Kind == EDIBeaconKind::Wreck && !Label.IsEmpty() ? FString(Word(Kind)) + TEXT(": ") + Label : FString(Word(Kind)); }

void ADIBeacon::SimAt(double& X, double& Z) const
{
	const DeadIronSim::V3 P = DITruckFrame::FromUnreal(GetActorLocation());
	X = P.x;
	Z = P.z;
}

void ADIBeacon::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (!HasAuthority() || Kind != EDIBeaconKind::Wreck) return;
	// A wreck's beacon goes when the wreck does (its deal over). After a load it finds its wreck again by its key.
	if (!Truck.IsValid() && !Key.IsEmpty())
		if (const UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(this)) Truck = Wr->HostTruckOfKey(Key);
	if (!Truck.IsValid() && GetWorld()->GetTimeSeconds() - Planted > 20.0) Destroy();
}

ADIBeacon* ADIBeacon::HostStand(UWorld* W, EDIBeaconKind K, const FVector& At, const FString& InLabel, const FString& InWho, const FLinearColor& InColour, const FString& InKey)
{
	if (!W || W->GetNetMode() == NM_Client) return nullptr;
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADIBeacon* B = W->SpawnActor<ADIBeacon>(ADIBeacon::StaticClass(), At, FRotator::ZeroRotator, P);
	if (!B) return nullptr;
	B->Kind = K;
	B->Label = InLabel;
	B->Who = InWho;
	B->Colour = K == EDIBeaconKind::Wreck ? WreckRed : InColour;
	B->Key = InKey;
	B->Planted = W->GetTimeSeconds();
	return B;
}

void ADIBeacon::HostPress(APawn* By, const FVector& At, FString& Said)
{
	UWorld* W = By ? By->GetWorld() : nullptr;
	if (!W || !By->HasAuthority()) return;
	if (!HoldsClipboard(By))
	{
		Said = TEXT("Take the clipboard to plant a beacon or a route note.");
		return;
	}
	if (FVector::Dist(By->GetActorLocation(), At) > PlantCm + 200.f)
	{
		Said = TEXT("Too far off to mark: come closer.");
		return;
	}
	APlayerState* PS = By->GetPlayerState();
	const FString Name = PS ? PS->GetPlayerName() : FString(TEXT("Someone"));
	FLinearColor Col(1.f, 0.55f, 0.1f);
	if (const ADIPlayerState* DPS = Cast<ADIPlayerState>(PS)) Col = DPS->GetColour();

	// A surveyed wreck near where you look: its beacon.
	UDIWreckSubsystem* Wr = UDIWreckSubsystem::Get(W);
	const UDITruckSubsystem* TS = UDITruckSubsystem::Get(W);
	ADITruck* Best = nullptr;
	double BestD = SiteNear;
	if (Wr && TS)
		for (ADITruck* T : TS->AllTrucks())
		{
			if (!IsValid(T) || !Wr->HostSurveyed(T)) continue;
			const double D = FVector::Dist(T->GetActorLocation(), At);
			if (D < BestD)
			{
				BestD = D;
				Best = T;
			}
		}
	if (Best)
	{
		const FString Key = Wr->HostKeyOf(Best);
		for (TActorIterator<ADIBeacon> It(W); It; ++It)
			if (It->Kind == EDIBeaconKind::Wreck && (It->Truck.Get() == Best || (!Key.IsEmpty() && It->Key == Key)))
			{
				Said = FString::Printf(TEXT("%s is marked already (by %s)."), *It->Title(), *It->Who);
				return;
			}
		// On the wreck itself, a little over its middle.
		FVector Mid, Half;
		Best->GetActorBounds(true, Mid, Half);
		ADIBeacon* B = HostStand(W, EDIBeaconKind::Wreck, Mid + FVector(0, 0, Half.Z + 50.f), UDIDiagnosisSubsystem::TitleOf(Best), Name, Col, Key);
		if (B)
		{
			B->Truck = Best;
			B->ByPlayer = PS;
			Said = FString::Printf(TEXT("Beacon planted: %s. It shows on the map, on the compass and on everyone's screen."), *B->Title());
		}
		return;
	}

	// Your own note near it: change what it says (and at the end of the list, rub it out).
	for (TActorIterator<ADIBeacon> It(W); It; ++It)
		if (It->Kind != EDIBeaconKind::Wreck && It->ByPlayer.Get() == PS && FVector::Dist(It->GetActorLocation(), At) < NoteNear)
		{
			const uint8 Next = uint8(It->Kind) + 1;
			if (Next >= uint8(EDIBeaconKind::Count))
			{
				It->Destroy();
				Said = TEXT("Route note rubbed out.");
				return;
			}
			It->Kind = EDIBeaconKind(Next);
			It->ForceNetUpdate();
			Said = FString::Printf(TEXT("Route note: %s (again to change it)."), Word(It->Kind));
			return;
		}

	// A new note (your oldest goes past MostNotes).
	TArray<ADIBeacon*> Mine;
	for (TActorIterator<ADIBeacon> It(W); It; ++It)
		if (It->Kind != EDIBeaconKind::Wreck && It->ByPlayer.Get() == PS) Mine.Add(*It);
	if (Mine.Num() >= MostNotes)
	{
		Mine.Sort([](const ADIBeacon& A, const ADIBeacon& B) { return A.Planted < B.Planted; });
		Mine[0]->Destroy();
	}
	if (ADIBeacon* B = HostStand(W, EDIBeaconKind::Cross, At + FVector(0, 0, 30.f), FString(), Name, Col, FString()))
	{
		B->ByPlayer = PS;
		Said = TEXT("Route note: Cross here (again to change it: Bog, Gate, Rocky, Note).");
	}
}

void ADIBeacon::DrawAll(UCanvas* Canvas, const APlayerController* PC, UFont* Font, bool bCompass)
{
	if (!Canvas || !PC || !PC->PlayerCameraManager) return;
	const FVector Cam = PC->PlayerCameraManager->GetCameraLocation();
	const FVector Fwd = PC->PlayerCameraManager->GetCameraRotation().Vector();
	const float W = Canvas->ClipX, H = Canvas->ClipY, Edge = 40.f;
	TArray<const ADIBeacon*> Wrecks;
	for (TActorIterator<ADIBeacon> It(PC->GetWorld()); It; ++It)
	{
		const ADIBeacon* B = *It;
		const FVector At = B->GetActorLocation();
		const double Cm = FVector::Dist(Cam, At);
		const bool bWreck = B->Kind == EDIBeaconKind::Wreck;
		if (bWreck) Wrecks.Add(B);
		if (!bWreck && Cm > NotesWithin) continue;
		const bool bAhead = FVector::DotProduct(At - Cam, Fwd) > 0.0;
		const FVector Proj = Canvas->Project(At);
		FVector2D S(Proj.X, Proj.Y);
		const bool bOn = bAhead && S.X >= Edge && S.X <= W - Edge && S.Y >= Edge && S.Y <= H - Edge;
		// (Notes only when they're in view; a wreck's beacon held at the screen's edge, the way it lies.)
		if (!bOn && !bWreck) continue;
		if (!bOn)
		{
			FVector2D D = S - FVector2D(W * 0.5f, H * 0.5f);
			if (!bAhead) D = -D;
			if (D.IsNearlyZero()) D = FVector2D(0.f, 1.f);
			const float Kx = (W * 0.5f - Edge) / FMath::Max(FMath::Abs(D.X), 1e-3f);
			const float Ky = (H * 0.5f - Edge) / FMath::Max(FMath::Abs(D.Y), 1e-3f);
			S = FVector2D(W * 0.5f, H * 0.5f) + D * FMath::Min(Kx, Ky);
		}
		const FLinearColor C = B->Colour;
		// A wreck: a flag on a pole. A note: a small square.
		auto Seg = [&](const FVector2D& A, const FVector2D& Bp, float T, const FLinearColor& Col) {
			FCanvasLineItem L(A, Bp);
			L.LineThickness = T;
			L.SetColor(Col);
			Canvas->DrawItem(L);
		};
		const FLinearColor Dark(0.f, 0.f, 0.f, 0.6f);
		if (bWreck)
		{
			const FVector2D Foot = S, Top = S + FVector2D(0, -26), Tip = S + FVector2D(16, -20), Low = S + FVector2D(0, -14);
			for (int32 Pass = 0; Pass < 2; ++Pass)
			{
				const float T = Pass ? 2.5f : 5.f;
				const FLinearColor Col = Pass ? C : Dark;
				Seg(Foot, Top, T, Col);
				Seg(Top, Tip, T, Col);
				Seg(Tip, Low, T, Col);
			}
		}
		else
		{
			const float R = 6.f;
			const FVector2D P[4] = {S + FVector2D(-R, -R), S + FVector2D(R, -R), S + FVector2D(R, R), S + FVector2D(-R, R)};
			for (int32 Pass = 0; Pass < 2; ++Pass)
				for (int32 K = 0; K < 4; ++K) Seg(P[K], P[(K + 1) % 4], Pass ? 2.f : 4.f, Pass ? C : Dark);
		}
		const double M = Cm / 100.0;
		const FString Dist = M >= 1000.0 ? FString::Printf(TEXT("%.1f km"), M / 1000.0) : FString::Printf(TEXT("%.0f m"), M);
		FCanvasTextItem T(S + FVector2D(0.f, 8.f), FText::FromString(B->Title() + TEXT("  ") + Dist), Font, C);
		T.bCentreX = true;
		T.bOutlined = true;
		T.OutlineColor = FLinearColor::Black;
		Canvas->DrawItem(T);
	}
	// The compass held up: each wreck's bearing and distance from where you stand, beside it (bottom right).
	if (bCompass && Wrecks.Num() > 0)
	{
		const APawn* Me = PC->GetPawn();
		const DeadIronSim::V3 From = DITruckFrame::FromUnreal(Me ? Me->GetActorLocation() : Cam);
		float Y = H * 0.62f;
		for (const ADIBeacon* B : Wrecks)
		{
			double X, Z;
			B->SimAt(X, Z);
			const double Brg = DeadIronChart::BearingTo(From.x, From.z, X, Z);
			const double M = std::sqrt((X - From.x) * (X - From.x) + (Z - From.z) * (Z - From.z));
			const FString Line = FString::Printf(TEXT("%s   %03.0f deg   %s"), *B->Title(), Brg, *(M >= 1000.0 ? FString::Printf(TEXT("%.1f km"), M / 1000.0) : FString::Printf(TEXT("%.0f m"), M)));
			FCanvasTextItem T(FVector2D(W * 0.62f, Y), FText::FromString(Line), Font, WreckRed);
			T.bOutlined = true;
			T.OutlineColor = FLinearColor::Black;
			Canvas->DrawItem(T);
			Y += 20.f;
		}
	}
}

// ---- the save: one line each, kind, x, y, z (cm), who, key, label ----

void ADIBeacon::SaveAll(UWorld* W, TArray<uint8>& Out)
{
	if (!W) return;
	FString S;
	for (TActorIterator<ADIBeacon> It(W); It; ++It)
	{
		const FVector P = It->GetActorLocation();
		S += FString::Printf(TEXT("%d\t%.0f\t%.0f\t%.0f\t%s\t%s\t%s\n"), int32(It->Kind), P.X, P.Y, P.Z, *It->Who.Replace(TEXT("\t"), TEXT(" ")), *It->Key, *It->Label.Replace(TEXT("\t"), TEXT(" ")));
	}
	const FTCHARToUTF8 U(*S);
	Out.Append(reinterpret_cast<const uint8*>(U.Get()), U.Length());
}

void ADIBeacon::LoadAll(UWorld* W, const TArray<uint8>& In)
{
	if (!W || W->GetNetMode() == NM_Client) return;
	for (TActorIterator<ADIBeacon> It(W); It; ++It) It->Destroy();
	const FUTF8ToTCHAR Conv(reinterpret_cast<const ANSICHAR*>(In.GetData()), In.Num());
	const FString Text(Conv.Length(), Conv.Get());
	TArray<FString> Lines;
	Text.ParseIntoArrayLines(Lines);
	for (const FString& L : Lines)
	{
		TArray<FString> F;
		L.ParseIntoArray(F, TEXT("\t"), false);
		if (F.Num() < 7) continue;
		const int32 K = FCString::Atoi(*F[0]);
		if (K < 0 || K >= int32(EDIBeaconKind::Count)) continue;
		HostStand(W, EDIBeaconKind(K), FVector(FCString::Atod(*F[1]), FCString::Atod(*F[2]), FCString::Atod(*F[3])), F[6], F[4], FLinearColor(1.f, 0.55f, 0.1f), F[5]);
	}
}

// ---- the hands ----

UDIBeaconHands::UDIBeaconHands()
{
	PrimaryComponentTick.bCanEverTick = true;
	SetIsReplicatedByDefault(true);
}

UDIBeaconHands* UDIBeaconHands::Of(const AActor* Pawn) { return Pawn ? Pawn->FindComponentByClass<UDIBeaconHands>() : nullptr; }

void UDIBeaconHands::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
	const APawn* Me = Cast<APawn>(GetOwner());
	const APlayerController* PC = Me ? Cast<APlayerController>(Me->GetController()) : nullptr;
	if (!PC || !PC->IsLocalController() || PC->bShowMouseCursor || !HoldsClipboard(Me)) return;
	if (const UDIKitComponent* K = UDIKitComponent::Of(Me); K && K->PanelOpen()) return;
	FDIPrompts::Add(FString::Printf(TEXT("%s: plant a beacon by a surveyed wreck, or a route note"), *FDIPrompts::Key(EDIKey::AltWork)));
	if (FDIKeys::Just(PC, EDIKey::AltWork) || FDIKeys::PadJust(PC, EDIKey::AltWork))
	{
		FVector At;
		if (!ADIPing::LookedAt(PC, At) || FVector::Dist(At, Me->GetActorLocation()) > ADIBeacon::PlantCm) At = Me->GetActorLocation() - FVector(0, 0, 90.f);
		Press(At);
	}
}

void UDIBeaconHands::Press(const FVector& At) { ServerPress(At); }

void UDIBeaconHands::ServerPress_Implementation(const FVector& At)
{
	FString S;
	ADIBeacon::HostPress(Cast<APawn>(GetOwner()), At, S);
	ClientSaid(S);
}

void UDIBeaconHands::ClientSaid_Implementation(const FString& S)
{
	Said = S;
	if (UDIKitComponent* K = UDIKitComponent::Of(GetOwner())) K->Say(S, 6.f);
}
