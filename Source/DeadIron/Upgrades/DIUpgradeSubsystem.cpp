#include "Upgrades/DIUpgradeSubsystem.h"
#include "Loop/DIWindowSubsystem.h"
#include "Bench/DIAirCompressor.h"
#include "Components/WidgetComponent.h"
#include "Director/DIDirectorSubsystem.h"
#include "Widgets/Images/SImage.h"

#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Contracts/DIContractSubsystem.h"
#include "DeadIron.h"
#include "Lights/DILightProfiles.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Game/DICharacter.h"
#include "Game/DISaveGames.h"
#include "GameFramework/Pawn.h"
#include "Kit/DIKitComponent.h"
#include "Kit/DIKitItem.h"
#include "Look/DIFittings.h"
#include "Sim/Kit/Items.h"
#include "Map/DIEstate.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Shed/DIBoardPages.h"
#include "Shed/DIShedLights.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Sim/Front/FrontRules.h"
#include "Sim/Map/EstateGround.h"
#include "Sim/Vehicle/Ground.h"
#include "Sim/Vehicle/SimJson.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckSubsystem.h"
#include "Upgrades/DIRollerDoor.h"
#include "Upgrades/DIShedRadio.h"
#include "Upgrades/DIUpgradeHands.h"
#include "Upgrades/DIUpgradeState.h"
#include "Upgrades/DIUpgradeTest.h"
#include "Upgrades/SDIUpgradesPage.h"
#include "Weather/DIWeather.h"
#include "Workshop/DILoosePart.h"
#include "Workshop/DIWorkshopLook.h"

namespace
{
const TCHAR* PropTag = TEXT("DIUpgrade_");
const TCHAR* TapTag = TEXT("DIUpgradeTap_");
const TCHAR* NotTag = TEXT("DIUpgradeNot_");

FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return TCHAR_TO_UTF8(*In); }

// The prop's model id: SM_<id> -> <id>.
FString ModelOf(const AActor* A)
{
	TArray<UStaticMeshComponent*> Meshes;
	A->GetComponents<UStaticMeshComponent>(Meshes);
	for (const UStaticMeshComponent* M : Meshes)
		if (M && M->GetStaticMesh())
		{
			FString N = M->GetStaticMesh()->GetName();
			N.RemoveFromStart(TEXT("SM_"));
			return N;
		}
	return FString();
}
} // namespace

const FName UDIUpgradeSubsystem::YardSwitchTag(TEXT("DIYardSwitch"));

UDIUpgradeSubsystem* UDIUpgradeSubsystem::Get(const UObject* WorldContext)
{
	const UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	return W ? W->GetSubsystem<UDIUpgradeSubsystem>() : nullptr;
}

static DeadIronUpgrades::FCatalogue& UpgradeCatalogue()
{
	static DeadIronUpgrades::FCatalogue C;
	return C;
}

void UDIUpgradeSubsystem::UseEconomy(double Prices)
{
	Catalogue();
	UpgradeCatalogue().Reprice(Prices);
}

const DeadIronUpgrades::FCatalogue& UDIUpgradeSubsystem::Catalogue()
{
	DeadIronUpgrades::FCatalogue& C = UpgradeCatalogue();
	static bool bRead = false;
	if (!bRead)
	{
		bRead = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Upgrades/upgrades.json"));
		FString Text;
		std::string Err;
		if (!FFileHelper::LoadFileToString(Text, *Path)) { UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] upgrades: no %s"), *Path); }
		else if (!C.ReadText(U8(Text), &Err)) { UE_LOG(LogDeadIron, Error, TEXT("[DeadIron] upgrades: %s: %s"), *Path, *S(Err)); }
		else { UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: %d in the catalogue"), int32(C.All().size())); }
	}
	return C;
}

bool UDIUpgradeSubsystem::DoesSupportWorldType(const EWorldType::Type WorldType) const { return WorldType == EWorldType::Game || WorldType == EWorldType::PIE; }

TStatId UDIUpgradeSubsystem::GetStatId() const { RETURN_QUICK_DECLARE_CYCLE_STAT(UDIUpgradeSubsystem, STATGROUP_Tickables); }

bool UDIUpgradeSubsystem::IsHost() const
{
	const UWorld* W = GetWorld();
	return W && W->GetNetMode() != NM_Client;
}

void UDIUpgradeSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	// A new shed has its standard upgrades (the water butt's tap) from the start.
	Mine.GrantStandard(Catalogue());
	static bool bOnce = false;
	if (bOnce) return;
	bOnce = true;
	// The save: the owned ids, one a line.
	UDISaveGames::RegisterSection(TEXT("upgrades"),
		[](UWorld* W, TArray<uint8>& Bytes) {
			if (UDIUpgradeSubsystem* Sub = Get(W))
			{
				const FTCHARToUTF8 T(*Sub->SaveText());
				Bytes.Append(reinterpret_cast<const uint8*>(T.Get()), T.Length());
			}
		},
		[](UWorld* W, const TArray<uint8>& Bytes) {
			if (UDIUpgradeSubsystem* Sub = Get(W))
			{
				const FUTF8ToTCHAR T(reinterpret_cast<const ANSICHAR*>(Bytes.GetData()), Bytes.Num());
				Sub->HostLoad(FString(T.Length(), T.Get()));
			}
		});
}

