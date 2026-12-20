// A motorbike (Docs/Bikes.md): Torque Shed's riding sim (Sim/Bike/BikeSim) on an Unreal (Chaos) rigid body,
// the model from Data/Bikes/<id> (Tools/bikes), a rider sat on it (the player's own body, Avatar/), and the
// two views (first person and chase) on the View key.
//
// Physics as the trucks have it (Docs/TruckPhysics.md): the root is one simulated Chaos body whose centre of
// mass is the root's origin; every Chaos substep (Bike/DIBikePhysics, on the physics thread) the sim reads the
// body's pose and velocities, works out its wheels, tyres, engine and the rider's balance against the ground
// (Bike/DIBikeGround: the trucks' ground, ITerrain, with its ruts and grip), and its push is added to the body
// for Chaos to integrate (BikeSim::ExternalBody). The body's own shapes (frame, engine, the wheels as they
// bottom out) meet the world, trucks and other bikes through Chaos, and once the rider is off it tumbles by
// itself. Host only; a guest's copy is a Chaos body too, pulled to the host's by Unreal's physics replication,
// and the snapshot (FDIBikeShow) carries what is drawn.
//
// On and off: the Board key (F) by a bike gets on (ADICharacter::ServerBoard); Leave gets off. Off the bike
// (crashed), the rider is stood up beside it; the Board key by a fallen bike stands it up again.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "HAL/CriticalSection.h"
#include "InputActionValue.h"
#include "Templates/UniquePtr.h"
#include "Sim/Bike/BikeSim.h"   // (the full type: the code Unreal generates for this class deletes it)
#include "Bike/DIBikeGround.h"
#include "DIBike.generated.h"

class UBoxComponent;
class USphereComponent;
class UStaticMeshComponent;
class USpotLightComponent;
class UPointLightComponent;
class UTextRenderComponent;
class UInputAction;
class ULocalPlayer;
class UInputMappingContext;
class UDIBikeSubsystem;

// What the rider asks for (owner's machine to the host).
USTRUCT()
struct FDIBikeInput
{
	GENERATED_BODY()
	UPROPERTY() float Throttle = 0.f;
	UPROPERTY() float Front = 0.f;    // front brake
	UPROPERTY() float Rear = 0.f;     // back brake
	UPROPERTY() float Lean = 0.f;     // -1 left .. 1 right
	UPROPERTY() float Shift = 0.f;    // -1 weight back .. 1 forward
	bool operator==(const FDIBikeInput& O) const
	{
		return Throttle == O.Throttle && Front == O.Front && Rear == O.Rear && Lean == O.Lean && Shift == O.Shift;
	}
};

// What every machine draws and hears (host to all, about 30 times a second).
USTRUCT()
struct FDIBikeShow
{
	GENERATED_BODY()
	UPROPERTY() float Steer = 0.f;            // rad, the sim's
	UPROPERTY() float Comp[2] = {0.f, 0.f};   // m: front, rear
	UPROPERTY() float Spin[2] = {0.f, 0.f};   // rad
	UPROPERTY() float Rpm = 0.f;
	UPROPERTY() float Speed = 0.f;            // m/s
	UPROPERTY() float Throttle = 0.f;
	UPROPERTY() float Lean = 0.f;             // rad, + right
	UPROPERTY() float FuelLitres = 0.f;
	UPROPERTY() int8 Gear = 1;
	UPROPERTY() bool bEngine = false;
	UPROPERTY() bool bCranking = false;       // the starter turning it over
	UPROPERTY() bool bCrashed = false;
	UPROPERTY() bool bStand = true;           // on its side stand (parked)
	UPROPERTY() bool bLights = false;
	UPROPERTY() bool bStanding = false;       // (M1) the rider up on the pegs
	UPROPERTY() bool bDrowned = false;        // (M1) water in the airbox
	UPROPERTY() float Sink[2] = {0.f, 0.f};   // (M1) m down in soft ground: front, rear
	UPROPERTY() float Wading = 0.f;           // (M1) m of water over the deeper wheel's foot
	UPROPERTY() float RiderBob = 0.f;         // (M1) the standing rider's body on their legs, m
	UPROPERTY() uint8 Soft[2] = {0, 0};       // (M1) the ground's softness under each wheel x 255 (its roost)
	UPROPERTY() uint8 Touch = 0;              // (M1) bit 0 the front tyre on the ground, bit 1 the rear
	UPROPERTY() FVector_NetQuantize100 Force = FVector::ZeroVector;    // the host's last push (Unreal: kg cm/s^2)
	UPROPERTY() FVector_NetQuantize100 Torque = FVector::ZeroVector;   // and turn (kg cm^2/s^2)
};

