#include "MapBaker/DIMapTransfer.h"

#include "Dom/JsonObject.h"
#include "Engine/NetConnection.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "Map/DIMaps.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"
#include "Sim/Map/MapPack.h"
#include "Sim/Map/MapTransfer.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIMapTransfer, Log, All);

namespace
{
FString& Status()
{
	static FString S;
	return S;
}

// The host's blobs, by fingerprint (built once, on the first joiner's ask).
TMap<FString, TSharedPtr<TArray<uint8>>>& Blobs()
{
	static TMap<FString, TSharedPtr<TArray<uint8>>> B;
	return B;
}

FString Fp(const FString& Dir) { return UTF8_TO_TCHAR(DeadIronSim::MapPack::Fingerprint(TCHAR_TO_UTF8(*Dir)).c_str()); }
} // namespace

UDIMapTransfer::UDIMapTransfer()
{
	SetIsReplicatedByDefault(true);
}

FString UDIMapTransfer::StatusLine() { return Status(); }

TSharedPtr<TArray<uint8>> UDIMapTransfer::HostBlob(const FDIMapInfo& M)
{
	const FString F = FDIMaps::FingerprintOf(M);
	TSharedPtr<TArray<uint8>>& B = Blobs().FindOrAdd(F);
	if (!B.IsValid())
	{
		std::string Err;
		const std::vector<uint8_t> V = DeadIronSim::PackMapFolder(TCHAR_TO_UTF8(*M.Dir), &Err);
		B = MakeShared<TArray<uint8>>(V.data(), int32(V.size()));
		UE_LOG(LogDIMapTransfer, Log, TEXT("map transfer: %s packed for joiners, %d bytes%s"), *M.Id, B->Num(), Err.empty() ? TEXT("") : *(TEXT(" (") + FString(UTF8_TO_TCHAR(Err.c_str())) + TEXT(")")));
	}
	return B;
}

void UDIMapTransfer::HostMapIs(const FString& InId, const FString& InName, const FString& InFp, int64 Bytes)
{
	if (bFetching || InId.IsEmpty()) return;
	// Already playing it (this is the second joining, or the map was here all along and chosen).
	if (const FDIMapInfo* Now = FDIMaps::Find(FDIMaps::BakedMap()))
		if (Now->bBaked && FDIMaps::FingerprintOf(*Now) == InFp)
		{
			Status().Reset();
			return;
		}
	if (const FDIMapInfo* Have = FDIMaps::FindBaked(InId, InFp))
	{
		UE_LOG(LogDIMapTransfer, Log, TEXT("map transfer: the host's %s is here as %s"), *InId, *Have->Id);
		Rejoin(Have->Id);
		return;
	}
	Id = InId;
	Name = InName;
	Fingerprint = InFp;
	Total = Bytes;
	Got = Asked = 0;
	if (Total <= 0 || Total > (int64(2) << 30))
	{
		Status() = TEXT("The host's map is too big to fetch");
		return;
	}
	Blob.SetNumUninitialized(int32(Total));
	bFetching = true;
	UE_LOG(LogDIMapTransfer, Log, TEXT("map transfer: fetching %s (%s, %lld bytes) from the host"), *Name, *Fingerprint, Total);
	AskMore();
}

void UDIMapTransfer::AskMore()
{
	if (Asked >= Total) return;
	const int32 Pieces = Window;
	ServerWant(Asked, Pieces, Fingerprint);
	Asked = FMath::Min(Total, Asked + int64(Pieces) * PieceBytes);
	Status() = FString::Printf(TEXT("Fetching %s from the host: %.0f%% of %.0f MB"), *Name, 100.0 * Got / FMath::Max<int64>(1, Total), Total / 1e6);
}

void UDIMapTransfer::ServerWant_Implementation(int64 Offset, int32 Pieces, const FString& InFp)
{
	// The host: the pack this world plays, if it's the one asked for.
	const FDIMapInfo* M = FDIMaps::ForWorld(this);
	if (!M || !M->bBaked || FDIMaps::FingerprintOf(*M) != InFp)
	{
		ClientRefused(TEXT("the host isn't playing that map any more"));
		return;
	}
	const TSharedPtr<TArray<uint8>> B = HostBlob(*M);
	if (!B.IsValid() || B->Num() == 0)
	{
		ClientRefused(TEXT("the host couldn't read its map"));
		return;
	}
	Pieces = FMath::Clamp(Pieces, 1, Window);
	for (int32 K = 0; K < Pieces; ++K)
	{
		const int64 At = Offset + int64(K) * PieceBytes;
		if (At < 0 || At >= B->Num()) break;
		const int32 N = int32(FMath::Min<int64>(PieceBytes, B->Num() - At));
		ClientPiece(At, TArray<uint8>(B->GetData() + At, N));
	}
}

