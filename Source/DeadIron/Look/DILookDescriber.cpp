#include "Look/DILookDescriber.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/Character.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerState.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Misc/Paths.h"
#include "Sim/Look/Describe.h"
#include "Sim/Vehicle/SimJson.h"
#include "UI/DIPrompts.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIPartShapes.h"
#include "Workshop/DITeardownComponent.h"
#include "Workshop/DIWorkshopHands.h"

namespace DILookDetail
{
std::string LookUtf8(const FString& S) { return std::string(TCHAR_TO_UTF8(*S)); }
FString LookText(const std::string& S) { return FString(UTF8_TO_TCHAR(S.c_str())); }

// The words, read once: Data/Look/look.json, and the shed upgrades' names (Data/Upgrades/upgrades.json).
struct FWords
{
	DeadIronDescribe::Book Book;
	TMap<FString, DeadIronDescribe::Thing> Upgrades;
	bool bRead = false;
};
FWords& Words()
{
	static FWords W;
	if (W.bRead) return W;
	W.bRead = true;
	const FString Dir = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data"));
	std::string Error;
	if (!DeadIronDescribe::ReadBookFile(LookUtf8(Dir / TEXT("Look/look.json")), W.Book, &Error))
		{ UE_LOG(LogTemp, Warning, TEXT("[DeadIron] look: Data/Look/look.json didn't read (%s): nothing looked at is described"), *LookText(Error)); }
	DeadIronSim::Json U;
	if (DeadIronSim::Json::ParseFile(LookUtf8(Dir / TEXT("Upgrades/upgrades.json")), U))
		if (const DeadIronSim::Json* List = U.Get("upgrades"))
			for (const DeadIronSim::Json& E : List->A)
			{
				DeadIronDescribe::Thing T;
				T.Name = E.Str("name");
				T.About = DeadIronDescribe::FirstSentence(E.Str("gives"));
				if (!T.Name.empty()) W.Upgrades.Add(LookText(E.Str("id")), T);
			}
	return W;
}

FString Said(const DeadIronDescribe::Thing& T) { return LookText(DeadIronDescribe::Line(T)); }

const DeadIronDescribe::Thing* Find(const FString& Key) { return Words().Book.Find(LookUtf8(Key)); }

FString KindName(FName Kind)
{
	const DeadIronDescribe::Thing* K = Find(TEXT("kind:") + Kind.ToString().ToLower());
	return K ? TEXT("the ") + LookText(K->Name) : FString();
}
} // namespace DILookDetail

FString FDILookDescriber::LineFor(const AActor* A, FName Part)
{
	using namespace DILookDetail;
	if (!A) return FString();
	if (const ADITruck* T = Cast<ADITruck>(A))
	{
		const FString Kind = T->Kind.ToString().ToLower();
		if (!Part.IsNone())
		{
			if (const DeadIronWorkshop::Place* P = DIPartShapes::PlaceOf(T->Kind, Part))
				return Said(DeadIronDescribe::OfPart(*P, LookUtf8(KindName(T->Kind))));
		}
		// Her body, frame or fittings, or her as a whole.
		DeadIronDescribe::Thing Th;
		if (const DeadIronDescribe::Thing* K = Find(TEXT("kind:") + Kind)) Th = *K;
		else Th.Name = DeadIronDescribe::Humanise(LookUtf8(Kind));
		if (!Part.IsNone() && Part != FName(TEXT("shell")))
		{
			const FString Bit = DIPartShapes::Label(T->Kind, Part);
			Th.About = LookUtf8(FString::Printf(TEXT("her %s"), *Bit));
		}
		return Said(Th);
	}
	if (const ADIKitItem* I = Cast<ADIKitItem>(A))
	{
		DeadIronDescribe::Thing Th;
		if (const DeadIronDescribe::Thing* K = Find(TEXT("kit:") + I->Kind().ToString())) Th = *K;
		Th.Name = LookUtf8(I->Label());   // (with what is left in it: "Jerry can of diesel (20 l)")
		return Said(Th);
	}
	if (const ADILoosePart* L = Cast<ADILoosePart>(A))
	{
		DeadIronDescribe::Thing Th;
		Th.Name = DeadIronDescribe::Humanise(LookUtf8(L->Label()));
		const FString Of = KindName(L->Kind());
		Th.About = LookUtf8(Of.IsEmpty() ? FString(TEXT("A part off a truck")) : TEXT("A part off ") + Of);
		return Said(Th);
	}
	if (const ACharacter* C = Cast<ACharacter>(A))
	{
		const APlayerState* PS = C->GetPlayerState();
		if (!PS) return FString();
		DeadIronDescribe::Thing Th;
		Th.Name = LookUtf8(PS->GetPlayerName());
		Th.About = "one of the team";
		return Said(Th);
	}
	// A shed prop (Tools/shed/ue_shed.py tags it Prop:<prop>), a shed upgrade's (DIUpgrade_<id>), a piece of
	// gear (DIGearKind_<kind>).
	FString Prop, Upgrade;
	for (const FName& Tag : A->Tags)
	{
		const FString S = Tag.ToString();
		if (S.StartsWith(TEXT("Prop:"))) Prop = S.Mid(5);
		else if (S.StartsWith(TEXT("DIGearKind_")) && Prop.IsEmpty()) Prop = S.Mid(11);
		else if (S.StartsWith(TEXT("DIUpgrade_"))) Upgrade = S.Mid(10);
	}
	if (!Prop.IsEmpty())
		if (const DeadIronDescribe::Thing* P = Find(TEXT("prop:") + Prop)) return Said(*P);
	if (!Upgrade.IsEmpty())
		if (const DeadIronDescribe::Thing* U = Words().Upgrades.Find(Upgrade)) return Said(*U);
	// Its class (or one it comes from): "class:DIOverheadHoist".
	for (const UClass* C = A->GetClass(); C; C = C->GetSuperClass())
		if (const DeadIronDescribe::Thing* K = Find(TEXT("class:") + C->GetName())) return Said(*K);
	if (!Prop.IsEmpty()) return LookText(DeadIronDescribe::Humanise(LookUtf8(Prop)));
	return FString();
}

