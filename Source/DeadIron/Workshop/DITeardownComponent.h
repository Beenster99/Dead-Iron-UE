// One truck's teardown and paint, on her (ADITruck): which of her parts are off, which bolts are out,
// which panels are open, which wheels are jacked, and every part's and her shell's paint and rust.
//
// The host adds one to every truck (UDIWorkshopSubsystem) and is the only one that changes it, by Sim/
// Workshop's rules (Dead Iron's parts register, Torque Shed's paint job): the players' hands ask
// (UDIWorkshopHands's server calls) and it says yes or why not. It writes TruckState.Gone and MassOff
// into her sim, so a wheel off puts her corner on its drum and the engine out drives nothing, and sets
// each wheel's jack in the sim. Everything is replicated; every machine hides the parts that are off
// (ADITruck::ShowPart), swings the open panels on their hinges and draws each part's paint.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Sim/Vehicle/JackPlaces.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Workshop/DIWorkMaps.h"
#include "Workshop/DIWorkshopTypes.h"
#include "DITeardownComponent.generated.h"

class ADITruck;
class ADILoosePart;
class UDIKitComponent;
class UStaticMeshComponent;
class UStaticMesh;

UCLASS(ClassGroup = (DeadIron))
class UDITeardownComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UDITeardownComponent();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	ADITruck* Truck() const;
	FName Kind() const;
	const DeadIronWorkshop::Register* Reg() const;

	// What every machine knows.
	bool IsGone(FName Part) const { return Gone.Contains(Part); }
	// Every place with nothing in it (game loop L0: a truck's history counts them as missing).
	const TArray<FName>& GoneParts() const { return Gone; }
	// Whether her wheel (its number) is clear of the floor now, as the host last found it (jacked high enough).
	bool WheelClear(int32 Wheel) const { return Wheel >= 0 && Wheel < 32 && (FreeWheels & (1 << Wheel)) != 0; }
	int32 GoneCount() const { return Gone.Num(); }
	int32 BoltsOut(FName Part) const;
	// Its bolts that are in but slack (done up short of their torque): bit i, bolt i.
	int32 SlackOf(FName Part) const;
	// The torque its bolts want (Nm; 0 for screws or a part held on by hand).
	double SpecTorque(FName Part) const;
	bool IsOpen(FName Part) const { return Opened.Contains(Part); }
	bool CabUp() const { return bCabUp; }
	// Her jacking places (Sim/Vehicle/JackPlaces.h): 0 .. wheels-1 her axle ends (each its wheel's
	// number), then each axle's middle and her sills. A jack is set at a place; Lift below 0: none there.
	float JackLift(int32 Place) const;
	bool HasJack(int32 Place) const;
	int32 JackPlaceCount() const;
	FString JackPlaceName(int32 Place) const;
	// What a jack lifts at a place (t: her weight's share on the wheels it lifts clear, Sim JackLoadTonnes), and
	// what the jacks here are rated for (t: the hand jack's 4, or the heavy lift trolley jack's near it).
	float JackLoadTonnes(int32 Place) const;
	float JackRatedHere() const;
	// "" if a jack here takes it; else why not, in words.
	FString JackTooHeavy(int32 Place) const;
	// Where the jack's saddle meets her (world), and the way the jack lies there (world, level).
	bool JackPlaceAt(int32 Place, FVector& OutAt, FVector& OutAlong) const;
	// The jack drawn at a place (null if none there), and whether it is the real model (the tests).
	const UStaticMeshComponent* JackMeshAt(int32 Place) const;
	// The jacking point of any truck nearest At across the floor, within MaxCm (null: none): which truck's,
	// which point, and where it is in the world.
	// The wheel a jacking point is that wheel's axle end of (-1: an axle's middle or a sill).
	int32 JackPlaceWheel(int32 Place) const;
	static UDITeardownComponent* PlaceNear(const UWorld* W, const FVector& At, float MaxCm, int32& OutPlace, FVector& OutPoint);
	// An axle stand stands under that point (Gear/DIGearSubsystem's stands on the floor; every machine),
	// and its head's height (cm, world). Her point rests on it when it is within a centimetre or so of it.
	bool HasStand(int32 Place, float* OutHeadZ = nullptr) const;
	const FDIPartFinish* FinishOf(FName Part) const;
	// Her part's mesh (or her shell's), as the truck draws it.
	UStaticMeshComponent* MeshOf(FName Part) const;
	// The part (or shell) of hers the line from Start along Dir meets first within MaxDist (world, cm):
	// NAME_None if none. Hidden parts (off her) are skipped.
	FName PartAt(const FVector& Start, const FVector& Dir, double MaxDist, double& OutDist, FVector* OutNormal = nullptr) const;
	// The bolt of Part nearest the line (within Within cm of it): -1 if none.
	int32 BoltNear(FName Part, const FVector& Start, const FVector& Dir, double Within) const;
	// The part with a fixing for that tool nearest along the line (its ring within Within cm of it, no further
	// than MaxDist): None if none. OutDist: how far along. Parts off her and hidden ones are passed over.
	FName RingAt(const FVector& Start, const FVector& Dir, double MaxDist, double Within, DeadIronWorkshop::ETool Tool, double& OutDist) const;
	// Every bolt or screw on her that Tool can turn now, in or out (the spanner's highlights).
	std::vector<DeadIronWorkshop::BoltMark> Workable(DeadIronWorkshop::ETool Tool) const { return Rules.Workable(Tool); }
	// Those Tool would turn but can't yet, and why (Sim Teardown::Blocked, WhyBlocked: shown grey).
	std::vector<DeadIronWorkshop::BoltMark> Blocked(DeadIronWorkshop::ETool Tool) const { return Rules.Blocked(Tool); }
	FString WhyBlocked(FName Part) const;
	// How long a bolt takes to turn on her (s).
	float BoltTime() const;
	// Why a part wouldn't come off (by hand, or on the crane) or go on now: "" if it would.
	FString TakeOffRefusal(FName Part, bool bCrane) const;
	// What in the way of taking Part off comes off by hand now (a headlamp's bulb, in the lamp behind its
	// glass where the pointer can't reach it): a click on the part takes that off first. None if nothing.
	FName HandFirst(FName Part) const;
	FString FitRefusal(FName FromKind, FName Part) const;
	// The place a loose part of FromKind's Part goes into on her: Part itself, except a spark or glow plug,
	// which goes in whichever of her holes for one is empty, the nearest to Near (world) or the first
	// (NAME_None: every one has a plug in). Docs/SparkPlugs.md.
	FName FitPlace(FName FromKind, FName Part, const FVector* Near) const;
	// Where a part sits on her (world), for offering a loose one up to its place.
	FTransform PlaceTransform(FName Part) const;

	// Host only: each returns "" when done, else why not (for the hands' prompt).
	// Nm: what the torque wrench was set to when a bolt was done up (below 0: done up right).
	FString HostTurnBolt(FName Part, int32 Bolt, bool bOut, DeadIronWorkshop::ETool Tool, double Nm = -1.0);
	// Host: a fixing just undone; true if it cracked free (rusted in: the part's rust, its first undoing
	// only, a fixing done up again since is clean). For the hands' sound (the soundscape's bolt_crack).
	bool HostCrackedFree(FName Part, int32 Bolt);
	// A slack bolt pulled up to Nm with the torque wrench.
	FString HostTighten(FName Part, int32 Bolt, double Nm);
	// Takes a part off her as a loose part (in the world, where it was on her). bCrane: lifted by a hook.
	FString HostTakeOff(FName Part, bool bCrane, ADILoosePart*& OutLoose);
	// A wreck that has come apart (Wreck/DIWreckSubsystem, Docs/Wreck.md): the part off her whatever holds it.
	// bLoose: as a loose part where it was on her (to be put down elsewhere), else gone altogether.
	FString HostStrip(FName Part, bool bLoose, ADILoosePart*& OutLoose);
	// Puts a loose part on her at its place (it goes on loose: its bolts to be turned in). The actor is destroyed.
	// Into: the place for a plug (FitPlace); NAME_None, its own (or, for a plug, the first empty hole).
	// What the loose part carries (its wear, its faults) goes into her slot.
	FString HostFit(ADILoosePart* Loose, FName Into = NAME_None);
	// Host: a part put on her whole, bolted up, with no loose one (a vehicle upgrade she arrives with or
	// that a save had on her, Docs/VehicleUpgrades.md). Before she has started it waits until she does.
	FString HostPutOn(FName Part);
	// (Docs/DieselConversion.md) Every machine: the engine place in her now when it isn't her own "engine"
	// (the Scout's "engineDiesel"), else NAME_None; and whether every part for its fuel is on her, done up.
	FName EngineOn() const;
	bool FuelPartsOn() const;
	// No engine in her at all (her own out and none in instead): what "her engine is out" checks ask.
	bool NoEngine() const;
	// Host: her built with that engine place, as if she came so (DeadIronWorkshop::Teardown::SetEngine): a
	// saved game's converted truck, the tests. Before she has started it waits until she does.
	FString HostSetEngine(FName Engine);
	bool HasStarted() const { return bStarted; }
	FString HostSetOpen(FName Part, bool bOpen);
	FString HostSetCabUp(bool bUp);
	// A jack set at a jacking place (bOn), pumped (Rate > 0) or let down (Rate < 0) over Dt.
	FString HostJack(int32 Place, bool bOn);
	void HostPumpJack(int32 Place, float Rate, float Dt);
	// How many places she can be held up at at once here: 2, or 4 with the shed's extra axle stands near.
	int32 StandsHere() const;
	// A coat or blast job's result on one of her parts (or her shell).
	bool HostApplyJob(FName Part, const DeadIronWorkshop::Job& J, FString& OutText);
	// Where on her parts the work was done (every machine), and the host laying a sprayer's pass on it:
	// false if that part takes no such work now (OutText: why).
	const FDIWorkMaps& WorkMaps() const { return Maps; }
	FDIWorkMaps& HostWorkMaps() { return Maps; }
	double WorkShare(FName Part, DeadIronWorkshop::EAct Act) const { return Maps.Share(Part, Act); }
	bool HostWork(FName Part, const DeadIronWorkshop::Job& J, const TArray<uint16>& Idx, const TArray<uint8>& Amt, FString& OutText);
	// A part's (or her shell's) finish to change in place (Condition/: a knock's dent), then
	// HostFinishChanged to send it. Null if she has none for it.
	DeadIronWorkshop::PartFinish* HostFinishFor(FName Part) { return HostFinish.Find(Part); }
	// Every part (and her shell) that has a finish (host).
	TArray<FName> HostFinishedParts() const
	{
		TArray<FName> K;
		HostFinish.GetKeys(K);
		return K;
	}
	void HostFinishChanged() { HostPublish(true); }
	// (Docs/Menus.md "Saved games") Host, once she has started: her teardown (parts off, bolts out or slack,
	// panels open, cab up, age) and each part's finish as a saved game's text (Sim/Front/TruckSave), and back
	// onto her (Vehicle/DITruckSaves). HostLoad is false before she has started.
	FString HostSaveText() const;
	TMap<FName, FString> HostSaveFinishes() const;
	bool HostLoad(const FString& Text, const TMap<FName, FString>& FinishTexts);

	// Her age, 0 sound .. 1 a wreck: her starting rust and how long her bolts take. Set before she starts.
	UPROPERTY(EditAnywhere, Replicated, Category = "Workshop")
	float Age = 0.5f;