void UDIUpgradeSubsystem::OnWorldBeginPlay(UWorld& InWorld)
{
	Super::OnWorldBeginPlay(InWorld);
	// The noticeboard's Upgrades page (vehicles 10, contracts 20, recce 25, upgrades 30), on every machine.
	FDIBoardPage Page;
	Page.Id = TEXT("upgrades");
	Page.Title = NSLOCTEXT("DeadIron", "UpgradesPage", "Upgrades");
	Page.Order = 30;
	Page.Make = [](UDINoticeboardHands* Hands) -> TSharedRef<SWidget> { return SNew(SDIUpgradesPage).Hands(Hands); };
	DIBoardPages::Register(Page);
	FindProps();
	if (IsHost() && !ADIUpgradeState::Find(&InWorld))
	{
		FActorSpawnParameters P;
		P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		InWorld.SpawnActor<ADIUpgradeState>(ADIUpgradeState::StaticClass(), FTransform::Identity, P);
		Push();
	}
	// The fourth wall's two roller doors, at their marker (they adopt themselves into fourth_wall's props).
	if (IsHost()) ADIRollerDoor::HostStandAll(InWorld);
	Apply();
	ADIUpgradeTest::StartIfAsked(&InWorld);
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: %d props of %d upgrades in this level"), PropCount(), Props.Num());
}

void UDIUpgradeSubsystem::Deinitialize()
{
	Lights.Reset();
	Clocks.Reset();
	Super::Deinitialize();
}

void UDIUpgradeSubsystem::FindProps()
{
	UWorld* W = GetWorld();
	if (!W) return;
	PropsLookedAt = W->GetTimeSeconds();
	++Looks;
	Props.Reset();
	NotProps.Reset();
	TapSpots.Reset();
	for (TActorIterator<AActor> It(W); It; ++It)
		for (const FName& T : It->Tags)
		{
			const FString Tag = T.ToString();
			if (Tag.StartsWith(TapTag)) TapSpots.Add(Tag.RightChop(FCString::Strlen(TapTag)), *It);
			else if (Tag.StartsWith(PropTag)) Props.FindOrAdd(Tag.RightChop(FCString::Strlen(PropTag))).Add(*It);
			else if (Tag.StartsWith(NotTag)) NotProps.FindOrAdd(Tag.RightChop(FCString::Strlen(NotTag))).Add(*It);
		}
}

void UDIUpgradeSubsystem::Adopt(AActor* A, const FString& Id)
{
	if (!A || Id.IsEmpty()) return;
	const FName Tag(*(FString(PropTag) + Id));
	if (!A->Tags.Contains(Tag)) A->Tags.Add(Tag);
	Props.FindOrAdd(Id).AddUnique(A);
	const bool bShow = Owns(Id);
	A->SetActorHiddenInGame(!bShow);
	// (A thing that falls under physics keeps its collision, or it would fall through the floor.)
	const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(A->GetRootComponent());
	A->SetActorEnableCollision(bShow || (Root && Root->IsSimulatingPhysics()));
}

TArray<AActor*> UDIUpgradeSubsystem::NotPropsOf(const FString& Id)
{
	TArray<AActor*> Out;
	if (const TArray<TWeakObjectPtr<AActor>>* L = NotProps.Find(Id))
		for (const TWeakObjectPtr<AActor>& A : *L)
			if (A.IsValid()) Out.Add(A.Get());
	return Out;
}

TArray<AActor*> UDIUpgradeSubsystem::PropsOf(const FString& Id)
{
	TArray<AActor*> Out;
	if (const TArray<TWeakObjectPtr<AActor>>* L = Props.Find(Id))
		for (const TWeakObjectPtr<AActor>& A : *L)
			if (A.IsValid()) Out.Add(A.Get());
	return Out;
}

int32 UDIUpgradeSubsystem::PropCount()
{
	int32 N = 0;
	for (const auto& KV : Props) N += KV.Value.Num();
	return N;
}

int32 UDIUpgradeSubsystem::Purse() const
{
	const UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	return C ? C->Purse() : 0;
}

DeadIronUpgrades::EWhy UDIUpgradeSubsystem::CanBuy(const FString& Id, FString* Say) const
{
	std::string Why;
	const DeadIronUpgrades::EWhy W = Mine.CanBuy(Catalogue(), U8(Id), Purse(), &Why);
	if (Say) *Say = S(Why);
	return W;
}

void UDIUpgradeSubsystem::Push()
{
	TArray<FString> Ids;
	for (const std::string& Id : Mine.Ids()) Ids.Add(S(Id));
	if (ADIUpgradeState* St = ADIUpgradeState::Find(this)) St->HostSet(Ids);
	Apply();
}

void UDIUpgradeSubsystem::FromHost(const TArray<FString>& Ids)
{
	if (IsHost()) return;
	Mine.Clear();
	for (const FString& Id : Ids) Mine.Add(Catalogue(), U8(Id));
	Apply();
}

bool UDIUpgradeSubsystem::HostBuy(const FString& Id, APawn* By, FString& Say)
{
	if (!IsHost()) return false;
	const DeadIronUpgrades::FUpgrade* U = Catalogue().Find(U8(Id));
	if (CanBuy(Id, &Say) != DeadIronUpgrades::EWhy::Ok) return false;
	UDIContractSubsystem* C = UDIContractSubsystem::Get(this);
	FString Why;
	if (!C || !C->HostCharge(FString::Printf(TEXT("Shed: %s"), *S(U->Name)), U->Price, &Why))
	{
		Say = Why.IsEmpty() ? TEXT("The team's money isn't here.") : Why;
		return false;
	}
	Mine.Add(Catalogue(), U8(Id));
	Push();
	Say = FString::Printf(TEXT("Bought: the %s, %s. It's in the shed."), *S(U->Name), *S(DeadIronUpgrades::Money(U->Price)));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: %s bought the %s for %d"), By ? *By->GetName() : TEXT("someone"), *Id, U->Price);
	return true;
}

bool UDIUpgradeSubsystem::HostGrant(const FString& Id, FString& Say)
{
	if (!IsHost()) return false;
	const DeadIronUpgrades::FUpgrade* U = Catalogue().Find(U8(Id));
	if (!U) { Say = TEXT("There's no such upgrade."); return false; }
	if (!Mine.Add(Catalogue(), U8(Id))) { Say = FString::Printf(TEXT("The shed has the %s already."), *S(U->Name)); return false; }
	Push();
	Say = FString::Printf(TEXT("The %s is in the shed."), *S(U->Name));
	return true;
}