UCLASS()
class ADIBike : public APawn
{
	GENERATED_BODY()

public:
	ADIBike();
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void SetupPlayerInputComponent(UInputComponent* PlayerInputComponent) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	virtual void PossessedBy(AController* NewController) override;
	virtual void UnPossessed() override;
	virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
	virtual void PawnClientRestart() override;

	// Which bike (Data/Bikes/<id>): set before it is spawned (UDIBikeSubsystem::HostSpawn).
	UPROPERTY(Replicated)
	FName BikeId = TEXT("corvano_mx");
	FString Title() const { return BikeTitle; }
	FString DisplayName() const { return BikeName; }

	// Host: the walker gets on (possessed, his body sat on it). False: someone is on it, it is down, or too far.
	bool Board(APawn* Walker);
	// [M6] What a walker has that can't come on a bike (Data/Bikes/carry.json: the recce's small set only), as the
	// refusal says it ("Leave the plank and the jerry can: ..."); "" when they can get on.
	static FString TooLaden(const APawn* Walker);
	// Host: the rider gets off on its left, the bike left on its side stand.
	void Leave();
	// Host: a fallen bike stood up where it lies (on the nearest clear level spot), engine off, no rider.
	void StandUp();
	// Host: put at a place (a spawn, the lean-to, a test), upright, still, on its stand.
	void PlaceAt(const FVector& At, float YawDeg);
	// Whether the point is close enough to get on (the bike's left side, by the seat) or to stand it up.
	bool InReach(const FVector& Where) const;
	// [M3] Respawn on the bike (the person's 0.20.2 ride: "When you fall off the bike separates from you - so it would
	// be good to have a respawn on bike"): the rider it last threw off can get straight back on it with the Board key,
	// wherever they landed, for a minute after: upright where it came to rest, engine running as it was. If it came to
	// rest somewhere hopeless (in deep water, at the foot of a drop), at the last good spot it was ridden through.
	bool CanRespawn(const APawn* Walker) const { return Walker && FellRider == Walker && !Rider; }
	// The rider it last threw off (every machine: the avatar draws them thrown, Avatar/DIAvatarComponent).
	const APawn* FellOff() const { return FellRider; }
	// Host: does it (false: not yet, still tumbling; it says why).
	bool RespawnOn(APawn* Walker);
	bool IsDown() const { return Show.bCrashed; }
	bool HasRider() const { return Rider != nullptr; }
	// [M7] Host: a race's start (Race/DIRaceSubsystem): the walker put on it at the start line, its engine started,
	// held on the brakes (no throttle) until go.
	bool HostRaceStart(APawn* Walker, const FVector& At, float YawDeg);
	void SetHeld(bool bIn) { bHeld = bIn; }
	bool IsHeld() const { return bHeld; }
	APawn* RiderPawn() const { return Rider; }
	const FDIBikeShow& Shown() const { return Show; }
	// [M3] For the HUD: where the revs end and how much the tank holds.
	float RedlineRpm() const { return float(Spec.Redline); }
	float TankSize() const { return float(TankLitres); }
	bool InFirstPerson() const { return bFirstPerson; }
	float SpeedMs() const { return Show.Speed; }

