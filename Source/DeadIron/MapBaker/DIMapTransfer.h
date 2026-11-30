// A HOSTED MAP REACHING A FRIEND (map baker M4, Docs/MapBaker.md "Hosting"). A friend who joins a game on a
// map the host made arrives in /Game/Maps/Baked not knowing which map it is. ADIBakedGround replicates the
// host's map (id, name, fingerprint, size); this component on each player's controller then
//   - finds the map already on the joiner's PC (the same fingerprint, under its id or one it was fetched as), or
//   - fetches it from the host over the game connection (it works wherever joining works: router, friend
//     code), 16 KB at a time, writes it into Saved/Maps, and checks the fingerprint;
// and joins again, now with the map chosen, so everything on the joiner reads the right map from the start.
// A map fetched under an id the joiner already uses for a different map is kept as <id>-<fingerprint>.
#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "DIMapTransfer.generated.h"

UCLASS()
class DEADIRON_API UDIMapTransfer : public UActorComponent
{
	GENERATED_BODY()

public:
	UDIMapTransfer();

	/** The joiner: the host's map is this (ADIBakedGround's replicated map). */
	void HostMapIs(const FString& Id, const FString& Name, const FString& Fingerprint, int64 Bytes);

	/** The host: a map packed for sending (Sim/Map/MapTransfer), made once. */
	static TSharedPtr<TArray<uint8>> HostBlob(const struct FDIMapInfo& M);

	/** What the joiner's screen says while it waits ("" when nothing is happening). */
	static FString StatusLine();

	static constexpr int32 PieceBytes = 16 * 1024;
	// Pieces asked for at once: each 16 KB piece is ~16 reliable bunches, and a channel holds 256 unacked.
	static constexpr int32 Window = 4;

protected:
	UFUNCTION(Server, Reliable)
	void ServerWant(int64 Offset, int32 Pieces, const FString& Fingerprint);
	UFUNCTION(Client, Reliable)
	void ClientPiece(int64 Offset, const TArray<uint8>& Bytes);
	UFUNCTION(Client, Reliable)
	void ClientRefused(const FString& Why);

private:
	void AskMore();
	void Finish();
	void Rejoin(const FString& Id);

	FString Id, Name, Fingerprint;
	int64 Total = 0, Got = 0, Asked = 0;
	TArray<uint8> Blob;
	bool bFetching = false;
};
