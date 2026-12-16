// A player's hands in the workshop: the tool they hold and what they do with it, on foot (added to
// every ADICharacter by UDIWorkshopSubsystem). The owner's machine looks where they look, says what
// they're at and what's in the way (on screen, from the rules every machine has), and asks the host;
// the host checks they're near enough and does it (UDITeardownComponent, ADILoosePart, ADIEngineCrane).
// A spray or blast job runs on the owner's machine (FDISprayJob); how far it has got at each of the
// part's points goes to the host a few times a second (ServerWork), which keeps it on the part's work
// map for everyone (DIWorkMaps), and finishes the part as a whole when eight tenths of it is done (Finish.h AutoDoneShare).
//
// Keys (read straight from the player's keys, alongside the on-foot mapping). Which tool is in hand
// is the player's kit's (Kit/UDIKitComponent: the hot bar, 1 empty hands, Tab the backpack):
//   hands, spanner, screwdriver, jack, sandblaster, primer gun, spray gun, body filler
//   Left mouse (hold)   use: take off / pick up / put on, turn a bolt out, pump a jack up, spray,
//                       fill a panel's rust holes and sand the filler smooth
//   Right mouse (hold)  the other way: turn a bolt in, let a jack down; the torque wrench pulls a bolt
//                       up until its reading reaches the target, then beeps (a slack one: pulled up again)
//   Mouse wheel         the torque wrench in hand: its target torque up / down (D-pad right / left)
//   E                   open or shut a panel, tip a cab, set or take away a jack, push or let go of
//                       the crane, finish a spray job that's good enough
//   8 / 9 / 0           carrying a part: the sandblaster, primer gun or spray gun out with it, and the part
//                       comes up in front of you to work on; right mouse held and the mouse turns it, the
//                       wheel brings it nearer or further; 1 puts the tool away (carrying it again)
//   G                   put down what you carry, where the square on the floor shows
//   , / .               spray colour back / on;  B: finish;  N: a coat instead (clear, satin, enamels)
//   Mouse wheel         carrying: where it goes down further off or nearer; the crane's chain up
//                       or down, while you push it
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Gear/DICarryPlace.h"
#include "Sim/Workshop/TorqueWrench.h"
#include "Sim/Workshop/PartsRegister.h"
#include "Engine/NetSerialization.h"
#include "Workshop/DISprayJob.h"
#include "Workshop/DIWorkshopTypes.h"
#include "DIWorkshopHands.generated.h"

class ADIEngineCrane;
class ADILoosePart;
class AHUD;
class APawn;
class APlayerController;
class UAudioComponent;
class UCanvas;
class UDITeardownComponent;
class USoundBase;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;