	// The rider's body on the bike (Avatar/DIAvatarComponent): world places for his eye (body frame: x the bike's
	// nose, y its right, z its up), his hips on the seat, his hands on the grips (palm middles) and his feet on the pegs.
	struct FRiderPlaces
	{
		FTransform Eye;         // rotation: the rider's body frame
		FVector Seat, Grip[2], Peg[2];   // world cm; [0] left, [1] right
		float SteerRad = 0.f;   // the bars' turn
	};
	bool RiderPlaces(FRiderPlaces& Out) const;

	// (M1) Its wheels for the thrown mud (Mud/DIMudSubsystem: the roost off the back tyre, the front's spray): world
	// places as drawn this frame, [0] front, [1] rear.
	struct FMudWheel
	{
		FVector Hub = FVector::ZeroVector, Forward = FVector::ForwardVector, Up = FVector::UpVector;   // cm; units
		float Radius = 0.3f, Width = 0.12f;   // m
		float SpinRate = 0.f;                 // rad/s, + rolling forward
		float Sink = 0.f, Soft = 0.f, Water = 0.f;
		bool bContact = false;
		float Ceiling = 0.f;                  // cm above the hub its roost stays under (the chase camera's view), 0: none
	};
	bool MudWheels(FMudWheel Out[2]) const;
	// [Bikes M8] Its wheels' meshes (they turn: not on its coat).
	bool IsWheelMesh(const UStaticMeshComponent* C) const;

	// (Physics thread, Bike/DIBikePhysics) One substep of the host's sim on its body.
	void PhysicsSubstep(double Dt);
	// (Physics thread) A guest's body held by the host's last push between corrections.
	void GuestSubstep();
	bool UsesBody() const;

	// (Tests: -DIBikeTest, Bike/DIBikeTest) Ridden by these inputs in place of the keys (null: the keys again), and
	// the starter and the pegs as their keys work them. On the rider's own machine.
	void TestInput(const FDIBikeInput* In)
	{
		bTestIn = In != nullptr;
		if (In) TestIn = *In;
	}
	void TestEngine(bool bOn) { ServerEngine(bOn); }
	void TestStand(bool bUp) { ServerStand(bUp); }
	// [M3] Thrown off as a fall throws the rider (HostCrashed), engine left as it is.
	void TestThrowOff() { if (Rider) HostCrashed(); }
	bool EngineRunning() const { return Show.bEngine; }

	// (Tests) The sim, host only, and what it last did.
	const TorqueSim::BikeSim* Sim() const { return SimPtr.Get(); }
	FString TestLine() const;
	// (Tests) Everything the host's sim stepped last, for a trace line each frame: pitch, roll, both wheels' load,
	// sink, softness and contact, the push on the body, the body's spin.
	FString TestTrace() const;

private:
	// Body.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> Root;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UBoxComponent> EngineBox;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> FrontStop;   // the front wheel bottomed out: what the frame lands on
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USphereComponent> RearStop;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USpotLightComponent> Headlight;
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPointLightComponent> TailLight;
	// [M3] The speedo: a small trip meter on the bar clamp, facing the rider, turning with the bars (the person's 0.20.2
	// ride: "1st person view needs to be able to see ... the speedo"). Miles an hour, as the trucks' are; the gear under it.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UTextRenderComponent> Speedo;
	FVector SpeedoAt = FVector::ZeroVector;   // (actor cm, the bars straight)
	int32 SpeedoShows = -1;
	// Its engine's voice (Fix/DIEngineAudio, Sim/TruckSound/EngineVoice): voice.json kind = its id, made live from the
	// sim's revs, throttle and starter. Engine Simulator's render until the person's own recordings come in.
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class UDIEngineAudio> EngineSound;
	void FeedSound(const FDIBikeShow& Now, float Dt);

