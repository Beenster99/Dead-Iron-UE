#include "Kit/Items.h"

#include <cctype>

#include "Vehicle/SimJson.h"

namespace DeadIronKit
{
using DeadIronSim::Json;

namespace ItemsDetail
{
ECategory CategoryOf(const std::string& S)
{
	if (S == "tool") return ECategory::Tool;
	if (S == "equipment") return ECategory::Equipment;
	if (S == "part") return ECategory::Part;
	if (S == "kit") return ECategory::Kit;
	return ECategory::Supply;
}
ESize SizeOf(const std::string& S)
{
	if (S == "small") return ESize::Small;
	if (S == "large") return ESize::Large;
	return ESize::Medium;
}
} // namespace ItemsDetail

bool ItemTable::FromJson(const Json& J, std::string* Error)
{
	const Json* L = J.Get("items");
	if (!L || !L->IsArray())
	{
		if (Error) *Error = "no \"items\" list";
		return false;
	}
	Kinds.clear();
	for (const Json& R : L->A)
	{
		ItemKind K;
		K.Id = R.Str("id");
		if (K.Id.empty()) continue;
		K.Name = R.Str("name", K.Id);
		K.Owner = R.Str("owner");
		K.Actor = R.Str("actor");
		K.Category = ItemsDetail::CategoryOf(R.Str("category", "supply"));
		K.Size = ItemsDetail::SizeOf(R.Str("size", "medium"));
		K.Kg = R.Num("kg", 1);
		K.Density = R.Num("density", 0);
		K.Capacity = R.Num("capacity", 0);
		K.bEmpty = R.Bool("empty");
		K.Mat = R.Str("mat", "steel");
		K.Needs = R.Str("needs");
		K.bBackpack = K.Category == ECategory::Tool;
		Kinds.push_back(K);
	}
	PackMax = J.Num("packKg", 15);
	HotBar.assign(10, std::string());
	if (const Json* H = J.Get("hotbar"); H && H->IsArray())
		for (size_t i = 0; i < H->A.size() && i < 10; i++) HotBar[i] = H->A[i].S;
	HotBar[0].clear(); // (key 1 always empties the hands)
	return true;
}

bool ItemTable::LoadFile(const std::string& Path, std::string* Error)
{
	Json J;
	return Json::ParseFile(Path, J, Error) && FromJson(J, Error);
}

const ItemKind* ItemTable::Find(const std::string& Id) const
{
	for (const ItemKind& K : Kinds)
		if (K.Id == Id) return &K;
	// An id that has been an Unreal FName comes back in the case of the first like-spelled name the engine
	// made ("water" as "Water": the parts book could not deliver a can of water, 0.5.2), so try it again
	// with the case ignored. Ids differ by more than case (SimTest).
	auto Lower = [](const std::string& In) {
		std::string Out(In);
		for (char& C : Out) C = char(std::tolower(static_cast<unsigned char>(C)));
		return Out;
	};
	const std::string Want = Lower(Id);
	for (const ItemKind& K : Kinds)
		if (Lower(K.Id) == Want) return &K;
	return nullptr;
}

ERefusal ItemTable::PackRefusal(const ItemKind& K, double Amount, double PackNowKg) const
{
	if (K.bBackpack) return ERefusal::Tool;
	if (K.Category == ECategory::Equipment || K.Category == ECategory::Part) return ERefusal::Truck;
	if (K.Size == ESize::Large) return ERefusal::Large;
	if (PackNowKg + MassOf(K, Amount) > PackMax + 1e-6) return ERefusal::Heavy;
	return ERefusal::None;
}

const char* RefusalWords(ERefusal R)
{
	switch (R)
	{
	case ERefusal::Tool: return "a tool has its own place in your backpack";
	case ERefusal::Truck: return "that lives on a truck or the bench, not in a pack";
	case ERefusal::Large: return "too big for the pack: carry it";
	case ERefusal::Heavy: return "your pack is too full for that";
	default: return "";
	}
}
} // namespace DeadIronKit