UCLASS(ClassGroup = (DeadIron))
class UDIWorkshopHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIWorkshopHands();
	~UDIWorkshopHands();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	EDIWorkTool Tool() const { return InHand; }
	// For the jets (Workshop/DISprayFx): the jet going (0 nothing, 1 spraying, 2 blasting, 3 priming) and its
	// colour, everyone's; the job on the owner's machine and where they're looking (false elsewhere).
	uint8 FiringNow() const { return Firing; }
	// Whether the blaster's or gun's loop is sounding on this machine (the blaster check, DIBlasterTest).
	bool LoopSounding() const;
	// What the prompt line says now, on the owner's machine (the tests).
	const FString& PromptNow() const { return Prompt; }
	FColor JetColourNow() const { return JetColour; }
	// The mesh the jet is working now (a part held up or loose, or her part in place), or null.
	UStaticMeshComponent* JetMeshNow() const;
	const FDISprayJob* LiveJob() const { return Job && Job->Live() ? Job.Get() : nullptr; }
	bool LocalAim(FVector& OutEye, FVector& OutDir) const;
	ADILoosePart* Carrying() const { return Held; }
	// The part carried held up in front of the eyes to work on: the sandblaster, primer gun or spray gun out
	// with it in hand (the person, 1 Dec 2026: the clip-style blasting, priming and painting, "from anywhere
	// in the shed"). Every machine. Sim/Workshop/HoldPose.h has where it is held.
	bool WorkHolding() const;
	// How it is turned and how far off it is held, as this machine draws it (the checks).
	FQuat HoldTurnNow() const { return HoldQ; }
	float HoldDistNow() const { return HoldDist; }
	// The owner's machine: turned by Yaw (across) and Pitch (up and down), degrees, as the right mouse held
	// and the mouse moved do (the checks turn it the same way).
	void TurnHeld(float Yaw, float Pitch);
	// The work cursor (HoldPose: held up with a gun out, the mouse moves the spray over the part and the view
	// stays on it). Whether it is on (the owner's machine), and where it points in the world for the HUD's
	// reticle (false when off).
	bool CursorOn() const { return bCursor; }
	bool CursorPoint(FVector& OutWorld) const;
	// What the reticle is on now (the owner's machine): the live job's hit on its part, else what the look meets
	// within reach. False when it meets nothing. The jets aim from the nozzle at it (Workshop/DISprayFx).
	bool AimPoint(FVector& OutWorld) const;
	// The reticle's ring: where the jet meets the work and how big its spot is there (cm), so the ring drawn
	// round it is the size of what the jet takes off (Sim/Workshop/FinePaint SpotRadius). False with no job hit.
	bool CursorSpot(FVector& OutAt, float& OutRadiusCm) const;
	// The cursor's turn off the holder's view: the owner's own, everyone else's as the holder says (the jets).
	FRotator CursorTurn() const;
	// The checks: the cursor moved onto a point in the world, as the mouse would (past the screen's edge,
	// the view turns), and the view settled back onto the part held up.
	void AimCursorAt(const FVector& Point);
	void SettleOnHeld();
	// Where what's carried would go down now (the orange square), for the carry check (DIPartCarryTest).
	const FDICarryPlace& CarrySquare() const { return Carry; }
	ADIEngineCrane* Pushing() const { return Crane; }
	// The torque wrench (the "spanner" in hand), on the owner's machine: its target, reading and LEDs,
	// and what its LCD shows (DITorqueTest reads them).
	const DeadIronWorkshop::TorqueWrench& Wrench() const { return Torque; }
	FString WrenchLcd() const;
	// Whether the wrench in hand has its LCD drawn (the model's Lcd socket found).
	bool WrenchLcdShown() const { return WrenchScreen != nullptr; }
	// Triangles its screen and LEDs draw (the test: a flat quad each, never letters).
	int32 WrenchLcdTriangles() const;
	// How many times it has beeped (the tests).
	int32 WrenchBeeps() const { return Beeps; }
	// How many ratchet clicks it has made while working a bolt (the tests).
	int32 WrenchClicks() const { return Clicks; }
	// Host: the part carried is put somewhere else (a truck's bed: Cargo/DICargoComponent), so these hands
	// let go of it without dropping it. Returns it, or null if nothing was carried.
	ADILoosePart* HostHandOver();

	// How far a hand or tool reaches (cm), and how near the host wants you to what you work (cm).
	static constexpr float Reach = 220.f;
	static constexpr float HeldReach = 300.f;   // (aiming over a part held up: HoldPose::MaxDist 240 to its middle)
	// How far off the spanner's highlights show bolts (cm).
	static constexpr float LightReach = 350.f;
	static constexpr float HostNear = 450.f;

	// Host: a job's result onto a part's finish as a whole (one of her parts, or a loose one): from the
	// sprayer's "that'll do", or the part's work map filling up. Given once for the same job until other
	// work is laid on it. False (OutText: why) if it won't go on.
	static bool HostFinishJob(UDITeardownComponent* T, FName Part, ADILoosePart* L, DeadIronWorkshop::Job& J, FString& OutText);