	// The model's moving groups (Data/Bikes/<id>/model.json "groups"), each a mesh on the root at its pivot.
	struct FGroup
	{
		FName Id;
		TObjectPtr<UStaticMeshComponent> Mesh;
		FTransform Rest;   // on the root, as drawn (actor cm)
	};
	TArray<FGroup> Groups;
	FGroup* Group(const TCHAR* Id);
	// The model's points, actor frame (cm): from model.json.
	FVector SteerPivot = FVector::ZeroVector, SteerAxis = FVector::UpVector, ForkDir = FVector::UpVector;
	FVector SwingPivot = FVector::ZeroVector, FrontAxle = FVector::ZeroVector, RearAxle = FVector::ZeroVector;
	FVector ShockTop = FVector::ZeroVector, ShockBottom = FVector::ZeroVector;
	FVector HipAt = FVector::ZeroVector;
	FVector GripAt[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector PegAt[2] = {FVector::ZeroVector, FVector::ZeroVector};
	FVector StandPivot = FVector::ZeroVector;
	double GroundBelowCom = 80.0;   // cm, the centre of mass over the ground at full extension
	FVector StandAxis = FVector::ForwardVector;
	float StandDownDeg = 110.f;
	bool bModel = false;

	bool LoadData();
	void BuildModel(const TSharedPtr<class FJsonObject>& Model);
	void SetupBody();
	void ApplyMass();
	void DrawModel(float Dt);
	FVector HubDrawn[2] = {FVector::ZeroVector, FVector::ZeroVector};   // (M1) world, cm, as last drawn
	float SpinWas[2] = {0.f, 0.f}, SpinRate[2] = {0.f, 0.f};   // (M1) the drawn spin and its rate (rad/s)
	bool bHubsDrawn = false;

	// The sim (host). Touched on the physics thread inside its substeps, by the game thread only under Lock.
	TUniquePtr<TorqueSim::BikeSim> SimPtr;
	TorqueSim::BikeSpec Spec;
	double TankLitres = 6.0;
	FString BikeTitle, BikeName;
	mutable FCriticalSection Lock;
	FDIBikeInput HostIn;              // (under Lock) what the physics thread steers with
	bool bPlaceNext = false;          // (under Lock) the next substep resets the sim (a placing)
	bool bStartAsk = false, bStopAsk = false;   // (under Lock) the key's asks, for the next substep
	bool bResetGround = false;        // (under Lock) the wheels out of the mud at the next substep
	FDIBikeGround Ground;             // (physics thread)
	FDIBikeShow Stepped;              // (under Lock) the physics thread's latest
	UPROPERTY(ReplicatedUsing = OnRep_Show)
	FDIBikeShow Show;
	UFUNCTION()
	void OnRep_Show();
	float ShowSentAt = -1.f;

	// Rider.
	UPROPERTY(Replicated)
	TObjectPtr<APawn> Rider;
	// [M3] The rider it last threw off, for a minute (host clears it), and when; whether the engine was running.
	UPROPERTY(Replicated)
	TObjectPtr<APawn> FellRider;
	bool bHeld = false;   // [M7] on the start line: brakes on, no throttle
	float FellAt = -1.f;
	bool bFellRunning = false;
	// [M3] (Host) Good spots it was ridden through, the newest last: both wheels down, upright, out of deep water.
	struct FSafeSpot
	{
		FVector At;
		float Yaw = 0.f, Time = 0.f;
	};
	TArray<FSafeSpot> SafeSpots;
	float SafeSeenAt = -1.f;
	void NoteSafeSpot(const FDIBikeShow& Now);
	FDIBikeInput Want;               // owner's machine
	FDIBikeInput TestIn;             // (TestInput) what the test rides with
	bool bTestIn = false;
	FDIBikeInput Sent;
	UFUNCTION(Server, Unreliable)
	void ServerInput(const FDIBikeInput& In);
	UFUNCTION(Server, Reliable)
	void ServerLeave();
	UFUNCTION(Server, Reliable)
	void ServerEngine(bool bOn);
	UFUNCTION(Server, Reliable)
	void ServerLights(bool bOn);
	UFUNCTION(Server, Reliable)
	void ServerStand(bool bUp);
	void HostCrashed();
	// Host: parked on its side stand (a still, leaning, unsimulated body: nothing to balance it), or ridden.
	void Park(const FVector& GroundAt, float NoseYawDeg);
	void Unpark();
	bool bParked = false;
	bool GroundBelow(const FVector& At, FVector& Out) const;
	float NoseYaw() const;
	void Say(const FString& S) const;
	float CrashedAt = -1.f;

	// Input (Enhanced Input made in code, the trucks' driving keys: Game/DIKeys).
	UPROPERTY(Transient)
	TObjectPtr<UInputMappingContext> Mapping;
	UPROPERTY(Transient)
	TMap<FName, TObjectPtr<UInputAction>> Actions;
	UInputAction* Action(const TCHAR* Name);
	void MakeInput();
	void OnThrottle(const FInputActionValue& V) { KeyThrottle = FMath::Clamp(V.Get<float>(), 0.f, 1.f); }
	void OnThrottleOff(const FInputActionValue&) { KeyThrottle = 0.f; }
	void OnBrake(const FInputActionValue& V) { KeyFront = FMath::Clamp(V.Get<float>(), 0.f, 1.f); }
	void OnBrakeOff(const FInputActionValue&) { KeyFront = 0.f; }
	void OnRear(const FInputActionValue&) { KeyRear = 1.f; }
	void OnRearOff(const FInputActionValue&) { KeyRear = 0.f; }
	void OnLean(const FInputActionValue& V) { KeyLean = FMath::Clamp(V.Get<float>(), -1.f, 1.f); }
	void OnLeanOff(const FInputActionValue&) { KeyLean = 0.f; }
	void OnLook(const FInputActionValue& V);
	void OnPadLook(const FInputActionValue& V);
	void OnView(const FInputActionValue&);
	void OnLeave(const FInputActionValue&);
	void OnStarter(const FInputActionValue&);
	void OnLights(const FInputActionValue&);
	void OnStand(const FInputActionValue&);
	void PadControls();
	void AddMapping();
	void RemoveMapping();
	bool bMappingAdded = false;
	TWeakObjectPtr<ULocalPlayer> MappedFor;
	float KeyShift = 0.f;
	void OnShift(const FInputActionValue& V) { KeyShift = FMath::Clamp(V.Get<float>(), -1.f, 1.f); }
	void OnShiftOff(const FInputActionValue&) { KeyShift = 0.f; }
	void OnStop(const FInputActionValue&);
	float KeyThrottle = 0.f, KeyFront = 0.f, KeyRear = 0.f, KeyLean = 0.f;

	// The views.
	bool bFirstPerson = true;
	uint64 PadSeenFrame = 0;          // (the last frame PadControls ran: a gap means it has just been got on)
	bool bPadLeaveArmed = false;      // the Leave button let go since getting on
	FRotator ChaseLook = FRotator::ZeroRotator;   // the chase camera's look about the bike, the mouse's
	float ChaseYaw = 0.f;
	bool bChaseYawKnown = false;
	// [M2] Where the chase camera was last drawn from (world z, cm) and the frame: the roost is kept under it.
	float ChaseCamZ = 0.f;
	uint64 ChaseCamFrame = 0;
	float LookIdle = 0.f;

	// Fuel (host): burnt by what the engine makes (Sim/Bike/FuelModel.h); filled in the lean-to.
	double Fuel = 6.0;
	double Displacement = 450.0;
public:
	// Fetched home: a full tank, the engine dried out, the wheels out of the mud.
	void FillUp();
	// The realism dial (Torque Shed's Assist: 0 full sim .. 1 easy).
	static float Assist();
	// The look about the bike (the mouse's or right stick's), owner's machine: the rider's head follows it.
	FRotator RiderLook() const { return ChaseLook; }
private:
	bool bLights = false;
	bool bStanding = false;     // (host) the rider's toggle
	bool bDrowned = false;      // (host, under Lock) kept across placings: only a fetch home dries it
	std::string StartRefused;   // (host, under Lock) why the engine wouldn't start, for the rider
	float SinceRide = 0.f;

	friend class UDIBikeSubsystem;
};