FString UDIUpgradeSubsystem::SaveText() const { return S(Mine.Save()); }

void UDIUpgradeSubsystem::HostLoad(const FString& Text)
{
	if (!IsHost()) return;
	const int32 N = Mine.Load(Catalogue(), U8(Text));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: %d from the saved game"), N);
	Push();
}

void UDIUpgradeSubsystem::Apply()
{
	++Changes;
	// Every prop: shown with its collision when owned, hidden without when not.
	for (auto& KV : Props)
	{
		const bool bShow = Owns(KV.Key);
		const DeadIronUpgrades::FUpgrade* U = Catalogue().Find(U8(KV.Key));
		for (const TWeakObjectPtr<AActor>& W : KV.Value)
		{
			AActor* A = W.Get();
			if (!A) continue;
			A->SetActorHiddenInGame(!bShow);
			const UPrimitiveComponent* Root = Cast<UPrimitiveComponent>(A->GetRootComponent());
			A->SetActorEnableCollision(bShow || (Root && Root->IsSimulatingPhysics()));
			if (bShow && U && U->bHasLight) LightUp(KV.Key, A, *U);
			if (bShow && U && U->Use == "clock") MakeClockHands(A);
			if (bShow && KV.Key == TEXT("wall_map")) MapsWanted.AddUnique(A);
			if (bShow && U && U->Use == "radio" && ModelOf(A) == TEXT("shed_radio")) ADIShedRadio::MakeOn(A);
		}
	}
	// What stands in an upgrade's place until it is bought (the pit's cover plates, the boards over the
	// rooms' doorways): shown with its collision when not owned, gone once it is.
	for (auto& KV : NotProps)
	{
		const bool bShow = !Owns(KV.Key);
		for (const TWeakObjectPtr<AActor>& W : KV.Value)
			if (AActor* A = W.Get())
			{
				A->SetActorHiddenInGame(!bShow);
				A->SetActorEnableCollision(bShow);
			}
	}
	ShowLights();
	if (IsHost()) MakeTaps();
	OnChanged.Broadcast();
}

void UDIUpgradeSubsystem::FirmGround()
{
	// A hardstanding ("firm" in the catalogue), once bought: the estate's ground has no softness under its
	// slab, on every machine (the trucks' sim on the host, the ruts' look everywhere).
	ADIEstate* Estate = ADIEstate::Find(this);
	DeadIronSim::FEstateGround* G = Estate ? Estate->MutableGround() : nullptr;
	if (!G || (G == FirmOn && FirmAt == Changes)) return;
	FirmOn = G;
	FirmAt = Changes;
	std::vector<std::array<double, 4>> Firm;
	for (const DeadIronUpgrades::FUpgrade& U : Catalogue().All())
	{
		if (!U.bFirm || !Owns(S(U.Id))) continue;
		for (AActor* A : PropsOf(S(U.Id)))
		{
			const FBox B = A->GetComponentsBoundingBox(true);
			if (B.IsValid) Firm.push_back({B.Min.X / 100.0, B.Min.Y / 100.0, B.Max.X / 100.0, B.Max.Y / 100.0});
		}
	}
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: %d firm patch%s on the estate's ground"), int32(Firm.size()), Firm.size() == 1 ? TEXT("") : TEXT("es"));
	// The ruts already pressed where it's laid go (the person, 2026-12-03: "nothing happened when I upgraded
	// hardstanding": 0.11.0's slab, 6 mm proud, was drawn over by the yard's ruts): the host levels the dig
	// back to the survey under it, a 1.5 m patch every 2 m, and the levelling goes to everyone with the dig.
	if (IsHost())
		if (UDITruckSubsystem* Trucks = UDITruckSubsystem::Get(this))
			if (DeadIronSim::IDig* Dig = Trucks->GetDig())
			{
				int32 Levelled = 0;
				for (const std::array<double, 4>& F : Firm)
					for (double X = F[0] + 0.5; X <= F[2] - 0.5 + 1e-6; X += 2.0)
						for (double Z = F[1] + 0.5; Z <= F[3] - 0.5 + 1e-6; Z += 2.0)
							Levelled += Dig->Level(X, Z, 1.5) ? 1 : 0;
				UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: ruts levelled under the hardstanding at %d spots"), Levelled);
			}
	G->SetFirm(MoveTemp(Firm));
}

