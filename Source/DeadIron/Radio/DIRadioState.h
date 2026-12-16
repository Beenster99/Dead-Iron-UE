// What every machine knows of the CB and the director's work (Docs/Director.md): the calls heard (who,
// what they said, the wedge each puts her in), the director's live jobs (a board card's place, a found
// truck's true place) and the team's pencil marks on the paper map. One per world, spawned by the host's
// UDIDirectorSubsystem and replicated to everyone; the paper map (Chart/SDIChart) and the CB's hands
// (Radio/DIRadioHands) read it.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIRadioState.generated.h"

// A wedge on the map (Sim/Radio/CallIn.h Wedge): sim metres, degrees from north clockwise.
USTRUCT()
struct FDIRadioWedge
{
	GENERATED_BODY()
	UPROPERTY() float FromX = 0.f;
	UPROPERTY() float FromZ = 0.f;
	UPROPERTY() float BearingMin = 0.f;
	UPROPERTY() float BearingMax = 0.f;
	UPROPERTY() float DistMin = 0.f;
	UPROPERTY() float DistMax = 0.f;
};

// One thing heard on the CB.
USTRUCT()
struct FDIRadioCall
{
	GENERATED_BODY()
	UPROPERTY() int32 Deal = 0;        // the director's deal it is about
	UPROPERTY() int32 Contract = 0;    // its contract
	UPROPERTY() FString Caller;
	UPROPERTY() FString Text;
	UPROPERTY() FString Title;
	UPROPERTY() FDIRadioWedge W;
	UPROPERTY() int32 Clue = 0;        // 0 the call-in, 1.. a call back, -1 a cab's bearing
	UPROPERTY() float Heard = 0.f;     // game hours on the clock when it was heard
	UPROPERTY() bool bDespatch = false;   // Despatch passing a job on to a cab out on the estate (her voice, not the caller's)
};

// One of the director's live jobs, as the map and the radio list show it.
USTRUCT()
struct FDIRadioJob
{
	GENERATED_BODY()
	UPROPERTY() int32 Deal = 0;
	UPROPERTY() int32 Contract = 0;
	UPROPERTY() uint8 Source = 0;      // DeadIronDirector::Source: 0 board, 1 CB, 2 Despatch's call to a cab
	UPROPERTY() FString Type;
	UPROPERTY() FString Title;         // "Jump start: Morag at the hill farm"
	UPROPERTY() FString Place;         // a board card's place, by name
	UPROPERTY() bool bPlaceKnown = false;   // X, Z are hers (a board card, or she's been found)
	UPROPERTY() float X = 0.f;
	UPROPERTY() float Z = 0.f;
	UPROPERTY() bool bTaken = false;
	UPROPERTY() int32 CallBacks = 0;
	UPROPERTY() int32 Bearings = 0;
	UPROPERTY() int32 Pay = 0;
	UPROPERTY() FString Survey;        // a wreck's survey so far ("12/48 surveyed, 600 to 1,900 pounds"), "" for none
};

USTRUCT()
struct FDIPencilMark
{
	GENERATED_BODY()
	UPROPERTY() float X = 0.f;
	UPROPERTY() float Z = 0.f;
};

UCLASS(NotPlaceable)
class ADIRadioState : public AActor
{
	GENERATED_BODY()

public:
	ADIRadioState();
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	static ADIRadioState* Find(const UObject* WorldContext);

	// Everyone: newest last.
	const TArray<FDIRadioCall>& Calls() const { return CallList; }
	const TArray<FDIRadioJob>& Jobs() const { return JobList; }
	const TArray<FDIPencilMark>& Marks() const { return MarkList; }
	const FDIRadioJob* Job(int32 Deal) const;
	// The calls about one job, oldest first.
	void CallsAbout(int32 Deal, TArray<const FDIRadioCall*>& Out) const;
	// Bumped on every change (the panels redraw when it moves).
	int32 Version() const { return Ver; }
	// The team's line to Despatch (Radio/DIDespatcher, on the host): 0 not set up on the host's PC, 1 on the
	// air, 2 off the air (the session's credits spent); and whether someone is on the channel now.
	uint8 LineState() const { return Line; }
	bool LineBusy() const { return bLineBusy; }

	// Host.
	void HostHear(const FDIRadioCall& Call);
	void HostSetJobs(const TArray<FDIRadioJob>& Jobs);
	void HostForget(int32 Deal);
	// A pencil mark at a place, or rubbed out if there's one within Near m. At most MostMarks.
	void HostPencil(float X, float Z, float Near);
	void HostRubOutAll() { MarkList.Reset(); Changed(); }
	void HostSetLine(uint8 State, bool bBusy)
	{
		Line = State;
		bLineBusy = bBusy;
	}

	static constexpr int32 MostCalls = 60;
	static constexpr int32 MostMarks = 24;

	// Everyone: when anything here changes (on a client when it arrives).
	FSimpleMulticastDelegate OnChanged;
	// Everyone: a new call heard (the hands say so on screen to whoever is at a set).
	DECLARE_MULTICAST_DELEGATE_OneParam(FOnHeard, const FDIRadioCall&);
	FOnHeard OnHeard;

private:
	UPROPERTY(ReplicatedUsing = OnRep_Calls) TArray<FDIRadioCall> CallList;
	// How many calls have ever been heard (the list keeps only the last MostCalls).
	UPROPERTY(Replicated) int32 HeardCount = 0;
	UPROPERTY(ReplicatedUsing = OnRep_Any) TArray<FDIRadioJob> JobList;
	UPROPERTY(ReplicatedUsing = OnRep_Any) TArray<FDIPencilMark> MarkList;
	UPROPERTY(Replicated) uint8 Line = 0;
	UPROPERTY(Replicated) bool bLineBusy = false;
	int32 Ver = 0;
	int32 SeenCalls = 0;

	UFUNCTION() void OnRep_Calls();
	UFUNCTION() void OnRep_Any();
	void Changed();
};
