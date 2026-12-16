#include "Radio/DIRadioState.h"

#include "Engine/World.h"
#include "EngineUtils.h"
#include "Net/UnrealNetwork.h"

ADIRadioState::ADIRadioState()
{
	PrimaryActorTick.bCanEverTick = false;
	bReplicates = true;
	bAlwaysRelevant = true;
	SetNetUpdateFrequency(4.f);
}

void ADIRadioState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
	Super::GetLifetimeReplicatedProps(OutLifetimeProps);
	DOREPLIFETIME(ADIRadioState, CallList);
	DOREPLIFETIME(ADIRadioState, HeardCount);
	DOREPLIFETIME(ADIRadioState, JobList);
	DOREPLIFETIME(ADIRadioState, MarkList);
	DOREPLIFETIME(ADIRadioState, Line);
	DOREPLIFETIME(ADIRadioState, bLineBusy);
}

ADIRadioState* ADIRadioState::Find(const UObject* WorldContext)
{
	UWorld* W = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!W) return nullptr;
	for (TActorIterator<ADIRadioState> It(W); It; ++It) return *It;
	return nullptr;
}

const FDIRadioJob* ADIRadioState::Job(int32 Deal) const
{
	for (const FDIRadioJob& J : JobList)
		if (J.Deal == Deal) return &J;
	return nullptr;
}

void ADIRadioState::CallsAbout(int32 Deal, TArray<const FDIRadioCall*>& Out) const
{
	Out.Reset();
	for (const FDIRadioCall& C : CallList)
		if (C.Deal == Deal) Out.Add(&C);
}

void ADIRadioState::Changed()
{
	++Ver;
	OnChanged.Broadcast();
}

void ADIRadioState::HostHear(const FDIRadioCall& Call)
{
	CallList.Add(Call);
	if (CallList.Num() > MostCalls) CallList.RemoveAt(0, CallList.Num() - MostCalls);
	SeenCalls = ++HeardCount;
	Changed();
	OnHeard.Broadcast(Call);
}

void ADIRadioState::HostSetJobs(const TArray<FDIRadioJob>& Jobs)
{
	// (Only when something changed: the array replicates whole.)
	bool bSame = Jobs.Num() == JobList.Num();
	for (int32 I = 0; bSame && I < Jobs.Num(); ++I)
	{
		const FDIRadioJob &A = Jobs[I], &B = JobList[I];
		bSame = A.Deal == B.Deal && A.Contract == B.Contract && A.bTaken == B.bTaken && A.bPlaceKnown == B.bPlaceKnown && A.CallBacks == B.CallBacks &&
			A.Bearings == B.Bearings && A.Pay == B.Pay && A.Title == B.Title && A.Survey == B.Survey;
	}
	if (bSame) return;
	JobList = Jobs;
	Changed();
}

void ADIRadioState::HostForget(int32 Deal)
{
	if (CallList.RemoveAll([Deal](const FDIRadioCall& C) { return C.Deal == Deal; }) > 0) Changed();
}

void ADIRadioState::HostPencil(float X, float Z, float Near)
{
	const int32 Was = MarkList.Num();
	MarkList.RemoveAll([X, Z, Near](const FDIPencilMark& M) { return FMath::Square(M.X - X) + FMath::Square(M.Z - Z) < Near * Near; });
	if (MarkList.Num() == Was)
	{
		FDIPencilMark M;
		M.X = X;
		M.Z = Z;
		MarkList.Add(M);
		if (MarkList.Num() > MostMarks) MarkList.RemoveAt(0);
	}
	Changed();
}

void ADIRadioState::OnRep_Calls()
{
	// (A client: each call that arrived since last time is news.)
	// (The first arrival is the game so far, not news.)
	const int32 New = SeenCalls == 0 ? 0 : FMath::Clamp(HeardCount - SeenCalls, 0, CallList.Num());
	SeenCalls = FMath::Max(HeardCount, 1);
	Changed();
	for (int32 I = CallList.Num() - New; I < CallList.Num(); ++I) OnHeard.Broadcast(CallList[I]);
}

void ADIRadioState::OnRep_Any() { Changed(); }
