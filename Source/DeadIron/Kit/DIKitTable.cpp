#include "Kit/DIKitTable.h"

#include "Misc/Paths.h"

DEFINE_LOG_CATEGORY_STATIC(LogDIKit, Log, All);

namespace DIKit
{
const DeadIronKit::ItemTable& Table()
{
	static DeadIronKit::ItemTable T;
	static bool bTried = false;
	if (!bTried)
	{
		bTried = true;
		const FString Path = FPaths::ConvertRelativePathToFull(FPaths::ProjectDir() / TEXT("Data/Kit/items.json"));
		std::string Err;
		if (!T.LoadFile(std::string(TCHAR_TO_UTF8(*Path)), &Err))
			{ UE_LOG(LogDIKit, Error, TEXT("Can't read %s: %s"), *Path, UTF8_TO_TCHAR(Err.c_str())); }
	}
	return T;
}

FName ToName(const std::string& S) { return S.empty() ? NAME_None : FName(UTF8_TO_TCHAR(S.c_str())); }

std::string ToStd(FName N) { return N.IsNone() ? std::string() : std::string(TCHAR_TO_UTF8(*N.ToString())); }

const DeadIronKit::ItemKind* Kind(FName Id) { return Id.IsNone() ? nullptr : Table().Find(ToStd(Id)); }

FString Name(FName Id)
{
	const DeadIronKit::ItemKind* K = Kind(Id);
	return K ? FString(UTF8_TO_TCHAR(K->Name.c_str())) : Id.ToString();
}

bool IsTool(FName Id)
{
	const DeadIronKit::ItemKind* K = Kind(Id);
	return K && K->bBackpack;
}
} // namespace DIKit
