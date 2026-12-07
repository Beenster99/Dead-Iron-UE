// A player's paper map and CB (Docs/Director.md): added to every player controller by the host's
// UDIDirectorSubsystem, so it is with the player on foot and in a seat alike.
//
// The owner's machine: the Map key (M, or the pad's D-pad down on foot; rebindable in Settings > Key
// bindings) opens the paper map (Chart/SDIChart), with the CB beside it while they are at a set (in any
// cab, or by the shed's set by the noticeboard). At the shed's set, looking at it, Interact opens it too.
// A call heard while at a set comes up on the prompt band for a few seconds.
// What is picked on the panel goes to the host (call back, take a bearing, answer and take the job, a
// pencil mark), which checks it and says back what happened.
// Holding the talk key (Caps Lock) at a set talks to the despatcher (Radio/DIDespatcher, Docs/Despatcher.md):
// the question goes to the host, which says back the job's fact sheet for her answer.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Radio/DIDespatcher.h"
#include "DIRadioHands.generated.h"

class APlayerController;
class USoundWaveProcedural;
class APawn;
class ADIRadioState;
struct FDIRadioCall;

UCLASS(ClassGroup = (DeadIron))
class UDIRadioHands : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIRadioHands();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type Reason) override;
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* ThisTickFunction) override;

	static UDIRadioHands* Of(const APlayerController* PC);

	// The owner's machine.
	void OpenChart();
	void CloseChart();
	bool IsChartUp() const;
	// Whether they are at a CB now (in a cab, or by the shed's set).
	bool AtSet() const;
	bool InCabAway() const;
	APawn* Pawn() const;
	// The panel's buttons.
	void CallBack(int32 Deal) { ServerCallBack(Deal); }
	void Bearing(int32 Deal) { ServerBearing(Deal); }
	void Take(int32 Deal) { ServerTake(Deal); }
	void Pencil(float X, float Z) { ServerPencil(X, Z); }
	// The last thing the host said back (the panel shows it).
	const FString& LastSaid() const { return Said; }
	// The despatcher's (the owner's machine): a line on the prompt band for a while, a question heard to
	// send to the host, and her voice kept until it has played.
	void Show(const FString& Line, float Seconds);
	void Ask(const FString& Question, bool bCaller) { ServerAsk(Question, bCaller); }
	void KeepVoice(USoundWaveProcedural* Voice);

private:
	APlayerController* LocalPC() const;
	TWeakObjectPtr<ADIRadioState> Bound;
	FDelegateHandle HeardHandle;
	FString Toast;
	float ToastLeft = 0.f;
	FString Said;
	TSharedPtr<class SDIChart> Panel;
	TUniquePtr<FDIDespatcher> Despatch;
	UPROPERTY(Transient) TArray<TObjectPtr<USoundWaveProcedural>> Voices;
	void Heard(const FDIRadioCall& C);

	UFUNCTION(Server, Reliable) void ServerCallBack(int32 Deal);
	UFUNCTION(Server, Reliable) void ServerBearing(int32 Deal);
	UFUNCTION(Server, Reliable) void ServerTake(int32 Deal);
	UFUNCTION(Server, Reliable) void ServerPencil(float X, float Z);
	UFUNCTION(Client, Reliable) void ClientSay(const FString& S);
	UFUNCTION(Server, Reliable) void ServerAsk(const FString& Question, bool bCaller);
	UFUNCTION(Client, Reliable) void ClientDespatch(const FString& Question, bool bCaller, const FString& System, const FString& Turn, const FString& SheetText, const FString& Scripted, const FString& Caller, float Weak);
};