private:
	// Who is fitting Loose: its holder, else the nearest player (their kit holds the seal kit used).
	UDIKitComponent* FitterKit(const ADILoosePart* Loose) const;
	// Replicated.
	UPROPERTY(ReplicatedUsing = OnRep_Gone)
	TArray<FName> Gone;
	UPROPERTY(ReplicatedUsing = OnRep_Opened)
	TArray<FDIBoltsOut> Bolts;
	UPROPERTY(ReplicatedUsing = OnRep_Opened)
	TArray<FName> Opened;
	UPROPERTY(ReplicatedUsing = OnRep_Opened)
	bool bCabUp = false;
	// A door, bonnet or lid was just clicked open or shut: its creak, heard where it is, on every machine
	// (Data/Sounds/Workshop/door_creak_*). Its slam comes when the swing reaches shut (ShowHinges).
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSwung(FName Part, bool bOpen);
	UPROPERTY(ReplicatedUsing = OnRep_Jacks)
	TArray<FDIJackAt> Jacks;
	UPROPERTY(ReplicatedUsing = OnRep_Finishes)
	TArray<FDIPartFinish> Finishes;
	// Her parts' work maps (only the pieces with work on them).
	UPROPERTY(ReplicatedUsing = OnRep_Work)
	TArray<FDIWorkChunk> Work;
	UPROPERTY(ReplicatedUsing = OnRep_Work)
	TArray<FDIWorkPaint> WorkPaint;
	UFUNCTION()
	void OnRep_Work();
	FDIWorkMaps Maps;
	bool bWorkWaiting = false;
	void ShowWork(float Dt);
	// Her wheels carrying next to nothing (bit i: wheel i), for every machine's rules.
	UPROPERTY(ReplicatedUsing = OnRep_Gone)
	int32 FreeWheels = 0;
	UFUNCTION()
	void OnRep_Gone();
	UFUNCTION()
	void OnRep_Opened();
	UFUNCTION()
	void OnRep_Jacks();
	UFUNCTION()
	void OnRep_Finishes();

	// The rules' state: the host's own, and on the others rebuilt from what is replicated (so every
	// machine can say why not before asking).
	DeadIronWorkshop::Teardown Rules;
	void MirrorRules();
	TMap<FName, DeadIronWorkshop::PartFinish> HostFinish;
	// Fixings undone once already (part#bolt): only the first undoing can crack free.
	TSet<FString> HostUndoneOnce;
	bool bStarted = false;
	TArray<FName> OnAtStart;
	double WeatherWait = 0;
	void HostStart();
	FName PendingEngine;
	void HostPublish(bool bFinishes);
	void HostToSim();

	// Drawing (every machine): what was last shown, so it's only redone on a change.
	bool bShownOnce = false;
	bool bLooksPending = false;   // a part's look waits on its mesh or wear map loading (ShowAll again)
	TMap<FName, float> HingeShown;
	// A door, bonnet or lid's creak on the click and slam as its swing reaches shut (Sim/Workshop/DoorSounds.h):
	// the takes last heard, so the next is another.
	int32 LastCreak = -1, LastSlam = -1;
	void PlayDoorSound(FName Part, bool bSlam);
	// The tilt cab (Register bTiltCab, the Drover's): how far over it is drawn (0 down .. 1 tipped), and where
	// each piece riding on it sits with the cab down (relative to her), to turn it about the hinge.
	float CabShown = 0.f;
	TMap<FName, FTransform> CabBase;
	// The cab's turn about its hinge now, in her frame (identity with the cab down or no tilt cab).
	FTransform CabTilt() const;
	// A tilt bed on a pivot (Register bBed parts: the car transporter's): how far it is drawn tipped (its ramps'
	// Open, 0 level .. 1 down), each bed part's place level (relative to her), and its turn about the pivot now.
	float BedShown = 0.f;
	TMap<FName, FTransform> BedBase;
	FTransform BedTilt(float Open) const;
	void ShowBed();
	// Parts hidden while an upgrade's part is on her (Register Place HiddenBy: the Scout's towbar under a rear
	// winch): shown or hidden as those come and go.
	void ShowHiddenBy();
	bool AnyShown(const std::vector<std::string>& Parts) const;
	// A part hinged away from its pivot: where it is placed shut (relative to her), to turn it about its hinge.
	TMap<FName, FVector> HingeBase;
	// Where each part hung on a hinged panel sits when the panel is shut (the Scout's spare wheel on its back
	// door), in the truck's frame.
	TMap<FName, FTransform> RiderBase;
	TMap<FName, FDIPartFinish> LookShown;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> JackMeshes;
	// Each jack's ram, from its saddle up to her where she is higher than the saddle goes, and the cup saddle on
	// its top (Tools/fittings: jackRam, stretched to the lift, and jackSaddle).
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> RamMeshes;
	UPROPERTY(Transient)
	TArray<TObjectPtr<UStaticMeshComponent>> RamSaddles;
	bool bToldNoJack = false;
	mutable std::vector<DeadIronSim::JackPlace> Places;
	// The axle stands under her points now (every machine, each frame): the point and the head's height (cm).
	TArray<TPair<int32, float>> Stands;
	uint32 StandMask = 0;
	void FindStands();
	const std::vector<DeadIronSim::JackPlace>& JackPlaces() const;
	void ShowAll();
	void ShowLooks();   // each part's look that isn't on yet (DIWorkshopLook::Apply)
	void ShowHinges(float Dt);
	void ShowJacks();
	// Her wheel nuts (the person, 0.5.2: "Please add wheel nuts"): /Game/Workshop/SM_WheelNut drawn on
	// each wheel stud whose nut is done up, riding round with the wheel; one the spanner undoes comes off.
	// Every machine, from the replicated bolt lists. NutShown: the wheel's studs drawn (bit i: stud i).
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<class UInstancedStaticMeshComponent>> Nuts;
	TMap<FName, int32> NutShown;
	void ShowNuts();
	// Her bolts and screws (the person, 30 Nov 2026: "the bolts need to be easier to see and actually animated
	// as real bolts (like Dead Iron original). When we undo a bolt it should fall to the ground"): a steel
	// head (Workshop/DIFallenBolt.h, DIBoltLook) on every bolt or screw of every part of hers that is done
	// up, each part's drawn by one instanced mesh riding on it (a door's swing with the door). Every machine,
	// from the replicated bolt lists. HeadShown: what each part's mesh has drawn (bit i: bolt i).
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<class UInstancedStaticMeshComponent>> Heads;
	TMap<FName, int32> HeadShown;
	// (A part's shape still being read ahead, DIPartShapes::Warm: its bolts are drawn once it is, when Made moves on.)
	bool bBoltsWaiting = false;
	uint32 BoltsMade = 0;
	void ShowBolts();
	// Bolts being turned by someone's hands (they draw it turning, DIWorkshopHands): left out of the heads
	// and nuts. By part, bit i: bolt i.
	TMap<FName, int32> Turning;
	bool bHeadsDirty = false;
	float HeadsWait = 0.f;
	// The bolts in as last seen (by part, bit i: bolt i), to see one come out (it drops to the ground: an
	// ADIFallenBolt) or go back in (the one lying there is taken up). None noted until she has stood a moment
	// (what she arrives with, or a guest joining late, drops nothing).
	TMap<FName, int32> InSeen;
	double BornAt = -1.0;
	struct FFallen
	{
		FName Part;
		int32 Bolt = -1;
		TWeakObjectPtr<class ADIFallenBolt> Bolt3D;
	};
	TArray<FFallen> Fallen;
	void NoteFalls(const DeadIronWorkshop::Place& P, FName N);
	// Her middle in a part mesh's own frame (which way its bolts face out).
	FVector MidInMesh(const UStaticMeshComponent* C) const;