static TWeakObjectPtr<const AActor> GLastSeen;
const AActor* FDILookDescriber::LastSeen() { return GLastSeen.Get(); }

void FDILookDescriber::Say(const APlayerController* PC)
{
	using namespace DILookDetail;
	GLastSeen.Reset();
	if (!PC || PC->bShowMouseCursor) return;
	const APawn* Me = PC->GetPawn();
	if (!Me || !Me->IsA(ACharacter::StaticClass())) return;   // (in a seat the cab's controls say themselves)
	UWorld* World = PC->GetWorld();
	if (!World) return;
	const UDIKitComponent* Kit = UDIKitComponent::Of(Me);
	if (Kit && Kit->PanelOpen()) return;
	FVector Eye;
	FRotator Rot;
	PC->GetPlayerViewPoint(Eye, Rot);
	const FVector Dir = Rot.Vector();

	// What the look meets first (not you, nor what you carry).
	FCollisionQueryParams Q(SCENE_QUERY_STAT(DILook), false);
	Q.AddIgnoredActor(Me);
	TArray<AActor*> Mine;
	Me->GetAttachedActors(Mine, true, true);
	Q.AddIgnoredActors(Mine);
	if (Kit && Kit->Carrying()) Q.AddIgnoredActor(Kit->Carrying());
	FHitResult Hit;
	const bool bHit = World->LineTraceSingleByChannel(Hit, Eye, Eye + Dir * Reach, ECC_Visibility, Q);
	double Nearest = bHit ? Hit.Distance : Reach;
	const AActor* Seen = bHit ? Hit.GetActor() : nullptr;
	FName Part = NAME_None;

	// Do not label a farther part until all nearer candidates are ready.
	bool bWaitingForShape = false;
	// A truck's parts have no collision (her body's box is what is bumped into): her parts' own shapes.
	for (TActorIterator<ADITruck> It(World); It; ++It)
	{
		const ADITruck* T = *It;
		if (!T || FVector::DistSquared(T->GetActorLocation(), Eye) > FMath::Square(Reach + 1500.0)) continue;
		for (const TPair<FName, TObjectPtr<UStaticMeshComponent>>& KV : T->PartMeshes())
		{
			const UStaticMeshComponent* C = KV.Value.Get();
			if (!C || !ADITruck::PartShown(C) || C->bHiddenInGame) continue;
			const FBox Box = C->Bounds.GetBox();
			if (!Box.IsInside(Eye) && !FMath::LineBoxIntersection(Box, Eye, Eye + Dir * Nearest, Dir * Nearest)) continue;
			// A new view may intersect several large GLBs. Queue their reads
			// together rather than blocking HUD drawing on disk and mesh decoding.
			if (!DIPartShapes::Ready(T->Kind, KV.Key, C->GetStaticMesh()))
			{
				bWaitingForShape = true;
				continue;
			}
			const FDIPartShape* S = DIPartShapes::ShapeOf(T->Kind, KV.Key, C->GetStaticMesh());
			double D = 0.0;
			if (!S || !DIPartShapes::Trace(*S, C, Eye, Dir, Nearest, D) || D >= Nearest) continue;
			Nearest = D;
			Seen = T;
			Part = KV.Key;
		}
	}
	if (bWaitingForShape || !Seen) return;
	GLastSeen = Seen;
	// A fixing pointed at with the torque wrench or screwdriver is named over its ring
	// (Workshop/DIWorkshopHands::DrawBoltLights): not again down here.
	if (const UDIWorkshopHands* Hands = Me->FindComponentByClass<UDIWorkshopHands>())
	{
		if (Hands->AimedBolt() >= 0) return;
		// The part the hands are at is the one named (her body's box can stand a little proud of a lamp's
		// glass: the person, 0.11.0, saw the truck described over its headlamp's line).
		if (const UDITeardownComponent* AT = Hands->AimedTruck())
			if (!Hands->AimedPart().IsNone() && AT->GetOwner())
			{
				Seen = AT->GetOwner();
				Part = Hands->AimedPart();
				GLastSeen = Seen;
			}
	}
	const FString Line = LineFor(Seen, Part);
	if (!Line.IsEmpty()) FDIPrompts::Describe(Line);
}