private:
	// (The plug check hands a new plug to the player as the parts book's delivery would: Docs/SparkPlugs.md.)
	friend class ADIPlugTest;

	friend class ADIRecceTest;   // (Severity/DIRecceTest: the guest's hands, as its keys would)
	friend class ADITorqueTest;  // (Workshop/DITorqueTest: sets the wrench straight to a bolt's torque)
	friend class ADIBoltTest;    // (Workshop/DIBoltTest: the same, and a part put in its hands)
	APawn* Pawn() const;
	APlayerController* LocalPC() const;

	// ---- replicated ----
	UPROPERTY(Replicated)
	EDIWorkTool InHand = EDIWorkTool::Hands;
	UPROPERTY(Replicated)
	TObjectPtr<ADILoosePart> Held;
	UPROPERTY(Replicated)
	TObjectPtr<ADIEngineCrane> Crane;
	// 0 nothing, 1 spraying colour or a coat, 2 blasting, 3 priming (everyone hears it, and every machine
	// draws it on the part: Workshop/DIWorkPaint).
	UPROPERTY(ReplicatedUsing = OnRep_Firing)
	uint8 Firing = 0;
	UFUNCTION()
	void OnRep_Firing();
	// Bodywork with the filler (the person, 14 Dec 2026: "the filling and sanding of panels need their own sound
	// effects and the tool in hand should change from a tub of filler to a sander"; "The sander should change the
	// colour of the filled parts and there should be lots of dust created"): 0 nothing, 1 spreading filler, 2 sanding
	// it. Everyone hears it (fill_spread_0, sand_0), sees the sander in hand while sanding, and sees its dust
	// (NS_DISandDust) at BodyAt, where the pad meets the panel, along BodyNormal.
	UPROPERTY(ReplicatedUsing = OnRep_Body)
	uint8 Body = 0;
	UPROPERTY(Replicated)
	FVector_NetQuantize BodyAt = FVector::ZeroVector;
	UPROPERTY(Replicated)
	FVector_NetQuantizeNormal BodyNormal = FVector::UpVector;
	UFUNCTION()
	void OnRep_Body();
	UFUNCTION(Server, Unreliable)
	void ServerSetBody(uint8 B, FVector_NetQuantize At, FVector_NetQuantizeNormal N);
	void SetBody(uint8 B, const FVector& At, const FVector& N);
	bool bBodyTicked = false;
	double BodySentAt = -1.0;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> BodyLoop;
	UPROPERTY(Transient)
	TObjectPtr<class UNiagaraComponent> SandDust;
	bool bDustTried = false;
	double DustQuiet = 1e9;
	float DustFloorZ = -1e9f;
	void TickDust(float Dt);
	// What the filler in hand is drawn as: the tub, or the sander once its panel wants sanding.
	void ShowBodyTool(bool bSanderOwn);
	// The impact wrench hammering a bolt (everyone hears it: impact_run_0, Tools/bench/make_air_sounds.py).
	UPROPERTY(ReplicatedUsing = OnRep_Hammer)
	bool bHammer = false;
	UFUNCTION()
	void OnRep_Hammer();
	bool bHammerTicked = false;
	void SetHammer(bool bOn);
	// The impact wrench's air, and why there is none (its hose, the compressor's switch, its tank): its pace
	// on air (the impact_wrench upgrade's "boltOut" boost), 0 without.
	float ImpactAir(FString& Why) const;
	// The share of a bolt's spec torque the impact wrench runs one in to: short of TorqueShort, so the torque
	// wrench pulls it up (the person, 0.13.0: "we need an actual impact wrench"; a real one runs nuts on, the
	// torque wrench torques them).
	static constexpr double ImpactRunIn = 0.7;
	// The jet's colour (the paint's, primer grey, the grit's), so everyone draws it right.
	UPROPERTY(Replicated)
	FColor JetColour = FColor(200, 180, 140);
	// What the jet is on (a loose part, or her with the part's name), so every machine paints the fine
	// mask on it (Workshop/DIWorkPaint) from the firing and aim it already has.
	UPROPERTY(Replicated)
	TObjectPtr<AActor> JetOn;
	UPROPERTY(Replicated)
	FName JetPart;

	// ---- the owner's machine ----
	struct FAim
	{
		FVector Eye = FVector::ZeroVector, Dir = FVector::ForwardVector;
		TWeakObjectPtr<UDITeardownComponent> Truck;
		FName Part;                  // on Truck
		TWeakObjectPtr<ADILoosePart> Loose;
		TWeakObjectPtr<ADIEngineCrane> AtCrane;
		double Dist = 0;
		int32 Wheel = -1;            // the jack: the wheel end nearest the line on Truck
	};
	FAim Aim;
	void LookAlong();
	// The owner's machine, each frame: LocalBody, then the jet stopped if no spray tool worked it this frame
	// (0.5.2: a blaster switched away from, or a menu opened, with the button down kept blasting for
	// everyone, its loop sounding for good).
	void Local(float Dt);
	void LocalBody(float Dt);
	bool bSprayTicked = false;
	void StopFiring();
	// bShared: one press that is both Work and Interact (the left mouse, the pad's A): on a hinged part a
	// click opens or shuts it (the person, 30 Nov 2026: "LClick should open and close doors, boot, bonnet"),
	// or lifts it off once its fixings are out (one click takes a thing, the next puts it down).
	void UseHands(float Dt, bool bUse, bool bUseHeld, bool bAltHeld, bool bE, bool bShared);
	void UseBolts(float Dt, bool bUse, bool bOutHeld, bool bInHeld);
	// The torque wrench (Sim/Workshop/TorqueWrench.h): its setting, this pull's reading, the LEDs left lit
	// a moment after it reaches the target, a slack bolt being pulled up again.
	DeadIronWorkshop::TorqueWrench Torque;
	float WrenchLitFor = 0.f;
	float TightenHeld = 0.f;
	int32 Beeps = 0;
	int32 Clicks = 0;
	float RatchetIn = 0.f;
	static constexpr float TightenTime = 0.6f;
	void WrenchBeep();
	// The ratchet clicking while the wrench works a bolt (the person, 30 Nov 2026: "a clear wrenching noise
	// when you are using the wrench"): a click every so often, slower and heavier as the reading nears the
	// target, at the bolt.
	void RatchetTick(float Dt, const FVector& At);
	// Its LCD and LEDs: text drawn at the model's Lcd, LedL and LedR sockets (Tools/tools: the wrench's
	// glass is left blank for this), on the owner's machine.
	UPROPERTY(Transient) TObjectPtr<class UDILcdScreen> WrenchScreen;
	TArray<int32> WrenchLeds;
	TWeakObjectPtr<UStaticMeshComponent> WrenchOn;
	void ShowWrench(float Dt);
	static constexpr float JackHold = 0.5f;   // the jack's handle held this long pumps; a tap takes it away
	void UseJack(float Dt, bool bUp, bool bDown, bool bE, bool bShared);
	float JackClickHeld = -1.f;   // the shared press at a jack let right down: a click takes it away, a hold pumps
	// A jack already set under her, worked from where they look at it: let down (right mouse), taken away once
	// down (a left tap, or E), pumped up (left held) with the jack in hand only (bHands: empty hands). The rate asked.
	float WorkSetJack(UDITeardownComponent* T, int32 Place, float Dt, bool bUp, bool bDown, bool bE, bool bShared, bool bHands);
	void SendPump(UDITeardownComponent* T, int32 Place, float Rate);
	// The set jack the look meets first (anywhere on its model), within MaxCm: false if none.
	bool SetJackSeen(double MaxCm, UDITeardownComponent*& OutT, int32& OutPlace, double& OutDist) const;
	// bHook: the hook key (H) pressed; bClick: left mouse (the pad's A), which hooks or unhooks when they
	// look at the hook (or what hangs on it) and lets go of the handle anywhere else; bLetGo: E alone or G.
	bool LooksAtHook(const FVector& Eye, const FVector& Dir) const;
	void UseCrane(bool bHook, bool bClick, bool bPumpHeld, bool bReleaseHeld, bool bLetGo);
	// The crane's pump handle and release button as last sent to the host; its strokes as last heard.
	bool CranePumpSent = false, CraneReleaseSent = false;
	float CranePumpFor = 0.f, CraneLetFor = 0.f;   // the wheel's last notch on the crane's handle still working it (s)
	int32 CraneStrokesHeard = 0;
	void UseSpray(float Dt, bool bFire, bool bE);
	// The body filler (Sim/Condition/Filler.h): held at a holed panel, fills then sands; sent to the host
	// a few times a second.
	void UseFiller(float Dt, bool bHeld);
	float FillHeld = 0.f;
	void SetTool(EDIWorkTool T);
	bool Pressed(const FKey& K) const;
	bool Down(const FKey& K) const;
	// The scrap skip's words for a loose part carried or looked at ("   Right mouse: scrap it (45p)"), its right
	// click passed on (Scrap/UDIScrapHands::ScrapLine). Empty: none.
	FString ScrapWords(ADILoosePart* L);

	// Bolt turning (held for the bolt's time).
	TWeakObjectPtr<UDITeardownComponent> BoltOn;
	FName BoltPart;
	int32 BoltI = -1;
	bool bBoltOut = true;
	float BoltHeld = 0.f;
	// The bolts the torque wrench or screwdriver can turn now, near you and in sight: lit on screen
	// (green to undo, amber to do back up, red: in but slack, to pull up), the one you point at bigger.
	struct FBoltLight
	{
		TWeakObjectPtr<UDITeardownComponent> Truck;
		FName Part;
		int32 Bolt = -1;
		bool bOut = false;
		bool bSlack = false;
		bool bBlocked = false;   // its tool's, but something comes off first (grey: Teardown::Blocked)
		bool bSeen = false;      // (a candidate's: in sight when last looked at)
	};
	TArray<FBoltLight> Lights;
	float LightsWait = 0.f;
	// (The person, build 26: a stutter while holding the spanner. Every fixing within reach was traced against
	// every part's triangles in one frame, 8 times a second. Now the list of fixings is made twice a second and
	// a few of them are looked at each frame, in turn; the rest keep what was last seen.)
	TArray<FBoltLight> LightCands;
	int32 LightNext = 0;
	static constexpr int32 LightTracesPerFrame = 6;
	FBoltLight Aimed;   // (Bolt -1: none)
	void FindBoltLights(float Dt);
	void DrawBoltLights(UCanvas* Canvas);
	// A ring on screen round a point (the bolts' hoops, the fit spot's): drawn bold, a dark edge under a bright
	// band (the person, 30 Nov 2026: "the highlighter hoop should be a bit bolder"), Share of it round.
	static void DrawHoop(UCanvas* Canvas, const FVector2D& Mid, float R, float Thick, const FLinearColor& Col, float Share = 1.f, int32 Sense = 1);

	// ---- the bolt being turned, as everyone sees it (Workshop/DIFallenBolt.h, DIBoltLook) ----
	// It turns with the tool and rises out of its hole as it is undone (sinks back as it is done up), as in
	// Dead Iron; done, the one undone drops to the ground (DITeardownComponent drops it on every machine).
	// The owner's machine draws its own from its keys and tells the host (ServerSetTurn) when it starts or
	// stops; the others draw it from Turn.
	UPROPERTY(Replicated)
	FDIBoltTurn Turn;
	UFUNCTION(Server, Reliable)
	void ServerSetTurn(const FDIBoltTurn& T);
	FDIBoltTurn TurnSent;
	// What this machine draws now, how long it has been turning, how far through (0..1).
	FDIBoltTurn TurnShown;
	float TurnFor = 0.f, TurnDone = 0.f;
	// (The owner: a bolt just finished stays drawn at the end of its turn until the host's word comes back.)
	FDIBoltTurn TurnLinger;
	float LingerFor = 0.f;
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> TurnHead;
	FVector TurnOut = FVector::UpVector;
	void ShowTurn(float Dt);

	// ---- the glow (M_FitGlow, Tools/ue_build_workshop.py): see-through, over a part ----
	// The person, 30 Nov 2026: "When we have a part in hand and walk to the car, when we are in a certain range
	// the location of the part should highlight to indicate to us that we can click to put it there." Carrying
	// a part within FitRange of its place on a truck, the place glows green, pulsing, the part's own shape where
	// it goes, with a hoop and "Left mouse: fit"; a click puts it on. And, as Dead Iron's guide, the part you
	// look at glows gold when it can come off now (empty hands), or with the torque wrench or screwdriver when
	// its fixings are that tool's. The owner's machine only.
	UPROPERTY(Transient)
	TObjectPtr<UStaticMeshComponent> Glow;
	UPROPERTY(Transient)
	TObjectPtr<class UMaterialInstanceDynamic> GlowMid;
	enum class EGlow : uint8 { None, OnPart, FitSpot };
	EGlow GlowNow = EGlow::None;
	// What this frame wants glowing (set while the keys are read, LocalBody), then drawn (ApplyGlow).
	EGlow GlowWant = EGlow::None;
	TWeakObjectPtr<UStaticMesh> GlowWantMesh;
	FTransform GlowWantAt;
	FVector FitSpotAt = FVector::ZeroVector;
	void WantGlow(EGlow What, UStaticMesh* Mesh, const FTransform& At);
	void ApplyGlow();
	// Where a carried part goes on (world), while it's within FitRange of it (the fit checks).
	TWeakObjectPtr<UDITeardownComponent> FitTo;