void UDIUpgradeSubsystem::LightUp(const FString& Id, AActor* A, const DeadIronUpgrades::FUpgrade& U)
{
	const DeadIronUpgrades::FLight& D = U.Light;
	if (ModelOf(A) != S(D.On)) return;
	for (const FLit& L : Lights)
		if (L.Light.IsValid() && L.Light->GetOwner() == A) return;
	FVector Mid, Half;
	A->GetActorBounds(true, Mid, Half);
	// Its front: the way its body stands out from where it's hung (a floodlight's lamp from its bracket),
	// level; its own forward if it's centred.
	FVector Front = Mid - A->GetActorLocation();
	Front.Z = 0.0;
	Front = Front.Size() > 2.0 ? Front.GetSafeNormal() : A->GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Front);
	const FVector At = Mid + Right * D.Offset[0] + Front * D.Offset[1] + FVector::UpVector * D.Offset[2];
	ULightComponent* L = nullptr;
	if (D.Cone >= 180.0)
	{
		UPointLightComponent* P = NewObject<UPointLightComponent>(A);
		P->SetAttenuationRadius(900.f);
		L = P;
	}
	else
	{
		USpotLightComponent* P = NewObject<USpotLightComponent>(A);
		P->SetOuterConeAngle(float(D.Cone) * 0.5f);
		P->SetInnerConeAngle(float(D.Cone) * 0.3f);
		P->SetAttenuationRadius(D.Lumens > 6000 ? 3500.f : 1400.f);
		L = P;
	}
	L->SetMobility(EComponentMobility::Movable);
	L->SetupAttachment(A->GetRootComponent());
	L->RegisterComponent();
	A->AddInstanceComponent(L);
	L->SetWorldLocation(At);
	FRotator R = Front.Rotation();
	R.Pitch = float(D.Pitch);
	L->SetWorldRotation(R);
	// (Q2) A real fitting where its model is one (Data/Lights/photometry.json byModel: the fluorescent battens,
	// the yard's area floods): its IES profile in candela for its lumens, its colour temperature and size, its
	// shadow (ray traced by MegaLights) and its light in the fog. Anything else (a stove's fire) in plain lumens.
	const FName Fixture = DILightProfiles::ForModel(UTF8_TO_TCHAR(D.On.c_str()));
	ULocalLightComponent* LL = Cast<ULocalLightComponent>(L);
	if (LL && !Fixture.IsNone())
	{
		LL->SetWorldRotation(LL->GetComponentQuat() * DILightProfiles::Turn(Fixture));
		DILightProfiles::Apply(LL, Fixture, D.Lumens, true);
	}
	else
	{
		if (LL)
		{
			LL->SetIntensityUnits(ELightUnits::Lumens);
			LL->SetIntensity(float(D.Lumens));
		}
		L->SetLightColor(FLinearColor(float(D.Colour[0]), float(D.Colour[1]), float(D.Colour[2])));
		L->SetCastShadows(true);
	}
	Lights.Add({L, Id, D.bSwitched, D.bFlicker, float(D.Lumens)});
	Lights.Last().bYard = D.Switch == "yard";
}

void UDIUpgradeSubsystem::ShowLights()
{
	for (FLit& L : Lights)
	{
		ULightComponent* C = L.Light.Get();
		if (!C || !C->GetOwner()) continue;
		const bool bOn = Owns(L.Upgrade) && (L.bYard ? bYardOn : (!L.bSwitched || bSwitchOn));
		C->SetVisibility(bOn);
		// Its tubes or its face glow while it is lit (the slot the shed's own pendants' bulbs use): 0.11.0's
		// tubes hung there dark ("turn them on", the person, 2026-12-03).
		TArray<UStaticMeshComponent*> Meshes;
		C->GetOwner()->GetComponents<UStaticMeshComponent>(Meshes);
		for (UStaticMeshComponent* M : Meshes)
		{
			const int32 Slot = M->GetMaterialIndex(ADIShedLights::LensSlot);
			if (Slot == INDEX_NONE) continue;
			if (UMaterialInstanceDynamic* Mid = M->CreateDynamicMaterialInstance(Slot))
				Mid->SetScalarParameterValue(TEXT("Glow"), bOn ? ADIShedLights::LensNitsFor(ModelOf(C->GetOwner())) : ADIShedLights::LensGlowOff);
		}
	}
}

AActor* UDIUpgradeSubsystem::YardSwitch()
{
	for (const DeadIronUpgrades::FUpgrade& U : Catalogue().All())
	{
		if (!U.bHasLight || U.Light.Switch != "yard" || !Owns(S(U.Id))) continue;
		for (AActor* A : PropsOf(S(U.Id)))
			if (A->ActorHasTag(YardSwitchTag)) return A;
	}
	return nullptr;
}

void UDIUpgradeSubsystem::HostFlipYardLights()
{
	if (!IsHost()) return;
	if (ADIUpgradeState* St = ADIUpgradeState::Find(this))
	{
		St->HostSetYardLights(!St->YardLightsOn());
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: the yard floodlights %s"), St->YardLightsOn() ? TEXT("on") : TEXT("off"));
	}
}

FString UDIUpgradeSubsystem::ClockText() const
{
	const ADIWeather* Wx = ADIWeather::Get(this);
	if (!Wx) return TEXT("--:--");
	const DeadIronSim::FEstateCalendar& Cal = DeadIronSim::EstateCalendar();
	const DeadIronSim::FEstateClock Now = Wx->GetClock();
	return S(DeadIronFront::DateText(Now.Year(Cal), Now.DayOfYear(Cal))) + TEXT(", ") + S(DeadIronFront::ClockText(Wx->ClockHour()));
}

void UDIUpgradeSubsystem::MakeClockHands(AActor* A)
{
	for (const FClockHands& H : Clocks)
		if (H.On.Get() == A) return;
	if (!A || !A->GetRootComponent()) return;
	// The modelled hands (Tools/fittings: blackened pressed steel, each pivoted on its arbor). If they aren't
	// imported DIFittings::Mesh says so once and the clock simply shows no hands.
	UStaticMesh* HourM = DIFittings::Mesh(TEXT("ClockHourHand"));
	UStaticMesh* MinuteM = DIFittings::Mesh(TEXT("ClockMinuteHand"));
	if (!HourM || !MinuteM) return;
	FClockHands H;
	H.On = A;
	// Its dial: the middle of its case, and the way it stands out from the wall it hangs on (its origin is
	// on the wall, at the foot of its back).
	FVector Half;
	A->GetActorBounds(true, H.Mid, Half);
	FVector Out = H.Mid - A->GetActorLocation();
	Out.Z = 0.0;
	H.Out = Out.Size() > 0.5 ? Out.GetSafeNormal() : A->GetActorForwardVector().GetSafeNormal2D();
	H.Mid += H.Out * (FMath::Abs(Half.X * H.Out.X) + FMath::Abs(Half.Y * H.Out.Y) + 0.3);
	auto Hand = [&](const TCHAR* Name, UStaticMesh* Mesh) {
		UStaticMeshComponent* M = NewObject<UStaticMeshComponent>(A, Name);
		M->SetStaticMesh(Mesh);
		M->SetMobility(EComponentMobility::Movable);
		M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		M->SetCastShadow(false);
		M->SetupAttachment(A->GetRootComponent());
		M->RegisterComponent();
		A->AddInstanceComponent(M);
		return M;
	};
	H.Hour = Hand(TEXT("ClockHourHand"), HourM);
	H.Minute = Hand(TEXT("ClockMinuteHand"), MinuteM);
	Clocks.Add(H);
	HandsTurnedAt = -10.0;
}

