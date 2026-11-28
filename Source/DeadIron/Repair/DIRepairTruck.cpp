#include "Repair/DIRepairTruck.h"

#include "Net/UnrealNetwork.h"
#include "Repair/DIRepairSound.h"
#include "Sim/Repair/Repair.h"
#include "Sim/Vehicle/JackPlaces.h"
#include "Sim/Vehicle/Truck.h"
#include "Vehicle/DITruck.h"
#include "Vehicle/DITruckFrame.h"

UDIRepairTruck::UDIRepairTruck()
{
	PrimaryComponentTick.bCanEverTick = false;
	SetIsReplicatedByDefault(true);
}

void UDIRepairTruck::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(UDIRepairTruck, Rod);
}

UDIRepairTruck* UDIRepairTruck::Of(const AActor* Truck) { return Truck ? Truck->FindComponentByClass<UDIRepairTruck>() : nullptr; }

ADITruck* UDIRepairTruck::Truck() const { return Cast<ADITruck>(GetOwner()); }

void UDIRepairTruck::HostSetRod(float Bend)
{
	Rod = FMath::Clamp(Bend, 0.f, 1.f);
	if (ADITruck* T = Truck())
		if (DeadIronSim::TruckState* S = T->SimState())
		{
			// (Only written once there is something to say: a sound truck's Fit stays empty.)
			if (Rod > 0.f || S->FaultIn(DeadIronRepair::TrackRodSlot(), DeadIronRepair::TrackRodFault()) > 0)
				S->SetFault(DeadIronRepair::TrackRodSlot(), DeadIronRepair::TrackRodFault(), Rod);
		}
}

double UDIRepairTruck::FrontZ() const
{
	const ADITruck* T = Truck();
	if (!T || !T->Sim()) return 0;
	double Z = 0;
	int32 N = 0;
	for (const auto& M : T->Sim()->Kit().Mounts)
		if (M.Front) Z += M.P.z, N++;
	// (Her mounts are about her centre of mass; a knock is in her design frame.)
	if (N > 0) return Z / N + T->Sim()->Kit().Com.z;
	// (No front mounts named: the most forward ones, her design frame's least z.)
	double Least = 1e9;
	for (const auto& M : T->Sim()->Kit().Mounts) Least = FMath::Min(Least, M.P.z);
	return Least < 1e8 ? Least + T->Sim()->Kit().Com.z : 0;
}

bool UDIRepairTruck::RodAt(FVector& Out) const
{
	const ADITruck* T = Truck();
	if (!T || !T->Sim()) return false;
	// Her front axle's middle as a jacking place (about her centre of mass), a little under it.
	const std::vector<DeadIronSim::JackPlace> Places = DeadIronSim::JackPlaces(T->Sim()->Spec(), T->Sim()->Kit());
	const DeadIronSim::JackPlace* Best = nullptr;
	for (const DeadIronSim::JackPlace& P : Places)
		if (P.Wheel < 0 && P.Name.find("front axle") != std::string::npos) Best = &P;
	if (!Best) return false;
	Out = T->GetActorTransform().TransformPosition(DITruckFrame::ToUnreal(Best->P)) - FVector(0, 0, 6);
	return true;
}

void UDIRepairTruck::MulticastSound_Implementation(uint8 Which, FVector_NetQuantize At, float Tone)
{
	DIRepairSound::Play(this, EDIRepairSound(Which), At, Tone);
}
