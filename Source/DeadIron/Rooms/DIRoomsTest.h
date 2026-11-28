// The blast and paint rooms' hands-off check (Docs/Rooms.md), run by Tools/rooms_test.ps1:
//
//   -DIRoomsTest     on the Yard (solo, listen server): finds both rooms; orders a truck at the noticeboard and takes a
//                    rusty panel off her; hangs it on the blast room's wire; blasts it all over to bare metal the way a
//                    player does (the workshop's own spray job, swept across it at the sweet spot, the
//                    part turned on its hook to get its edges and back), drawing the jet; checks the dust
//                    rose and the frame rate held; moves it to the paint room's wire; is refused grit
//                    there; primes it and paints it; checks each coat landed with the booth's finish.
//
// Logs "DI TEST PASS rooms:<step>" / "DI TEST FAILED rooms:<step>: why" and quits. Screenshots
// rooms_blast.png and rooms_paint.png (Saved/Screenshots) are taken mid-job.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "Sim/Workshop/Finish.h"
#include "DIRoomsTest.generated.h"

class ADIJetFx;
class ADILoosePart;
class FDISprayJob;

UCLASS(NotPlaceable, Transient)
class ADIRoomsTest : public AActor
{
	GENERATED_BODY()

public:
	ADIRoomsTest();
	~ADIRoomsTest();
	virtual void Tick(float DeltaSeconds) override;
	static void StartIfAsked(UWorld* World);

private:
	int32 Step = 0;
	double Age = 0, InStep = 0;
	bool bDone = false;
	UPROPERTY()
	TObjectPtr<ADILoosePart> Part;
	UPROPERTY()
	TObjectPtr<ADIJetFx> Fx;
	int32 BlastRoom = -1, PaintRoom = -1;
	// The job being swept.
	TUniquePtr<FDISprayJob> Job;
	DeadIronWorkshop::EAct Act = DeadIronWorkshop::EAct::Blast;
	double Sweep = 0;            // seconds into this face's sweep
	int32 Face = 0;              // turns done
	bool bShot = false;
	bool bOrdered = false;
	int32 MostStreaks = 0, MostPuffs = 0;
	double FrameSum = 0, FrameWorst = 0;
	int32 Frames = 0;
	double DustMost = 0;

	void Pass(const FString& S);
	void Fail(const FString& S, const FString& Why);
	void Next() { ++Step; InStep = 0; }
	bool StartJob(DeadIronWorkshop::EAct A);
	// One frame of the sweep; true when the job's done (sent and applied).
	bool SweepJob(float Dt, const FString& Name);
	bool HangIn(int32 Room);
};