void UDIUpgradeSubsystem::MakeMapFaces()
{
	const UDIDirectorSubsystem* D = UDIDirectorSubsystem::Get(this);
	UTexture2D* Sheet = D ? D->SheetTexture() : nullptr;
	for (int32 i = MapsWanted.Num() - 1; Sheet && i >= 0; --i)
	{
		AActor* A = MapsWanted[i].Get();
		MapsWanted.RemoveAt(i);
		if (!A || !A->GetRootComponent() || MapFaces.ContainsByPredicate([A](const FMapFace& F) { return F.On.Get() == A; })) continue;
		// The sheet in its frame: square, the frame's width less its two sides (Tools/upgrades/
		// make_upgrade_models.py wall_map), 13 mm out from the wall, facing the way the frame stands out.
		FVector Mid, Half;
		A->GetActorBounds(true, Mid, Half);
		FVector Out = Mid - A->GetActorLocation();
		Out.Z = 0.0;
		Out = Out.Size() > 0.5 ? Out.GetSafeNormal() : A->GetActorForwardVector().GetSafeNormal2D();
		const FVector Across = FVector::CrossProduct(FVector::UpVector, Out).GetSafeNormal();
		const double Wide = 2.0 * FMath::Abs(Half | Across) - 2.0 * MapFrameCm;
		const double Tall = 2.0 * Half.Z - 2.0 * MapFrameCm;
		const double Side = FMath::Min(Wide, Tall);
		if (Side < 10.0) continue;
		const FVector At = Mid - Out * ((Mid - A->GetActorLocation()) | Out) + Out * MapSheetOutCm;
		FMapFace F;
		F.On = A;
		F.Brush = MakeShared<FSlateBrush>();
		F.Brush->SetResourceObject(Sheet);
		F.Brush->ImageSize = FVector2D(MapPixels, MapPixels);
		UWidgetComponent* W = NewObject<UWidgetComponent>(A, TEXT("WallMapFace"));
		W->SetWidgetSpace(EWidgetSpace::World);
		W->SetDrawSize(FVector2D(MapPixels, MapPixels));
		W->SetPivot(FVector2D(0.5, 0.5));
		W->SetManuallyRedraw(true);
		W->SetTwoSided(false);
		W->SetBlendMode(EWidgetBlendMode::Opaque);
		W->SetCastShadow(false);
		W->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		W->SetMobility(EComponentMobility::Movable);
		W->SetupAttachment(A->GetRootComponent());
		W->RegisterComponent();
		A->AddInstanceComponent(W);
		W->SetSlateWidget(SNew(SImage).Image(F.Brush.Get()));
		// (A widget faces along its X: out of the wall.)
		W->SetWorldLocationAndRotation(At, FRotationMatrix::MakeFromXZ(Out, FVector::UpVector).Rotator());
		W->SetWorldScale3D(FVector(1.0, Side / MapPixels, Side / MapPixels));
		W->RequestRedraw();
		F.Face = W;
		MapFaces.Add(F);
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: the wall map shows the map's printed sheet, %.0f cm square"), Side);
	}
	// (A widget glows rather than takes the shed's light: as bright as paper would be lit, by the day and by
	// the shed's lamps, as the fault-finding board is.)
	const ADIWeather* Wx = ADIWeather::Get(this);
	const ADIShedLights* Sw = ADIShedLights::Find(this);
	const float Want = 0.6f + 8.f * (Wx ? Wx->GetDayLight() : 1.f) + ((!Sw || Sw->IsOn()) ? 4.f : 0.f);
	for (int32 i = MapFaces.Num() - 1; i >= 0; --i)
	{
		FMapFace& F = MapFaces[i];
		UWidgetComponent* W = F.Face.Get();
		if (!F.On.IsValid() || !W)
		{
			MapFaces.RemoveAt(i);
			continue;
		}
		W->SetVisibility(!F.On->IsHidden());
		if (FMath::Abs(Want - F.Glow) > 0.05f * FMath::Max(F.Glow, 0.1f))
		{
			F.Glow = Want;
			W->SetTintColorAndOpacity(FLinearColor(Want, Want, Want, 1.f));
		}
	}
}

void UDIUpgradeSubsystem::TurnClockHands()
{
	const ADIWeather* Wx = ADIWeather::Get(this);
	const double Hours = Wx ? Wx->ClockHour() : 10.0;
	for (int32 i = Clocks.Num() - 1; i >= 0; --i)
	{
		const FClockHands& H = Clocks[i];
		if (!H.On.IsValid())
		{
			Clocks.RemoveAt(i);
			continue;
		}
		// Seen from in front: 12 is up, 3 to the viewer's right (the viewer looks along -Out).
		const FVector Right = FVector::CrossProduct(FVector::UpVector, -H.Out);
		auto Turn = [&](UStaticMeshComponent* M, double Turns, double OutCm) {
			if (!M) return;
			const double A = Turns * 2.0 * PI;
			const FVector Dir = FVector::UpVector * FMath::Cos(A) + Right * FMath::Sin(A);
			// (Each hand is modelled at size, its frame on the arbor: x out of the dial, z along the hand to its
			// tip, 10 cm for the hour and 16 cm for the minute, as the old 12 and 18 cm bars pivoted 2 cm in.)
			M->SetWorldTransform(DIFittings::Put(M->GetStaticMesh(), FTransform(FRotationMatrix::MakeFromXZ(H.Out, Dir).Rotator(), H.Mid + H.Out * OutCm)));
		};
		Turn(H.Hour.Get(), FMath::Fmod(Hours, 12.0) / 12.0, 0.3);
		Turn(H.Minute.Get(), FMath::Frac(Hours), 0.8);
	}
}

