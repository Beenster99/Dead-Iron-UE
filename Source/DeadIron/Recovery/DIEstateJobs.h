// The three recovery jobs on the estate (Docs/Recovery.md, "On the estate"): Data/Recovery/estate_jobs.json
// (where each truck is left and where she counts as recovered, at the spots agreed with the map: a peat
// bog beside the ford track, a truck over the edge of a hill track north of the yard, a dead truck on the
// slope of the high hill to the south-west) and Data/Recovery/estate_posts.json (winch posts set there).
//
// Not placed in the level: UDIRecoverySubsystem stands one on every machine when the world has an
// ADIEstate. Once the estate's ground (and its trees, ADIFoliage) have loaded it draws the posts, tells
// the recovery world where the posts are and which trees near each job a hook or strap can go round
// (in the same order on every machine), and the host stands the jobs' trucks.
#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "DIEstateJobs.generated.h"

class UInstancedStaticMeshComponent;

UCLASS(NotPlaceable)
class ADIEstateJobs : public AActor
{
	GENERATED_BODY()

public:
	ADIEstateJobs();
	virtual void Tick(float DeltaSeconds) override;

	// The files come from the current map's map.json "extra" (posts, jobs): the estate's are
	// Data/Recovery/estate_posts.json and estate_jobs.json (FDIMaps::ExtraFile).

private:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> Posts;

	float Waited = 0.f;
	void Place(bool bTrees);
};
