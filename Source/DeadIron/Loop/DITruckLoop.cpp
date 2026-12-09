#include "Loop/DITruckLoop.h"

#include "DeadIron.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerState.h"
#include "Loop/DILoopSubsystem.h"
#include "Net/UnrealNetwork.h"
#include "Vehicle/DIPartIds.h"
#include "Vehicle/DITruck.h"
#include "Workshop/DITeardownComponent.h"

namespace DITruckLoopDetail
{
FString S(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string U8(const FString& In) { return std::string(TCHAR_TO_UTF8(*In)); }
} // namespace DITruckLoopDetail

using namespace DITruckLoopDetail;

UDITruckLoop::UDITruckLoop()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDITruckLoop::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDITruckLoop, HistoryText);
	DOREPLIFETIME(UDITruckLoop, CapabilityText);
}

UDITruckLoop* UDITruckLoop::Of(const AActor* Truck)
{
	return Truck ? Truck->FindComponentByClass<UDITruckLoop>() : nullptr;
}

FString UDITruckLoop::HistoryWords() const
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	const UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	if (!T || !R) return FString();
	return S(Hist.Words(*R, UDILoopSubsystem::GoneOf(T), UDILoopSubsystem::HistoryTune(), U8(T->KindTitle())));
}

FString UDITruckLoop::CapabilityWords() const
{
	return bCapsSet ? S(Caps.Words()) : FString();
}

bool UDITruckLoop::OwnRestoration() const
{
	const ADITruck* T = Cast<ADITruck>(GetOwner());
	const UDITeardownComponent* Td = T ? T->FindComponentByClass<UDITeardownComponent>() : nullptr;
	const DeadIronWorkshop::Register* R = Td ? Td->Reg() : nullptr;
	return R && Hist.OwnRestoration(*R, UDILoopSubsystem::GoneOf(T), UDILoopSubsystem::HistoryTune());
}

void UDITruckLoop::HostPublish()
{
	const FString Text = S(Hist.Save());
	if (Text == HistoryText) return;
	HistoryText = Text;
	if (AActor* O = GetOwner()) O->ForceNetUpdate();
}

void UDITruckLoop::HostLoad(const FString& Text)
{
	DeadIronLoop::History H;
	if (!H.Load(U8(Text)))
	{
		UE_LOG(LogDeadIron, Warning, TEXT("[DeadIron] loop: %s's saved history didn't read: kept as it is"), *GetNameSafe(GetOwner()));
		return;
	}
	Hist = H;
	HostPublish();
}

FString UDITruckLoop::HostSaveText() const
{
	return S(Hist.Save());
}

void UDITruckLoop::HostSetCapabilities(const DeadIronLoop::Capabilities& C)
{
	if (bCapsSet && C == Caps) return;
	const bool bFirst = !bCapsSet;
	Caps = C;
	bCapsSet = true;
	CapabilityText = S(C.Save());
	if (!bFirst) { UE_LOG(LogDeadIron, Display, TEXT("[DeadIron] loop: %s can now: %s"), *GetNameSafe(GetOwner()), *S(C.Words())); }
	if (AActor* O = GetOwner()) O->ForceNetUpdate();
}

void UDITruckLoop::HostWorkedBy(const APawn* Who)
{
	const APlayerState* P = Who ? Who->GetPlayerState() : nullptr;
	const FString Name = P ? P->GetPlayerName() : FString();
	if (Name.IsEmpty()) return;
	const size_t Was = Hist.Restorers.size();
	Hist.WorkedBy(U8(Name));
	if (Hist.Restorers.size() != Was) HostPublish();
}

void UDITruckLoop::HostWorked(FName Place)
{
	const std::string Id = DIPartIds::Std(Place);
	const DeadIronLoop::PlaceRecord* R = Hist.Find(Id);
	if (R && R->bWorked) return;
	Hist.Worked(Id);
	HostPublish();
}

void UDITruckLoop::OnRep_History()
{
	DeadIronLoop::History H;
	if (H.Load(U8(HistoryText))) Hist = H;
}

void UDITruckLoop::OnRep_Capabilities()
{
	DeadIronLoop::Capabilities C;
	if (C.Load(U8(CapabilityText)))
	{
		Caps = C;
		bCapsSet = true;
	}
}