void UDIUpgradeSubsystem::MakeTaps()
{
	TArray<FTap> Old = MoveTemp(TapList);
	TapList.Reset();
	const auto All = Mine.Taps(Catalogue());
	// Where each is laid: its own upgrade's spot, or the store shed's when that takes its kind.
	auto PlaceOf = [this](const std::pair<std::string, std::string>& P) { return S(Mine.TapPlace(Catalogue(), P.first, P.second)); };
	for (const auto& P : All)
	{
		const FString Id = S(P.second), Place = PlaceOf(P);
		const DeadIronUpgrades::FUpgrade* U = Catalogue().Find(P.second);
		int32 Nth = 0;
		for (const FTap& T : TapList) Nth += TapSpots.Contains(Place) && PlaceOf({U8(T.Kind.ToString()), U8(T.Upgrade)}) == Place ? 1 : 0;
		FTap T;
		T.Upgrade = Id;
		T.Kind = FName(S(P.first));
		if (const TWeakObjectPtr<AActor>* Spot = TapSpots.Find(Place); Spot && Spot->IsValid())
		{
			// A spot: things laid along its +y, 60 cm apart, centred.
			const AActor* A = Spot->Get();
			int32 Count = 0;
			for (const auto& Q : All) Count += PlaceOf(Q) == Place ? 1 : 0;
			T.Rot = FRotator(0.f, A->GetActorRotation().Yaw, 0.f);
			T.At = A->GetActorLocation() + T.Rot.RotateVector(FVector(0.f, 1.f, 0.f)) * ((Nth - (Count - 1) * 0.5f) * 60.f) + FVector(0, 0, 40);
		}
		else
		{
			TArray<AActor*> L = PropsOf(Id);
			if (L.Num() == 0) continue;
			if (U && U->bTapBeside)
			{
				// On the ground beside it (the person, 2026-12-03: the diesel can "hovering in air").
				T.Beside = L[0];
				T.At = BesideOf(L[0]);
				T.Rot = FRotator(0.f, L[0]->GetActorRotation().Yaw, 0.f);
			}
			else
			{
				// No spot: on top of its first prop.
				FVector Mid, Half;
				L[0]->GetActorBounds(true, Mid, Half);
				T.At = Mid + FVector(0, 0, Half.Z + 25.0);
				T.Drop = 25.f;
				T.Rot = FRotator(0.f, L[0]->GetActorRotation().Yaw, 0.f);
			}
		}
		for (const FTap& O : Old)
			if (O.Upgrade == T.Upgrade && O.Kind == T.Kind) T.Missing = O.Missing;
		TapList.Add(T);
	}
}

FVector UDIUpgradeSubsystem::BesideOf(const AActor* A)
{
	FVector Mid, Half;
	A->GetActorBounds(true, Mid, Half);
	// Its right, seen from in front (its forward), 30 cm clear of its side; At is 40 cm over the ground under it.
	const FVector Fwd = A->GetActorForwardVector().GetSafeNormal2D();
	const FVector Right = FVector::CrossProduct(FVector::UpVector, Fwd).GetSafeNormal();
	const double Reach = FMath::Abs(Half.X * Right.X) + FMath::Abs(Half.Y * Right.Y);
	FVector At = Mid + Right * (Reach + 30.0);
	At.Z = Mid.Z - Half.Z;   // the floor it stands on
	if (const UWorld* W = A->GetWorld())
	{
		FHitResult Hit;
		FCollisionQueryParams Q(TEXT("UpgradeBeside"), false, A);
		if (W->LineTraceSingleByChannel(Hit, At + FVector(0, 0, 150), At - FVector(0, 0, 200), ECC_Visibility, Q)) At.Z = Hit.ImpactPoint.Z;
	}
	return At + FVector(0, 0, 40);
}

const FName UDIUpgradeSubsystem::TestPanelTag(TEXT("DITestPanel"));

void UDIUpgradeSubsystem::TickTestPanel()
{
	// Every second, on the host, while the test plate shed is the team's: a rusty scrap wing on its bench to
	// try the blaster, the primer and the paint on (they work anywhere in the shed and its yard), and another
	// once it has gone (taken away and sold, or welded on).
	UWorld* W = GetWorld();
	const TWeakObjectPtr<AActor>* Spot = TapSpots.Find(TEXT("test_shed"));
	if (!W || !Owns(TEXT("test_shed")) || !Spot || !Spot->IsValid()) return;
	for (TActorIterator<ADILoosePart> It(W); It; ++It)
		if (It->ActorHasTag(TestPanelTag)) return;
	UStaticMesh* Mesh = ADITruck::PartMeshOf(TEXT("Ranger"), TEXT("rearWingL"));
	if (!Mesh) return;
	const AActor* A = Spot->Get();
	// Beside the plate, 45 cm along the bench, dropped from a little over it.
	const FRotator Yaw(0.f, A->GetActorRotation().Yaw, 0.f);
	const FVector At = A->GetActorLocation() + Yaw.RotateVector(FVector(0.f, -45.f, 0.f)) + FVector(0, 0, 25);
	FActorSpawnParameters P;
	P.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ADILoosePart* L = W->SpawnActor<ADILoosePart>(ADILoosePart::StaticClass(), FTransform(Yaw, At), P);
	if (!L) return;
	L->Tags.Add(TestPanelTag);
	L->HostInit(FName(TEXT("ranger")), FName(TEXT("rearWingL")), Mesh, 12.f, DIWorkshopLook::Starting(FName(TEXT("rearWingL")), 1.f));
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: a scrap wing laid on the test plate shed's bench"));
}