public:
	static constexpr float FitRange = 300.f;
	// The fit spot glowing now (on the owner's machine), and the truck it is on (the checks).
	bool FitSpotShown() const;
	UDITeardownComponent* FitTarget() const { return FitTo.Get(); }
	const UStaticMeshComponent* GlowMesh() const { return Glow; }
	bool PartGlowShown() const;
	// The bolt drawn turning on this machine (Bolt -1: none), how far through, and its model (the checks).
	const FDIBoltTurn& TurnDrawn() const { return TurnShown; }
	float TurnDrawnDone() const { return TurnDone; }
	const UStaticMeshComponent* TurnHeadMesh() const { return TurnHead; }
	// The way out of the hole of the bolt drawn turning (world), for the tests to see which way it turns.
	FVector TurnHeadOut() const { return TurnOut; }
	// The bolt the torque wrench or screwdriver points at now (the checks).
	int32 AimedBolt() const { return Aimed.Bolt; }
	// What the fixing pointed at is, as written just above its ring ("" for none): "Front right wheel: wheel
	// nut". (The person, 1 Dec 2026: "when you have wrench in hand and rollover a green highlight circle it
	// should say what it is right above the circle (remove this info from the tooltip)".)
	FString AimedBoltName() const;
	static FString FixingName(const DeadIronWorkshop::Place& P);
	// Whether the fixing pointed at (its tool in hand, the line within 8 cm of its ring) is worked though another
	// area's hands claim the look at Claimed cm: one no more than FixingLead nearer than the part's skin.
	bool FixingWins(float Claimed) const;
	static constexpr float FixingLead = 45.f;
	// How far behind the surface looked at a fixing's ring still counts as pointed at (cm): a bolt's head stands
	// on its part, a few centimetres past her body's skin at a panel's edge.
	static constexpr double RingBehind = 12.0;
	// The owner's machine: the part on a truck you look at now (null / None: none). The fault-finding board's
	// tests read it (Diagnosis/DIDiagnosisHands: a test tool held on one of her parts).
	UDITeardownComponent* AimedTruck() const { return Aim.Truck.Get(); }
	FName AimedPart() const { return Aim.Truck.IsValid() ? Aim.Part : NAME_None; }
