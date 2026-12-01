// What the fault-finding board draws (Docs/Diagnosis.md "The flow chart on the board"): a truck's card laid
// out as a flow chart (Sim/Diagnosis/Flow), with the words round it. Made by UDIDiagnosisSubsystem::SheetOf;
// drawn by SDIFlowChart on the whiteboard (Diagnosis/DIDiagnosisBoardView) and in the panel up close.
#pragma once

#include "CoreMinimal.h"
#include "Sim/Diagnosis/Flow.h"

struct FDIFlowSheet
{
	DeadIronDiagnosis::Flow Flow;
	FString Head;      // "FAULT FINDING" (the board) or "JOB CARD" (the clipboard)
	FString Bay;       // the board's drop-down ("BAY 2"); empty on the clipboard
	FString Title;     // the truck and what she does ("THE RANGER: WON'T START")
	FString Message;   // when there's no chart yet: what to do (no truck in the bay, pick what she does)
	DeadIronDiagnosis::ManualRef Manual;   // her manual's page for the fault found (Page -1: none)
	std::string Fault; // the fault found (or the likeliest), empty when none
};