void UDIUpgradeSubsystem::TickTaps(float Dt)
{
	TapClock += Dt;
	if (TapClock < 1.0) return;
	const double Step = TapClock;
	TapClock = 0.0;
	UWorld* W = GetWorld();
	TickTestPanel();
	for (FTap& T : TapList)
	{
		if (T.Beside.IsValid()) T.At = BesideOf(T.Beside.Get());
		// One of each is the upgrade's (the person, 2026-12-03: "When you click on an object to move it about the game
		// creates a new booster pack", "Tree straps randomly spawn in": 0.11.0 laid another whenever the first was more
		// than 1.5 m from its spot). Another is laid only when there is none of its kind left anywhere: lying, in
		// someone's hands or pack, fitted or riding on a truck. A can brought back to its spot is filled again there.
		bool bThere = false;
		for (TActorIterator<ADIKitItem> It(W); It; ++It)
		{
			if (It->Kind() != T.Kind) continue;
			bThere = true;
			const DeadIronKit::ItemKind* Info = It->Info();
			if (Info && Info->Capacity > 0 && !It->Holder() && !It->FittedTo() && It->Amount() < float(Info->Capacity) - 0.01f
				&& FVector::Dist(It->GetActorLocation(), T.At) < 150.0)
				It->HostSetAmount(float(Info->Capacity));
		}
		for (TActorIterator<ADICharacter> It(W); It && !bThere; ++It)
			if (const UDIKitComponent* Kit = UDIKitComponent::Of(*It)) bThere = Kit->HasPackedOrCarried(T.Kind);
		// (One of its kind about already counts as this spot's first: 0.13.0's fuel tank laid a second jerry the moment
		// the jerry already in the shed was used up, not 5 s after.)
		if (bThere) { T.Missing = 0.0; T.bPlaced = true; continue; }
		// The first time at once; after that, 5 s after it was taken away.
		T.Missing += Step;
		if (T.bPlaced && T.Missing < 5.0) continue;
		if (ADIKitItem* Laid = ADIKitItem::SpawnKind(W, T.Kind, FTransform(T.Rot, T.At)))
		{
			// Stood on its spot, at rest (the person, 2026-12-03: the booster pack and new batteries weren't on their
			// spots: let fall from 40 cm they rolled off).
			Laid->HostStandAt(T.At - FVector(0.0, 0.0, T.Drop), float(T.Rot.Yaw));
			T.bPlaced = true;
			T.Missing = 0.0;
			UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: laid a %s to hand (%s)"), *T.Kind.ToString(), *T.Upgrade);
		}
	}
}

float UDIUpgradeSubsystem::Boost(const UObject* WorldContext, const FString& What, const FVector& At)
{
	UDIUpgradeSubsystem* Sub = Get(WorldContext);
	if (!Sub) return 1.f;
	// The best owned upgrade boosting it whose props are within its reach (not just the best one owned:
	// 0.11.0's impact wrench, on the east wall, took the tool board's x2 away from the bench in the west).
	for (const DeadIronUpgrades::FOwned::FBoost& B : Sub->Mine.Boosts(Catalogue(), U8(What)))
	{
		// (An air tool works only with air in the compressor's tank, the impact wrench only with its hose in a
		// coupler: Bench/DIAirCompressor. 3 Dec 2026: "needs to be plugged in".)
		if (B.bAir && !ADIAirCompressor::AirFor(WorldContext, S(B.By))) continue;
		for (AActor* A : Sub->PropsOf(S(B.By)))
			if (FVector::Dist(A->GetActorLocation(), At) <= B.Reach) return float(B.X);
	}
	return 1.f;
}