private:
	// Carrying a part, as Torque Shed (walker.gd carry_reach) and as every held thing (Gear/DICarryPlace):
	// where it goes down is shown as a square on the floor, arm's length plus a reach ahead (or where you
	// look down at, near you), short of a wall; the mouse wheel (D-pad right / left) puts it further off
	// or nearer. Orange: it'll go there; red: something's in the way. Left mouse (or G) puts it down there,
	// unless left mouse fits it to a truck or hangs it on a hook.
	FDICarryPlace Carry;
	// Left mouse was used this frame (fitted, hung): not also a put-down.
	bool bWorkUsed = false;
	// Jack pumping asked for (sent on a change).
	float PumpSent = 0.f;

	// ---- the part held up to work on (every machine draws it; its holder's machine turns it) ----
	// How it is turned (relative to the holder, Sim/Workshop/HoldPose.h) and how far off, as its holder's
	// machine says (not back to the holder: it has its own).
	UPROPERTY(Replicated)
	FRotator HoldTurnRep = FRotator::ZeroRotator;
	UPROPERTY(Replicated)
	float HoldDistRep = 0.f;
	// Which way the hold faces in the world (HoldPose::DragYaw): looking about aims over the part, it doesn't
	// swing with the view until you turn right away.
	UPROPERTY(Replicated)
	float HoldYawRep = 0.f;
	FQuat HoldQ = FQuat::Identity;
	float HoldDist = 0.f;
	float HoldYaw = 0.f;
	TWeakObjectPtr<ADILoosePart> HoldFor;   // the part the pose was started for
	TWeakObjectPtr<ADILoosePart> PoseOn;    // the part drawn held up now
	float HoldSendWait = 0.f;
	// The right mouse held to turn it: the view as it was (the mouse's look turns the part, not the view).
	bool bTurning = false;
	FRotator TurnFrom = FRotator::ZeroRotator;
	void ShowHold(float Dt);
	// Its holder's view framed close on it while it is held up (narrower, focused on it, the shed soft
	// behind: HoldPose::FrameFov), eased back after.
	void FrameHold(float Dt);
	float FrameW = 0.f;
	float FrameBaseFov = 0.f;
	void TurnWithLook(bool bTurnHeld);
	// The work cursor: on while held up to work on (the mouse's look moves it, not the view), off after.
	void WorkCursor(bool bOn, float Dt);
	void MoveCursorBy(float Yaw, float Pitch);
	bool bCursor = false;
	TWeakObjectPtr<APlayerController> CursorPC;
	float CursorYaw = 0.f, CursorPitch = 0.f;
	float SettleLeft = 0.f;
	// Everyone else's: the holder's cursor, as last said (eased).
	UPROPERTY(Replicated)
	FVector2D HoldCursorRep = FVector2D::ZeroVector;
	FVector2D CursorShown = FVector2D::ZeroVector;
	// The gun in hand nudged out of the way and turned to the cursor (HoldPose::GunAside).
	void PoseGun(float W);
	// The spray job and what it's on.
	TUniquePtr<FDISprayJob> Job;
	TWeakObjectPtr<UDITeardownComponent> JobTruck;
	TWeakObjectPtr<ADILoosePart> JobLoose;
	float JobEndIn = -1.f;
	int32 Colour = 0, FinishIdx = 0, CoatIdx = -1;
	DeadIronWorkshop::Job WantJob() const;
	void SendJob();
	// What the job has laid since last sent, to the host (a few times a second, and when it stops).
	float WorkWait = 0.f;
	void SendWork(bool bAll);
	// What's on screen.
	FString Prompt, Said;
	double SaidUntil = 0;
	void Say(const FString& S, float For = 3.f);
	FDelegateHandle HudHandle;
	void DrawHud(AHUD* Hud, UCanvas* Canvas);

	// ---- host ----
	TWeakObjectPtr<UDITeardownComponent> PumpOn;
	int32 PumpWheel = -1;
	float PumpRate = 0.f;
	float PumpClock = 0.f;
	bool bKitBound = false; // (listening for the kit's key 1)
	bool HostNearTo(const FVector& At) const;
	bool HostNearTruck(UDITeardownComponent* T, FName Part) const;

	UFUNCTION(Server, Reliable)
	void ServerSetTool(EDIWorkTool T);
	UFUNCTION(Server, Reliable)
	void ServerTakeOff(UDITeardownComponent* T, FName Part);
	UFUNCTION(Server, Reliable)
	void ServerPickUp(ADILoosePart* L);
	UFUNCTION(Server, Reliable)
	void ServerDrop();
	// Put down where the square shows: its bottom's middle at At, turned Yaw.
	UFUNCTION(Server, Reliable)
	void ServerPutDown(FVector_NetQuantize10 At, float Yaw);
	UFUNCTION(Server, Reliable)
	void ServerFit(UDITeardownComponent* T, FName Into);
	UFUNCTION(Server, Reliable)
	void ServerSetOpen(UDITeardownComponent* T, FName Part, bool bOpen);
	UFUNCTION(Server, Reliable)
	void ServerSetCabUp(UDITeardownComponent* T, bool bUp);
	UFUNCTION(Server, Reliable)
	void ServerTurnBolt(UDITeardownComponent* T, FName Part, int32 Bolt, bool bOut, float Nm);
	// A slack bolt pulled up to Nm with the torque wrench.
	UFUNCTION(Server, Reliable)
	void ServerTighten(UDITeardownComponent* T, FName Part, int32 Bolt, float Nm);
	UFUNCTION(Server, Reliable)
	void ServerJack(UDITeardownComponent* T, int32 Wheel, bool bOn);
	UFUNCTION(Server, Reliable)
	void ServerPump(UDITeardownComponent* T, int32 Wheel, float Rate);
	UFUNCTION(Server, Reliable)
	void ServerFill(UDITeardownComponent* T, FName Part, ADILoosePart* L, float HeldFor);
	UFUNCTION(Server, Reliable)
	void ServerPush(ADIEngineCrane* C);
	UFUNCTION(Server, Reliable)
	void ServerLetGo();
	UFUNCTION(Server, Reliable)
	void ServerCraneControls(bool bPump, bool bRelease);
	UFUNCTION(Server, Reliable)
	void ServerHook(UDITeardownComponent* T, FName Part, ADILoosePart* L);
	UFUNCTION(Server, Reliable)
	void ServerUnhook(UDITeardownComponent* FitInto);
	UFUNCTION(Server, Reliable)
	void ServerApplyJob(UDITeardownComponent* T, FName Part, ADILoosePart* L, uint8 Act, int32 InColour, FName InFinish, float Quality, float Runs);
	UFUNCTION(Server, Reliable)
	void ServerWork(UDITeardownComponent* T, FName Part, ADILoosePart* L, uint8 Act, int32 InColour, FName InFinish, float Quality, float Runs,
		const TArray<uint16>& Idx, const TArray<uint8>& Amt);
	UFUNCTION(Server, Reliable)
	void ServerSetFiring(uint8 F);
	UFUNCTION(Server, Reliable)
	void ServerSetHammer(bool bOn);
	UFUNCTION(Server, Reliable)
	void ServerSetJetColour(FColor C);
	UFUNCTION(Server, Reliable)
	void ServerSetJetOn(AActor* On, FName Part);
	// The part held up to work on: how it is turned and how far off, from its holder's machine.
	UFUNCTION(Server, Unreliable)
	void ServerHoldPose(FRotator InTurn, float InDist, float InYaw, FVector2D InCursor);
	UFUNCTION(Client, Reliable)
	void ClientSay(const FString& S);

	// ---- sounds (every machine) ----
	enum class ESound : uint8 { Ratchet, Clink, Drop, Pump, Hook, BlastOn, BlastOff, JackStroke, JackCreak, JackLower, Beep, Crack, Impact };
	int32 JackStrokes = 0;
	UFUNCTION(NetMulticast, Unreliable)
	void MulticastSound(uint8 Which, FVector_NetQuantize At);
	void HostSound(ESound S, const FVector& At);
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> Loop;
	UPROPERTY(Transient)
	TObjectPtr<UAudioComponent> HammerLoop;
	static USoundBase* SoundOf(const TCHAR* Name);
};