public:
	// How many wheel nuts are drawn on her now (the checks), and on one wheel.
	int32 NutsDrawn(FName Wheel = NAME_None) const;
	// How many bolt and screw heads are drawn on her now (the checks), and on one part.
	int32 BoltHeadsDrawn(FName Part = NAME_None) const;
	// Where bolt Bolt of Part sits on her now (world): on the part's face, its up (Z) the way out of the hole,
	// its scale the model's; and which models draw it in its hole and once out. False if she has no such
	// bolt or its part isn't drawn.
	bool BoltSeat(FName Part, int32 Bolt, FTransform& OutSeat, uint8& OutHeadModel, uint8& OutLooseModel) const;
	// Where bolt Bolt of Part is seen (world): on its drawn head (BoltSeat) when it has one, else its point in
	// vehicle.json. What its highlight ring, aiming at it and the tests use, so the ring is on the head you see
	// (the person, build 26: the Scout bonnet's rings went out as you came near, their points being under the
	// rebuilt bonnet's skin, where its head is not).
	FVector BoltAt(FName Part, int32 Bolt) const;
private:
	// BoltAt's seats in each part mesh's own frame (found once a mesh: finding them traces the mesh).
	struct FSeatsSeen
	{
		const UStaticMesh* Mesh = nullptr;
		TArray<FVector> At, Out;
	};
	mutable TMap<FName, FSeatsSeen> SeatsSeen;
public:
	// Someone's hands are turning this bolt (bTurning) or have stopped: it's left out of the heads meanwhile
	// (this machine).
	void SetTurning(FName Part, int32 Bolt, bool bTurning);
	// The bolt lying where bolt Bolt of Part fell (this machine), or null.
	class ADIFallenBolt* FallenFrom(FName Part, int32 Bolt) const;
};