void UDIMapTransfer::ClientRefused_Implementation(const FString& Why)
{
	bFetching = false;
	Blob.Empty();
	Status() = TEXT("Couldn't fetch the host's map: ") + Why;
}

void UDIMapTransfer::ClientPiece_Implementation(int64 Offset, const TArray<uint8>& Bytes)
{
	if (!bFetching || Offset < 0 || Offset + Bytes.Num() > Total) return;
	FMemory::Memcpy(Blob.GetData() + Offset, Bytes.GetData(), Bytes.Num());
	Got += Bytes.Num();
	Status() = FString::Printf(TEXT("Fetching %s from the host: %.0f%% of %.0f MB"), *Name, 100.0 * Got / FMath::Max<int64>(1, Total), Total / 1e6);
	if (Got >= Total) Finish();
	else if (Got >= Asked - int64(Window / 2) * PieceBytes) AskMore();   // half the window in: ask for the next
}

void UDIMapTransfer::Finish()
{
	bFetching = false;
	// Under its own id, or <id>-<fingerprint> when this PC has a different map by that id.
	FString As = Id;
	if (FDIMaps::Find(Id)) As = (Id.Left(33) + TEXT("-") + Fingerprint.Left(6)).ToLower();
	const FString Root = FDIMaps::BakedRoot();
	const FString Tmp = Root / (As + TEXT(".fetching")), Dir = Root / As;
	IFileManager::Get().DeleteDirectory(*Tmp, false, true);
	std::string Err;
	if (!DeadIronSim::UnpackMapFolder(Blob.GetData(), size_t(Blob.Num()), TCHAR_TO_UTF8(*Tmp), &Err) || Fp(Tmp) != Fingerprint)
	{
		IFileManager::Get().DeleteDirectory(*Tmp, false, true);
		Status() = FString::Printf(TEXT("The host's map didn't arrive whole (%s)"), Err.empty() ? TEXT("its fingerprint differs") : UTF8_TO_TCHAR(Err.c_str()));
		Blob.Empty();
		return;
	}
	Blob.Empty();
	if (As != Id)
	{
		// map.json's id is its folder's name (the fingerprint leaves map.json out, so this keeps it).
		FString Text;
		TSharedPtr<FJsonObject> J;
		if (FFileHelper::LoadFileToString(Text, *(Tmp / TEXT("map.json"))) && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Text), J) && J.IsValid())
		{
			J->SetStringField(TEXT("id"), As);
			J->SetStringField(TEXT("name"), J->GetStringField(TEXT("name")) + TEXT(" (a friend's)"));
			FString Out;
			FJsonSerializer::Serialize(J.ToSharedRef(), TJsonWriterFactory<>::Create(&Out));
			FFileHelper::SaveStringToFile(Out, *(Tmp / TEXT("map.json")), FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
		}
	}
	IFileManager::Get().DeleteDirectory(*Dir, false, true);
	if (!IFileManager::Get().Move(*Dir, *Tmp))
	{
		Status() = TEXT("Couldn't keep the host's map");
		return;
	}
	FDIMaps::Refresh();
	UE_LOG(LogDIMapTransfer, Log, TEXT("map transfer: %s fetched as %s"), *Id, *As);
	Rejoin(As);
}

void UDIMapTransfer::Rejoin(const FString& As)
{
	// Join again with the map chosen: everything (the ground, the trees, the water, the jobs) then reads it
	// from the start, as on the host.
	FDIMaps::SetBakedMap(As);
	Status() = TEXT("Joining again on the host's map...");
	UWorld* W = GetWorld();
	APlayerController* PC = Cast<APlayerController>(GetOwner());
	UNetDriver* Driver = W ? W->GetNetDriver() : nullptr;
	if (!PC || !Driver || !Driver->ServerConnection) return;
	const FString Url = Driver->ServerConnection->URL.ToString();
	UE_LOG(LogDIMapTransfer, Log, TEXT("map transfer: joining again (%s) on %s"), *Url, *As);
	PC->ClientTravel(Url, TRAVEL_Absolute);
}