bool UDIUpgradeSubsystem::HostUse(const FString& Id, APawn* By, FString& Say)
{
	// ("<id>:<what>": the wall clock's "day".)
	FString Base = Id, Arg;
	Id.Split(TEXT(":"), &Base, &Arg);
	const DeadIronUpgrades::FUpgrade* U = Catalogue().Find(U8(Base));
	if (!IsHost() || !U || !Owns(Base) || !By) return false;
	TArray<AActor*> L = PropsOf(Base);
	bool bNear = false;
	for (AActor* A : L) bNear = bNear || FVector::Dist(A->GetActorLocation(), By->GetActorLocation()) < 600.0;
	if (!bNear) return false;
	ADIWeather* Wx = ADIWeather::Get(this);
	if (U->Use == "radio")
	{
		// The workshop radio (Upgrades/DIShedRadio): Id alone switches it on or off (on, it reads the forecast
		// first), "<id>:next" tunes to the next station. Everyone hears the same (ADIUpgradeState).
		ADIUpgradeState* St = ADIUpgradeState::Find(this);
		const int32 N = DIShedRadio::Stations().Num();
		if (!St || N == 0) return false;
		if (Arg == TEXT("next"))
		{
			if (!St->RadioOn())
			{
				Say = TEXT("The radio's off: left click to switch it on.");
				return false;
			}
			const int32 Next = (St->RadioStation() + 1) % N;
			St->HostSetRadio(true, Next);
			Say = FString::Printf(TEXT("The radio: %s (%s)."), *DIShedRadio::Stations()[Next].Name, *DIShedRadio::Stations()[Next].Genre);
			return true;
		}
		const bool bOn = !St->RadioOn();
		St->HostSetRadio(bOn, St->RadioStation());
		if (bOn)
		{
			const DIShedRadio::FStation& At = DIShedRadio::Stations()[FMath::Clamp(St->RadioStation(), 0, N - 1)];
			Say = FString::Printf(TEXT("The radio: %s. %s"), *At.Name, Wx ? *Wx->ForecastText() : TEXT("No forecast today."));
			// (And the wrecks' weather windows: Docs/Loop.md "Weather windows".)
			if (const UDIWindowSubsystem* Win = UDIWindowSubsystem::Get(this))
			{
				const FString Wrecks = Win->RadioWords();
				if (!Wrecks.IsEmpty()) Say += TEXT(" ") + Wrecks;
			}
		}
		else Say = TEXT("The radio's off.");
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: the radio %s by %s"), bOn ? TEXT("on") : TEXT("off"), *By->GetName());
		return true;
	}
	if (U->Use == "clock")
	{
		// The wall clock (the person, 2026-12-03: "a wall mounted clock which any player can interact with to
		// change the date time"): on to the next whole hour (the weather runs on through it), or on a day at
		// the same hour (the weather as it is: only the calendar moves).
		if (!Wx)
		{
			Say = TEXT("The clock has stopped: there's no time here.");
			return false;
		}
		const double Was = Wx->ClockHour();
		if (Arg == TEXT("day"))
		{
			const DeadIronSim::FEstateCalendar& Cal = DeadIronSim::EstateCalendar();
			int32 Year = Wx->GetClock().Year(Cal), Day = Wx->GetClock().DayOfYear(Cal) + 1;
			if (Day > (DeadIronFront::IsLeap(Year) ? 366 : 365))
			{
				Day = 1;
				++Year;
			}
			Wx->SetDateTime(Year, Day, Was);
		}
		else Wx->SetClockHour(FMath::Fmod(FMath::FloorToDouble(Was + 1e-6) + 1.0, 24.0));
		HandsTurnedAt = -10.0;
		Say = TEXT("The clock goes on: ") + ClockText() + TEXT(".");
		UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: the wall clock put on %s from %.2f: %s"), Arg == TEXT("day") ? TEXT("a day") : TEXT("an hour"), Was, *ClockText());
		return true;
	}
	return false;
}

bool UDIUpgradeSubsystem::HostWaitForMorning(const UObject* WorldContext, const TArray<FVector>& Stoves, FString& Say)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	ADIWeather* Wx = ADIWeather::Get(WorldContext);
	if (!W || !Wx) { Say = TEXT("There's no clock to wait on here."); return false; }
	const double H = Wx->ClockHour();
	if (H >= 6.0 && H < 17.0)
	{
		Say = TEXT("It's day: no need to wait for morning. The stove's warm, though.");
		return false;
	}
	// Everyone at the stove: nobody is left out on the estate while the night goes by.
	int32 Away = 0;
	for (TActorIterator<ADICharacter> It(W); It; ++It)
	{
		if (!It->GetController()) continue;
		bool bHere = false;
		for (const FVector& A : Stoves) bHere = bHere || FVector::Dist(A, It->GetActorLocation()) < 800.0;
		Away += bHere ? 0 : 1;
	}
	if (Away > 0)
	{
		Say = FString::Printf(TEXT("Everyone needs to be at the stove to wait for morning (%d not here)."), Away);
		return false;
	}
	Wx->SetClockHour(7.0);
	Say = TEXT("You sit by the stove with a brew until morning. It's 7 o'clock.");
	UE_LOG(LogDeadIron, Log, TEXT("[DeadIron] upgrades: waited by the stove from %.2f to 7:00"), H);
	return true;
}

void UDIUpgradeSubsystem::Tick(float DeltaTime)
{
	UWorld* W = GetWorld();
	if (!W) return;
	Clock += DeltaTime;
	// (A client's level, or the shed's dressing, may still be arriving: look again a few times.)
	if ((PropCount() == 0 || Looks < 4) && W->GetTimeSeconds() - PropsLookedAt > 2.0)
	{
		const int32 Before = PropCount();
		FindProps();
		if (PropCount() != Before) Apply();
	}
	FirmGround();
	// The shed's switch and the yard lights' own: the lights that are on each follow it.
	const ADIShedLights* Sw = ADIShedLights::Find(this);
	const ADIUpgradeState* St = ADIUpgradeState::Find(this);
	const bool bOn = !Sw || Sw->IsOn(), bYard = !St || St->YardLightsOn();
	if (bOn != bSwitchOn || bYard != bYardOn)
	{
		bSwitchOn = bOn;
		bYardOn = bYard;
		ShowLights();
	}
	// The wall clock's hands, twice a second.
	if (Clocks.Num() > 0 && Clock - HandsTurnedAt > 0.5)
	{
		HandsTurnedAt = Clock;
		TurnClockHands();
	}
	// The wall map's face, once the map's sheet is printed; lit as the shed is.
	if (MapsWanted.Num() > 0 || MapFaces.Num() > 0) MakeMapFaces();
	// A fire's flicker.
	for (FLit& L : Lights)
		if (L.bFlicker)
			if (ULightComponent* C = L.Light.Get())
				C->SetIntensity(L.Base * (0.82f + 0.12f * FMath::Sin(float(Clock) * 7.3f) + 0.06f * FMath::Sin(float(Clock) * 17.9f + 1.3f)));
	if (!IsHost()) return;
	TickTaps(DeltaTime);
	// Every player on foot gets their hands for the upgrades (the page's Buy, Interact at the stove and the wireless).
	HandsClock += DeltaTime;
	if (HandsClock > 1.0)
	{
		HandsClock = 0.0;
		for (TActorIterator<ADICharacter> It(W); It; ++It)
			if (!It->FindComponentByClass<UDIUpgradeHands>())
			{
				UDIUpgradeHands* H = NewObject<UDIUpgradeHands>(*It, TEXT("UpgradeHands"));
				It->AddInstanceComponent(H);
				H->RegisterComponent();
			}
	}
}
