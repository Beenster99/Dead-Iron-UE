// The blast room and the paint room behind the shed's back wall (Docs/Rooms.md), in the world, on every
// machine. Each room is found by its marker (a TargetPoint tagged DIRoomBlast or DIRoomPaint, placed with
// the rooms by Tools/shed/ue_shed.py from Data/Rooms/layout_rooms.json); its inside, doorway and hooks
// come from Data/Rooms/rooms.json (Sim/Rooms) in that marker's frame.
//
//   Hooks: a part off a truck (ADILoosePart) hangs on a hook of the wire across the room or of the rail
//          on its back wall. What's on which hook is the loose parts' own (replicated), so every machine
//          knows; the host checks the rules (Sim/Rooms Hangers) and hangs it. A hung part can be turned
//          on its hook, an eighth of a turn at a time, to get at its back and edges.
//   Air:   the dust from blasting and the overspray from spraying, stepped on every machine from who is
//          firing in each room, drawn as a haze (ADIRoomHaze); the host's is the one a coat is judged in.
//   Jobs:  the host asks the rooms how a coat or a blast done there comes out (Sim/Rooms Adjust): a booth's
//          finish in its own room, grit in a coat sprayed in dusty air, no grit in the paint room.
//   Jets:  every machine draws every firing tool's jet (ADIJetFx: grit, dust, droplets, mist).
//
// -DIRoomsTest runs the rooms' hands-off check (Rooms/DIRoomsTest.h).
#pragma once

#include "CoreMinimal.h"
#include "Sim/Rooms/Rooms.h"
#include "Subsystems/WorldSubsystem.h"
#include "DIRoomsSubsystem.generated.h"

class ADIJetFx;
class ADILoosePart;
class ADIRoomHaze;
class UDIWorkshopHands;

USTRUCT()
struct FDIRoomInWorld
{
	GENERATED_BODY()
	DeadIronRooms::Room Room;
	FTransform Frame;             // the marker's
	DeadIronRooms::Air Air;
	int32 Blasting = 0, Spraying = 0;
	UPROPERTY()
	TObjectPtr<ADIRoomHaze> Haze;
};

UCLASS()
class UDIRoomsSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static UDIRoomsSubsystem* Get(const UObject* WorldContext);

	virtual void OnWorldBeginPlay(UWorld& InWorld) override;
	virtual void Deinitialize() override;
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool DoesSupportWorldType(const EWorldType::Type WorldType) const override;

	int32 Num() const { return Rooms.Num(); }
	const FDIRoomInWorld* RoomOf(int32 I) const { return Rooms.IsValidIndex(I) ? &Rooms[I] : nullptr; }
	// Which room a point is in (-1: none), and its kind.
	int32 RoomAt(const FVector& World) const;
	DeadIronRooms::ERoom KindAt(const FVector& World) const;

	// A room's hook in the world: where a hung part's top goes, and the way it faces.
	bool HookWorld(int32 Room, int32 Hook, FVector& OutAt, FVector& OutOut) const;
	// The hook nearest a line of sight (world) within reach: false if none. bFree: only empty ones.
	bool HookAlong(const FVector& Eye, const FVector& Dir, bool bFree, int32& OutRoom, int32& OutHook) const;
	// What's on a room's hooks now (from the loose parts), as the rules see it.
	DeadIronRooms::Hangers HangersOf(int32 Room) const;
	// "" or why L can't go on that hook.
	FString HangRefusal(const ADILoosePart* L, int32 Room, int32 Hook) const;
	// Where L hangs on that hook, turned Turn eighths.
	FTransform HangTransform(const ADILoosePart* L, int32 Room, int32 Hook, uint8 Turn) const;
	// Host: hangs it (false and why if it won't go), turns a hung part.
	bool HostHang(ADILoosePart* L, int32 Room, int32 Hook, FString& OutWhy);
	void HostTurn(ADILoosePart* L, int32 By);

	// Host: a coat or a blast on a part at World as the room it's done in has it. False (and why) if it
	// doesn't belong there; OutNote says the room's part in it ("in the paint booth"), or is empty.
	bool HostAdjustJob(const FVector& World, DeadIronWorkshop::Job& J, FString& OutWhy, FString& OutNote) const;

	// Someone firing at World this frame (0 nothing, 1 spraying, 2 blasting): the hands, or a test.
	void NoteFiring(const FVector& World, uint8 Firing);
	// For the gauge: the air where you are (0 .. 1).
	double DustAt(const FVector& World) const;

private:
	UPROPERTY()
	TArray<FDIRoomInWorld> Rooms;
	// Each firing tool's jet (the actors are the world's; these only find them again).
	TMap<TWeakObjectPtr<UDIWorkshopHands>, TWeakObjectPtr<ADIJetFx>> Jets;
	FDelegateHandle HudHandle;
	void DrawGauge(class AHUD* Hud, class UCanvas* Canvas);
	bool bLooked = false;
	double LookAgainIn = 0;
	void Find();
	void FeedJets(float Dt);
};
