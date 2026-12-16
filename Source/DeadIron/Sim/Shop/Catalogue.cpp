#include "Shop/Catalogue.h"

#include "Loop/Scarcity.h"
#include "Vehicle/SimJson.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <set>

namespace DeadIronShop
{
using DeadIronSim::Json;

namespace
{
std::string Lower(std::string S)
{
	for (char& C : S) C = static_cast<char>(std::tolower(static_cast<unsigned char>(C)));
	return S;
}

std::string Num3(const std::string& Code, int N)
{
	char Buf[32];
	std::snprintf(Buf, sizeof(Buf), "%s-%03d", Code.c_str(), N);
	return Buf;
}

// "Ranger: ex-army 4x4 cargo truck (the first truck)" -> "Ranger".
std::string ShortName(const std::string& Full)
{
	const size_t Colon = Full.find(':');
	return Colon == std::string::npos ? Full : Full.substr(0, Colon);
}

std::string Trim1(double V)
{
	char Buf[32];
	if (std::fabs(V - std::round(V)) < 0.05) std::snprintf(Buf, sizeof(Buf), "%.0f", V);
	else std::snprintf(Buf, sizeof(Buf), "%.1f", V);
	return Buf;
}

std::string Join(const std::vector<std::string>& L, const char* Sep = ", ")
{
	std::string Out;
	for (const std::string& S : L) Out += (Out.empty() ? "" : Sep) + S;
	return Out;
}

// A surface tag in plain words: "paint_frame" -> "frame paint", "raw_steel" -> "raw steel".
std::string TagWords(const std::string& Tag)
{
	if (Tag == "paint") return "body paint";
	if (Tag.rfind("paint_", 0) == 0) return Tag.substr(6) + " paint";
	if (Tag.rfind("lamp_", 0) == 0) return Tag.substr(5) + " lens";
	std::string W = Tag;
	std::replace(W.begin(), W.end(), '_', ' ');
	return W;
}

const char* const UpgradesSection = "Upgrades to fit it";

// The aisles bound a vehicle at a time: its own parts, and (since 15 Dec 2026) its upgrades.
bool ByKind(EAisle A) { return A == EAisle::Parts || A == EAisle::Upgrades; }

bool Fail(std::string* Error, const std::string& Why)
{
	if (Error) *Error = Why;
	return false;
}

// A family variant ("starter heavy") in prices.json: its price and weight.
bool FamilyOf(const Json& Prices, const std::string& Slot, std::string& Name, double& Kg, double& Price)
{
	const size_t Sp = Slot.find(' ');
	if (Sp == std::string::npos) return false;
	const Json* Fams = Prices.Get("families");
	const Json* F = Fams ? Fams->Get(Slot.substr(0, Sp)) : nullptr;
	const Json* Vs = F ? F->Get("variants") : nullptr;
	const Json* V = Vs ? Vs->Get(Slot.substr(Sp + 1)) : nullptr;
	if (!V) return false;
	Name = F->Str("name");
	Kg = V->Num("kg");
	Price = V->Num("price");
	return true;
}
} // namespace

const char* AisleName(EAisle A)
{
	switch (A)
	{
	case EAisle::Parts: return "Parts";
	case EAisle::Kit: return "Kit and tools";
	case EAisle::Upgrades: return "Vehicle upgrades";
	default: return "Consumables";
	}
}

int AisleOrder(EAisle A)
{
	switch (A)
	{
	case EAisle::Parts: return 0;
	case EAisle::Upgrades: return 1;
	case EAisle::Kit: return 2;
	default: return 3;
	}
}

const char* GradeName(EGrade G)
{
	switch (G)
	{
	case EGrade::New: return "New";
	case EGrade::Recon: return "Reconditioned";
	default: return "Used";
	}
}

const char* RefusalText(ERefusal R)
{
	switch (R)
	{
	case ERefusal::None: return "";
	case ERefusal::Empty: return "Nothing in the basket.";
	case ERefusal::NoSuchItem: return "That isn't in the catalogue.";
	case ERefusal::NotSold: return "That can't be ordered yet.";
	case ERefusal::BadCount: return "How many?";
	case ERefusal::NoSuchPlace: return "It doesn't go there.";
	default: return "The team can't afford that yet.";
	}
}

std::string PlaceStem(const std::string& Place)
{
	size_t End = Place.size();
	while (End > 0 && std::isdigit(static_cast<unsigned char>(Place[End - 1]))) --End;
	return Place.substr(0, End);
}

bool Matches(const std::string& Pattern, const std::string& Place)
{
	if (Pattern.empty()) return false;
	if (Pattern.back() == '*') return Place.compare(0, Pattern.size() - 1, Pattern, 0, Pattern.size() - 1) == 0;
	return Pattern == Place;
}

bool Catalogue::Build(const Json& Shop, const Json& Prices, const Json& Index,
	const std::function<bool(const std::string&, Json&)>& Vehicle, const Json& Kit, std::string* Error, double HandMost,
	double OneHand)
{
	Items.clear();
	BySku.clear();
	KindList.clear();
	PartGroups.clear();
	KitGroups.clear();
	UpgradeGroups.clear();
	std::map<std::string, int> UpgradeNo;               // an upgrade's id -> its part number (the same on every vehicle)
	std::map<std::string, std::vector<size_t>> UpgradeLines;   // an upgrade's id -> its line on each vehicle

	PriceScale = Prices.Num("scale", 1.0);
	Recon = Prices.Num("recon", 0.45);
	Used = Prices.Num("used", 0.25);
	const double PerKg = Prices.Num("perKg", 0.5);
	const double Least = Prices.Num("least", 2.0);
	if (PriceScale <= 0 || PerKg <= 0) return Fail(Error, "prices.json: scale and perKg must be above zero");

	const Json* Groups = Shop.Get("groups");
	if (!Groups || !Groups->IsArray() || Groups->A.empty()) return Fail(Error, "shop.json: no groups");
	for (const Json& G : Groups->A) PartGroups.push_back({G.Str("id"), G.Str("name"), 0});
	if (const Json* KG = Shop.Get("kitGroups"))
		for (const Json& G : KG->A) KitGroups.push_back({G.Str("id"), G.Str("name"), 0});
	auto GroupOf = [&](const std::string& Place) -> std::string
	{
		for (const Json& G : Groups->A)
			if (const Json* M = G.Get("match"))
				for (const Json& P : M->A)
					if (Matches(P.S, Place) || Matches(P.S, PlaceStem(Place))) return G.Str("id");
		return Groups->A.back().Str("id");
	};

	// ---- parts: every kind in the index, the Ranger (the first truck) first ----
	const Json* Kinds = Index.Get("kinds");
	if (!Kinds || !Kinds->IsObject()) return Fail(Error, "index.json: no kinds");
	std::vector<std::string> Order;
	for (const auto& KV : Kinds->O)
		if (KV.first == "ranger") Order.insert(Order.begin(), KV.first);
		else Order.push_back(KV.first);
	const Json* PriceKinds = Prices.Get("kinds");
	std::set<std::string> Codes;
	for (const std::string& Kind : Order)
	{
		Json V;
		if (!Vehicle(Kind, V)) return Fail(Error, Kind + ": vehicle.json does not read");
		const Json* PK = PriceKinds ? PriceKinds->Get(Kind) : nullptr;
		if (!PK) return Fail(Error, "prices.json: no entry for the kind " + Kind);
		const std::string Code = PK->Str("code");
		if (Code.empty() || !Codes.insert(Code).second) return Fail(Error, "prices.json: " + Kind + " needs a code of its own");
		const Json* Slots = PK->Get("slots");
		const std::string KindName = ShortName(Kinds->O.at(Kind).Str("name", Kind));
		const Json* Parts = V.Get("parts");
		if (!Parts || !Parts->IsArray()) return Fail(Error, Kind + ": no parts");
		std::map<std::string, std::string> Labels;
		for (const Json& P : Parts->A) Labels[P.Str("id")] = P.Str("label", P.Str("id"));
		auto LabelsOf = [&](const Json* L)
		{
			std::vector<std::string> Out;
			if (L)
				for (const Json& E : L->A) Out.push_back(Labels.count(E.S) ? Labels[E.S] : E.S);
			return Out;
		};
		KindList.push_back({Kind, KindName});
		int Number = 0;
		std::map<std::string, size_t> Wheels;   // weight -> the wheel item its like joins
		for (int Pass = 0; Pass < 2; ++Pass)
		{
			const char* Want = Pass == 0 ? "part" : "running";
			for (const Json& P : Parts->A)
			{
				if (P.Str("group") != Want) continue;
				const std::string Id = P.Str("id");
				// A vehicle upgrade's place (Docs/VehicleUpgrades.md): a line on the upgrades aisle for each
				// kind that takes it, with that kind's own model, weight and price, under one part number.
				if (!P.Str("upgrade").empty())
				{
					const std::string Up = P.Str("upgrade");
					if (!UpgradeNo.count(Up)) UpgradeNo[Up] = int(UpgradeNo.size()) + 1;
					Item I;
					I.Aisle = EAisle::Upgrades;
					I.Upgrade = Up;
					I.Sku = "upgrade/" + Up + "/" + Kind;
					I.Number = Num3("UP", UpgradeNo[Up]);
					I.Name = P.Str("label", Up);
					I.Group = P.Str("family");
					I.Kind = Kind;
					I.KindName = KindName;
					I.Places.push_back(Id);
					I.Kg = P.Num("mass", 0.0);
					I.Price = static_cast<int>(P.Num("price", 0));
					I.Tier = static_cast<int>(P.Num("tier", 1));
					I.Model = "Vehicles/" + Kind + "/" + P.Str("file");
					I.Fixing = P.Str("fixing", "bolts");
					if (const Json* B = P.Get("bolts")) I.Fixings = static_cast<int>(B->A.size());
					I.On = LabelsOf(P.Get("on"));
					I.bAddon = true;
					I.bCrane = I.Kg > HandMost;
					I.bTwoHands = !I.bCrane && I.Kg > OneHand;
					I.PointLabel = P.Str("pointLabel");
					I.About = P.Str("about");
					if (const Json* S = P.Get("surfaces"))
						for (const Json& E : S->A) (E.Bool("paintable") ? I.Paints : I.Bare).push_back(TagWords(E.Str("tag")));
					if (I.Kg <= 0 || I.Price <= 0 || I.Group.empty()) return Fail(Error, Kind + "'s upgrade " + Up + " needs a weight, a price and a family (Tools/vehicle_upgrades/upgrades.py)");
					bool bGroup = false;
					for (const Group& G : UpgradeGroups) bGroup = bGroup || G.Id == I.Group;
					if (!bGroup) UpgradeGroups.push_back({I.Group, P.Str("familyName", I.Group), 0});
					UpgradeLines[Up].push_back(Items.size());
					Items.push_back(I);
					continue;
				}
				const std::string Stem = PlaceStem(Id);
				const bool bRunning = Pass == 1;
				std::string FamName;
				double FamKg = 0, FamPrice = 0;
				std::string Slot = Slots ? Slots->Str(Id, Slots->Str(Stem)) : std::string();
				const bool bFamily = !Slot.empty() && FamilyOf(Prices, Slot, FamName, FamKg, FamPrice);
				if (!Slot.empty() && !bFamily) return Fail(Error, "prices.json: " + Kind + "'s " + Id + " names no family variant (" + Slot + ")");

				Item I;
				I.Aisle = EAisle::Parts;
				I.Kind = Kind;
				I.KindName = KindName;
				I.Kg = P.Num("mass", 0.0);
				if (I.Kg <= 0) I.Kg = FamKg;
				I.Family = bFamily ? Slot : std::string();
				// A road wheel like one already listed (the same weight) is the same part: one line, more places.
				// So is a spark or glow plug (Docs/SparkPlugs.md), an injector or a plug lead (Docs/EngineFaults.md):
				// one line, a place for each cylinder.
				const bool bPlug = Stem == "plug" || Stem == "glow" || Stem == "injector" || Stem == "lead";
				if (!bRunning && (Stem == "wheel" || bPlug))
				{
					const std::string Key = bPlug ? Stem : Trim1(I.Kg);
					const auto Found = Wheels.find(Key);
					if (Found != Wheels.end())
					{
						Items[Found->second].Places.push_back(Id);
						continue;
					}
					Wheels[Key] = Items.size();
					if (bPlug)
					{
						I.Sku = Kind + "/" + Stem;
						I.Name = FamName.empty() ? (Stem == "plug" ? std::string("Spark plug") : Stem == "glow" ? std::string("Glow plug") : P.Str("label", Stem)) : FamName;
					}
					else
					{
						size_t NWheels = 0;
						for (const auto& KV : Wheels) NWheels += KV.first != "plug" && KV.first != "glow" && KV.first != "injector" && KV.first != "lead";
						I.Sku = Kind + "/wheel" + (NWheels > 1 ? "-" + Key : std::string());
						I.Name = FamName.empty() ? std::string("Wheel and tyre") : FamName;
						I.bJack = true;
					}
				}
				else
				{
					I.Sku = Kind + "/" + Id;
					I.Name = P.Str("label", Id);
					// Running gear is labelled by its id in the export: "axle1" reads "Axle 2".
					if (I.Name == Id && bFamily)
					{
						I.Name = FamName;
						if (Stem != Id) I.Name += " " + std::to_string(std::atoi(Id.c_str() + Stem.size()) + 1);
					}
					const std::string Side = P.Str("side");
					I.Side = Side == "left" ? 0 : (Side == "right" ? 1 : -1);
				}
				I.Places.push_back(Id);
				I.Number = Num3(Code, ++Number);
				I.Group = GroupOf(Id);
				I.Model = "Vehicles/" + Kind + "/" + P.Str("file");
				I.Fixing = P.Str("fixing", bRunning ? "bolts" : "hand");
				if (const Json* B = P.Get("bolts")) I.Fixings = static_cast<int>(B->A.size());
				I.Under = LabelsOf(P.Get("under"));
				I.On = LabelsOf(P.Get("on"));
				I.bBonnet = P.Bool("open");
				I.bAddon = P.Bool("addon");
				I.bCrane = I.Kg > HandMost;
				I.bTwoHands = !I.bCrane && I.Kg > OneHand;
				if (const Json* S = P.Get("surfaces"))
					for (const Json& E : S->A)
					{
						const std::string Words = TagWords(E.Str("tag"));
						(E.Bool("paintable") ? I.Paints : I.Bare).push_back(Words);
					}
				const double Raw = bFamily ? FamPrice * PriceScale : std::max(Least, I.Kg * PerKg);
				I.Price = std::max(1, static_cast<int>(std::lround(Raw)));
				if (bRunning)
				{
					I.bSold = false;
					I.Why = "It doesn't come off on its own yet: it can be looked at, and is sold once it does.";
				}
				if (I.Kg <= 0) return Fail(Error, Kind + "'s " + Id + " has no weight (vehicle.json mass, or a family in prices.json)");
				Items.push_back(I);
			}
		}
	}

	// ---- kit and tools ----
	const Json* KitItems = Kit.Get("items");
	if (!KitItems || !KitItems->IsArray()) return Fail(Error, "items.json: no items");
	const Json* KitPrices = Prices.Get("kit");
	const int KitOther = static_cast<int>(Prices.Num("kitOther", 5));
	std::set<std::string> KitIds, ToolIds;
	int Number = 0;
	for (const Json& E : KitItems->A)
	{
		const std::string Id = E.Str("id");
		const std::string Cat = E.Str("category");
		KitIds.insert(Id);
		if (Cat == "tool") ToolIds.insert(Id);
		// Supplies and the batteries are sold full, on the Consumables aisle.
		if (Cat == "supply" || Cat == "part") continue;
		Item I;
		I.Aisle = EAisle::Kit;
		I.Sku = "kit/" + Id;
		I.Number = Num3("K", ++Number);
		I.Name = E.Str("name", Id);
		I.Group = Cat;
		I.KitId = Id;
		I.Kg = E.Num("kg", 1.0);
		I.Price = std::max(1, static_cast<int>(KitPrices ? KitPrices->Num(Id, KitOther) : KitOther));
		I.bTwoHands = E.Str("size") == "large";
		// A tool is in every player's pack from the start (Sim/Kit: the backpack): shown, with nothing to buy.
		if (Cat == "tool")
		{
			I.bSold = false;
			I.Why = "Every player carries one already.";
		}
		Items.push_back(I);
	}

	// ---- shed equipment that is a machine of its own (shop.json "shedKit"): the engine crane ----
	if (const Json* Shed = Shop.Get("shedKit"); Shed && Shed->IsArray())
		for (const Json& E : Shed->A)
		{
			Item I;
			I.Aisle = EAisle::Kit;
			const std::string Id = E.Str("id");
			I.Sku = "kit/" + Id;
			I.Number = Num3("K", ++Number);
			I.Name = E.Str("name", Id);
			I.Group = E.Str("group", "machines");
			I.Kg = E.Num("kg", 1.0);
			I.Price = static_cast<int>(E.Num("price"));
			I.For = E.Str("for");
			I.Stands = E.Str("stands");
			I.bTwoHands = true;
			if (Id.empty() || I.Stands.empty() || I.Price <= 0) return Fail(Error, "shop.json: the shed kit " + Id + " needs a price and what it stands");
			Items.push_back(I);
		}

	// ---- consumables ----
	const Json* Cons = Shop.Get("consumables");
	if (!Cons || !Cons->IsArray()) return Fail(Error, "shop.json: no consumables");
	Number = 0;
	for (const Json& E : Cons->A)
	{
		Item I;
		I.Aisle = EAisle::Consumables;
		const std::string Id = E.Str("id");
		I.Sku = "use/" + Id;
		I.Number = Num3("C", ++Number);
		I.Name = E.Str("name", Id);
		I.Pack = E.Str("pack");
		I.Unit = E.Str("unit");
		I.Amount = E.Num("amount");
		I.Kg = E.Num("kg");
		I.Price = static_cast<int>(E.Num("price"));
		I.KitId = E.Str("kit");
		I.Tool = E.Str("tool");
		I.For = E.Str("for");
		I.Coat = E.Str("coat");
		I.Colour = static_cast<int>(E.Num("colour", -1));
		// What the blast and paint tools use up goes on the shed's shelf (Shop/Supplies.h), under its own id.
		I.bShelf = E.Bool("shelf");
		if (I.bShelf) I.Shelf = Id;
		// Not for sale yet: "later": true, with "laterWhy" saying why in the page's words.
		if (E.Bool("later"))
		{
			I.bSold = false;
			I.Why = E.Str("laterWhy", "Nothing uses it yet.");
		}
		// What comes in a tool every player carries (the oil can, the dispersant) isn't used up yet either.
		if (I.bSold && ToolIds.count(I.KitId))
		{
			I.bSold = false;
			I.Why = "The one every player carries doesn't run out yet, so there's none to buy.";
		}
		if (Id.empty() || I.Price <= 0 || I.Amount <= 0 || I.Kg <= 0) return Fail(Error, "shop.json: the consumable " + Id + " needs a price, an amount and a weight");
		if (!I.KitId.empty() && !KitIds.count(I.KitId)) return Fail(Error, "shop.json: " + Id + " comes as " + I.KitId + ", which isn't in items.json");
		if (I.bShelf && (!I.KitId.empty() || I.Tool.empty() || E.Bool("later"))) return Fail(Error, "shop.json: " + Id + " is for the shelf, so it feeds a tool, comes as nothing of the kit and is sold");
		if (!I.Tool.empty() && !KitIds.count(I.Tool)) return Fail(Error, "shop.json: " + Id + " feeds " + I.Tool + ", which isn't in items.json");
		Items.push_back(I);
	}

	// Every line of an upgrade knows every vehicle it is made for.
	for (const auto& UL : UpgradeLines)
	{
		std::vector<std::string> Names;
		for (const size_t K : UL.second) Names.push_back(Items[K].KindName);
		for (const size_t K : UL.second) Items[K].FitsKinds = Names;
	}
	for (size_t K = 0; K < Items.size(); ++K)
		if (!BySku.insert({Items[K].Sku, K}).second) return Fail(Error, "two things share the id " + Items[K].Sku);
	// (Before 15 Dec 2026 an upgrade was one line, "upgrade/<id>": a basket or a test that names it so gets
	// the first vehicle's line.)
	for (const auto& UL : UpgradeLines)
		if (!UL.second.empty()) BySku.insert({"upgrade/" + UL.first, UL.second.front()});
	// (The list price kept, for the Economy level's Reprice; fuel known by what it is.)
	for (Item& I : Items)
	{
		I.ListPrice = I.Price;
		I.bFuel = I.Sku == "use/diesel" || I.Sku == "use/petrol" || I.Sku == "use/dieselDrum" || I.Sku == "kit/jerry" || I.Sku == "kit/petrol";
	}
	return true;
}

bool Catalogue::BuildFromFiles(const std::string& DataDir, std::string* Error)
{
	Json Shop, Prices, Index, Kit;
	std::string E;
	if (!Json::ParseFile(DataDir + "/Shop/shop.json", Shop, &E)) return Fail(Error, "shop.json: " + E);
	if (!Json::ParseFile(DataDir + "/Shop/prices.json", Prices, &E)) return Fail(Error, "prices.json: " + E);
	if (!Json::ParseFile(DataDir + "/Vehicles/index.json", Index, &E)) return Fail(Error, "index.json: " + E);
	if (!Json::ParseFile(DataDir + "/Kit/items.json", Kit, &E)) return Fail(Error, "items.json: " + E);
	if (!Build(Shop, Prices, Index,
		[&](const std::string& Kind, Json& Out) { return Json::ParseFile(DataDir + "/Vehicles/" + Kind + "/vehicle.json", Out); }, Kit, Error)) return false;
	// A V3 variant that replaced its base kind gives it its name (Data/V3/pilot.json "only": the Surveyor III).
	Json Pilot;
	if (Json::ParseFile(DataDir + "/V3/pilot.json", Pilot))
		if (const Json* Vs = Pilot.Get("variants"); Vs && Vs->IsObject())
			for (const auto& KV : Vs->O)
				if (KV.second.Bool("only", false)) RenameKind(KV.second.Str("kind"), KV.second.Str("name"));
	return true;
}

const Item* Catalogue::Find(const std::string& Sku) const
{
	const auto It = BySku.find(Sku);
	return It == BySku.end() ? nullptr : &Items[It->second];
}

int Catalogue::ListTotal(const std::string& Kind, const std::vector<std::string>& Places, std::vector<std::string>* Missing) const
{
	int Sum = 0;
	for (const std::string& P : Places)
	{
		const Item* I = ForPlace(Kind, P);
		if (!I)
		{
			if (Missing) Missing->push_back(Kind + "/" + P);
			continue;
		}
		Sum += I->ListPrice > 0 ? I->ListPrice : I->Price;
	}
	return Sum;
}

const Item* Catalogue::ForPlace(const std::string& Kind, const std::string& Place) const
{
	for (const Item& I : Items)
		if (I.Aisle == EAisle::Parts && I.Kind == Kind && std::find(I.Places.begin(), I.Places.end(), Place) != I.Places.end()) return &I;
	// (An upgrade's place is the same on every kind that takes it: that kind's own line, else any.)
	for (const Item& I : Items)
		if (I.Aisle == EAisle::Upgrades && I.Kind == Kind && std::find(I.Places.begin(), I.Places.end(), Place) != I.Places.end()) return &I;
	for (const Item& I : Items)
		if (I.Aisle == EAisle::Upgrades && std::find(I.Places.begin(), I.Places.end(), Place) != I.Places.end()) return &I;
	return nullptr;
}

bool Catalogue::Hidden(const std::string& Kind) const
{
	return !Kind.empty() && std::find(HiddenKinds.begin(), HiddenKinds.end(), Kind) != HiddenKinds.end();
}

void Catalogue::RenameKind(const std::string& Kind, const std::string& Full)
{
	const std::string Name = ShortName(Full);
	if (Name.empty()) return;
	std::string Was;
	for (std::pair<std::string, std::string>& K : KindList)
		if (K.first == Kind) Was = K.second, K.second = Name;
	if (Was.empty() || Was == Name) return;
	for (Item& I : Items)
	{
		if (I.Kind == Kind) I.KindName = Name;
		for (std::string& F : I.FitsKinds)
			if (F == Was) F = Name;
	}
}

std::vector<std::pair<std::string, std::string>> Catalogue::ShownKinds() const
{
	std::vector<std::pair<std::string, std::string>> Out;
	for (const std::pair<std::string, std::string>& K : KindList)
		if (!Hidden(K.first)) Out.push_back(K);
	return Out;
}

std::vector<Group> Catalogue::Groups(EAisle Aisle, const std::string& Kind) const
{
	std::vector<Group> Out = Aisle == EAisle::Parts ? PartGroups : Aisle == EAisle::Kit ? KitGroups : Aisle == EAisle::Upgrades ? UpgradeGroups : std::vector<Group>();
	for (const Item& I : Items)
	{
		if (I.Aisle != Aisle || (ByKind(Aisle) && !Kind.empty() && I.Kind != Kind)) continue;
		if (Aisle == EAisle::Upgrades && Hidden(I.Kind)) continue;
		for (Group& G : Out)
			if (G.Id == I.Group) ++G.Count;
	}
	Out.erase(std::remove_if(Out.begin(), Out.end(), [](const Group& G) { return G.Count == 0; }), Out.end());
	return Out;
}

std::vector<const Item*> Catalogue::List(const Filter& F) const
{
	std::vector<std::string> Words;
	{
		std::string W;
		for (const char C : Lower(F.Search) + " ")
			if (C == ' ')
			{
				if (!W.empty()) Words.push_back(W);
				W.clear();
			}
			else W += C;
	}
	std::vector<const Item*> Out;
	for (const Item& I : Items)
	{
		// A search looks along every aisle; otherwise the aisle's own. A kind the team hasn't discovered
		// isn't in the book at all (Hide).
		if (ByKind(I.Aisle) && Hidden(I.Kind)) continue;
		if (Words.empty() && I.Aisle != F.Aisle) continue;
		if (Words.empty() && ByKind(I.Aisle) && (!F.Kind.empty() || !F.Kinds.empty()) && I.Kind != F.Kind
			&& std::find(F.Kinds.begin(), F.Kinds.end(), I.Kind) == F.Kinds.end()) continue;
		if (Words.empty() && (!F.Group.empty() || !F.Groups.empty()) && I.Group != F.Group
			&& std::find(F.Groups.begin(), F.Groups.end(), I.Group) == F.Groups.end()) continue;
		if (F.Side >= 0 && I.Side != F.Side) continue;
		if (F.bSoldOnly && !I.bSold) continue;
		if (!Words.empty())
		{
			const std::string Hay = Lower(I.Name + " " + I.Number + " " + I.KindName + " " + I.Group + " " + I.Family + " " + I.For);
			bool bAll = true;
			for (const std::string& W : Words) bAll = bAll && Hay.find(W) != std::string::npos;
			if (!bAll) continue;
		}
		Out.push_back(&I);
	}
	if (F.Sort == ESort::Shop)
	{
		// As the book is bound: aisle by aisle, a vehicle at a time, her sections in shop.json's order.
		auto KindAt = [&](const Item* I) { size_t K = 0; while (K < KindList.size() && KindList[K].first != I->Kind) ++K; return K; };
		auto GroupAt = [&](const Item* I)
		{
			const std::vector<Group>& G = I->Aisle == EAisle::Parts ? PartGroups : I->Aisle == EAisle::Upgrades ? UpgradeGroups : KitGroups;
			size_t K = 0;
			while (K < G.size() && G[K].Id != I->Group) ++K;
			return K;
		};
		std::stable_sort(Out.begin(), Out.end(), [&](const Item* A, const Item* B)
		{
			if (A->Aisle != B->Aisle) return AisleOrder(A->Aisle) < AisleOrder(B->Aisle);
			if (A->Aisle == EAisle::Consumables) return false;
			if (ByKind(A->Aisle) && A->Kind != B->Kind) return KindAt(A) < KindAt(B);
			return GroupAt(A) < GroupAt(B);
		});
	}
	else
		std::stable_sort(Out.begin(), Out.end(), [&](const Item* A, const Item* B)
		{
			if (F.Sort == ESort::Lightest) return A->Kg < B->Kg;
			return F.Sort == ESort::Cheapest ? A->Price < B->Price : A->Price > B->Price;
		});
	return Out;
}

std::vector<Chapter> Catalogue::Contents(int PerPage) const
{
	PerPage = std::max(1, PerPage);
	std::vector<Chapter> Out;
	auto Fill = [&](Chapter& Ch)
	{
		for (const Group& G : Groups(Ch.Aisle, Ch.Kind))
		{
			Section S;
			S.Id = G.Id;
			S.Name = G.Name;
			S.Count = G.Count;
			Ch.Sections.push_back(S);
			Ch.Count += G.Count;
		}
	};
	for (const std::pair<std::string, std::string>& K : KindList)
	{
		if (Hidden(K.first)) continue;
		Chapter Ch;
		Ch.Kind = K.first;
		Ch.Name = K.second;
		Fill(Ch);
		// (15 Dec 2026, the person: upgrades "listed in each vehicle section rather than a section on its own")
		// Its upgrades close its chapter: one more section, on pages of their own, the families as headings.
		Section Up;
		Up.Kind = K.first;
		Up.Name = UpgradesSection;
		for (const Group& G : Groups(EAisle::Upgrades, K.first)) Up.Count += G.Count;
		if (Up.Count > 0)
		{
			Ch.Sections.push_back(Up);
			Ch.Count += Up.Count;
		}
		if (Ch.Count > 0) Out.push_back(Ch);
	}
	Chapter Kit;
	Kit.Aisle = EAisle::Kit;
	Kit.Name = AisleName(EAisle::Kit);
	Fill(Kit);
	if (Kit.Count > 0) Out.push_back(Kit);
	Chapter Use;
	Use.Aisle = EAisle::Consumables;
	Use.Name = AisleName(EAisle::Consumables);
	for (const Item& I : Items) Use.Count += I.Aisle == EAisle::Consumables ? 1 : 0;
	if (Use.Count > 0) Out.push_back(Use);
	// The contents themselves are page 1. Every chapter starts a new page; her sections follow one
	// another down the pages, each under a heading that takes a line.
	int Page = 2;
	for (Chapter& Ch : Out)
	{
		Ch.Page = Page;
		int Line = 0;
		if (Ch.Sections.empty()) Line = Ch.Count;
		for (Section& S : Ch.Sections)
		{
			if (!S.Kind.empty()) continue;
			S.Page = Page + Line / PerPage;
			Line += 1 + S.Count;
		}
		Page += std::max(1, (Line + PerPage - 1) / PerPage);
		// (Its upgrades start a new page after its parts, each family under a heading.)
		for (Section& S : Ch.Sections)
		{
			if (S.Kind.empty()) continue;
			S.Page = Page;
			int Up = 0;
			for (const Group& G : Groups(EAisle::Upgrades, S.Kind)) Up += 1 + G.Count;
			Page += std::max(1, (Up + PerPage - 1) / PerPage);
		}
	}
	return Out;
}

std::vector<int> Catalogue::Sheets(const std::vector<const Item*>& List, bool bPrinted, int PerPage, std::vector<int>* InChapter)
{
	PerPage = std::max(1, PerPage);
	std::vector<int> Out;
	if (InChapter) InChapter->clear();
	const int N = static_cast<int>(List.size());
	auto NewChapter = [&](int K) { return K == 0 || List[K]->Aisle != List[K - 1]->Aisle || List[K]->Kind != List[K - 1]->Kind; };
	auto NewSection = [&](int K) { return NewChapter(K) || List[K]->Group != List[K - 1]->Group; };
	for (int K = 0, Line = 0; K < N; ++K)
	{
		bool bNew = K == 0;
		if (bPrinted && NewChapter(K))
		{
			Line = 0;
			bNew = true;
		}
		// A section's heading takes a line (the consumables have none).
		if (bPrinted && NewSection(K) && List[K]->Aisle != EAisle::Consumables)
		{
			bNew = bNew || Line % PerPage == 0;
			++Line;
		}
		bNew = bNew || Line % PerPage == 0;
		if (bNew)
		{
			Out.push_back(K);
			if (InChapter) InChapter->push_back(Line / PerPage);
		}
		++Line;
	}
	return Out;
}

int Catalogue::PageOf(EAisle Aisle, const std::string& Kind, const std::string& Group, int PerPage) const
{
	for (const Chapter& Ch : Contents(PerPage))
	{
		if (Aisle == EAisle::Upgrades)
		{
			// (A vehicle's upgrades: the first page of that section of its chapter; a family by itself has none.)
			if (Ch.Kind != Kind || Kind.empty()) continue;
			for (const Section& S : Ch.Sections)
				if (S.Kind == Kind) return Group.empty() ? S.Page : 0;
			return 0;
		}
		if (Ch.Aisle != Aisle || Ch.Kind != Kind) continue;
		if (Group.empty()) return Ch.Page;
		for (const Section& S : Ch.Sections)
			if (S.Id == Group) return S.Page;
	}
	return 0;
}

void Catalogue::Reprice(double Prices, double Fuel)
{
	LastPrices = Prices;
	LastFuel = Fuel;
	for (Item& I : Items)
	{
		if (I.ListPrice <= 0) I.ListPrice = I.Price;
		if (I.ListPrice <= 0) continue;
		I.Price = std::max(1, static_cast<int>(std::lround(I.ListPrice * Prices * (I.bFuel ? Fuel : 1.0) * std::max(1.0, I.Premium))));
	}
}

void Catalogue::SetScarcity(const DeadIronLoop::ScarcityTuning& T)
{
	for (Item& I : Items)
	{
		if (I.Aisle != EAisle::Parts) continue;
		const std::string Place = I.Places.empty() ? std::string() : I.Places.front();
		I.bBig = T.IsBig(Place, I.Group, I.Kg);
		const DeadIronLoop::RarityRule* R = T.ScarceRule(I.Kind, Place, I.Group, I.Kg);
		const DeadIronLoop::RarityRule& Own = R ? *R : T.Rule(DeadIronLoop::ERarity::Common);
		I.bScarce = R != nullptr;
		I.Premium = R ? R->Premium : 1.0;
		I.NewIn = R ? R->NewIn : 1.0;
		I.ReconBy = R ? R->ReconBy : 1.0;
		I.UsedBy = R ? R->UsedBy : 1.0;
		I.OrderDays = I.bBig ? Own.OrderDays : 0;
		I.Supply = I.bBig ? Own.Words : std::string();
	}
	Reprice(LastPrices, LastFuel);
}

int Catalogue::ListOf(const Item& I) { return std::max(1, static_cast<int>(std::lround(I.Price / std::max(1.0, I.Premium)))); }

int Catalogue::Price(const Item& I, EGrade G) const
{
	if (G == EGrade::New || I.Aisle != EAisle::Parts) return I.Price;
	return std::max(1, static_cast<int>(std::lround(I.Price * (G == EGrade::Recon ? Recon : Used))));
}

std::vector<std::string> Catalogue::Details(const Item& I) const
{
	std::vector<std::string> D;
	D.push_back("Part number: " + I.Number);
	if (I.Aisle == EAisle::Parts)
	{
		std::string Fits = I.KindName;
		if (I.Side >= 0) Fits += I.Side == 0 ? ", its left side" : ", its right side";
		if (I.Places.size() > 1)
		{
			const std::string Stem = PlaceStem(I.Places.front());
			Fits += Stem == "plug" || Stem == "glow" ? ", any of its " + std::to_string(I.Places.size()) + " cylinders (and any " + (Stem == "plug" ? "petrol" : "diesel") + " engine's)"
				: ", any of its " + std::to_string(I.Places.size()) + " wheels";
		}
		D.push_back("Fits: " + Fits);
		std::string Weight = Trim1(I.Kg) + " kg";
		Weight += I.bCrane ? ", a job for the crane or the hoist" : (I.bTwoHands ? ", carried in both hands" : ", carried in one hand");
		D.push_back("Weight: " + Weight);
		if (I.Fixing == "hand" || I.Fixings == 0) D.push_back(I.Fixing == "hand" ? "Held by: its own weight, lifts off by hand" : "Held by: " + I.Fixing);
		else if (PlaceStem(I.Places.empty() ? std::string() : I.Places.front()) == "plug" || PlaceStem(I.Places.empty() ? std::string() : I.Places.front()) == "glow")
			D.push_back("Held by: its own thread, screwed into its head with the torque wrench");
		else D.push_back("Held by: " + std::to_string(I.Fixings) + " " + I.Fixing + (I.Fixing == "screws" ? ", the screwdriver" : ", the torque wrench"));
		if (!I.Under.empty()) D.push_back("Off first: " + Join(I.Under));
		if (!I.On.empty()) D.push_back("Hangs on: " + Join(I.On));
		if (I.bBonnet) D.push_back("Reach: with its bonnet open");
		if (I.bJack) D.push_back("Reach: with that corner jacked clear of the ground");
		if (I.bAddon) D.push_back("Extra: not on it as it comes");
		if (!I.Paints.empty()) D.push_back("Takes paint: " + Join(I.Paints));
		if (!I.Bare.empty()) D.push_back("Also: " + Join(I.Bare));
		// (Game loop L3) How easily a big part is had, and how long one takes to order when none is in.
		if (I.bBig) D.push_back("Supply: " + I.Supply + "; when none is in, an order takes " + DeadIronLoop::DaysWords(I.OrderDays) + (I.Premium > 1.001 ? ", and it costs over the list" : ""));
		D.push_back("Comes: new");
		D.push_back("Arrives: on the pallet in the shed");
	}
	else if (I.Aisle == EAisle::Upgrades)
	{
		if (!I.About.empty()) D.push_back("Does: " + I.About);
		D.push_back("Fits: " + I.KindName + (I.PointLabel.empty() ? std::string() : ", on its " + I.PointLabel));
		std::vector<std::string> Others;
		for (const std::string& K : I.FitsKinds)
			if (K != I.KindName) Others.push_back(K);
		if (!Others.empty()) D.push_back("Also made for: " + Join(Others));
		D.push_back("On sale: " + (I.Tier <= 1 ? std::string("from the start") : "once tier " + std::to_string(I.Tier) + " contracts are open"));
		std::string Weight = Trim1(I.Kg) + " kg";
		Weight += I.bCrane ? ", a job for the crane or the hoist" : (I.bTwoHands ? ", carried in both hands" : ", carried in one hand");
		D.push_back("Weight: " + Weight + "; counts against what its engine can carry");
		if (I.Fixings > 0) D.push_back("Held by: " + std::to_string(I.Fixings) + " " + I.Fixing + (I.Fixing == "screws" ? ", the screwdriver" : ", the spanner"));
		if (!I.On.empty()) D.push_back("Hangs on: " + Join(I.On));
		if (!I.Paints.empty()) D.push_back("Takes paint: " + Join(I.Paints));
		D.push_back("Wears: bent or rusted through, it does less until it is put right");
		D.push_back("Comes: new");
		D.push_back("Arrives: on the pallet in the shed");
	}
	else if (I.Aisle == EAisle::Kit && !I.Stands.empty())
	{
		if (!I.For.empty()) D.push_back("Does: " + I.For);
		D.push_back("Weight: " + Trim1(I.Kg) + " kg, pushed about on its castors");
		D.push_back("Arrives: stood on the floor beside the truck bay in the shed (one to a shed)");
	}
	else if (I.Aisle == EAisle::Kit)
	{
		D.push_back("Weight: " + Trim1(I.Kg) + " kg" + (I.bTwoHands ? ", carried in the hands" : ", goes in the pack"));
		D.push_back("Arrives: on the bench");
	}
	else
	{
		D.push_back("Pack: " + I.Pack);
		D.push_back("Holds: " + Trim1(I.Amount) + " " + I.Unit + (I.Amount == 1 ? "" : "s"));
		D.push_back("Weight: " + Trim1(I.Kg) + " kg full");
		if (!I.For.empty()) D.push_back("For: " + I.For);
		D.push_back(I.bShelf ? "Arrives: on the shed's shelf of supplies, for the whole team" : "Arrives: on the shelves");
	}
	if (!I.bSold) D.push_back("Not for sale: " + I.Why);
	return D;
}

int Catalogue::Total(const std::vector<Line>& Basket) const
{
	int Sum = 0;
	for (const Line& L : Basket)
		if (const Item* I = Find(L.Sku)) Sum += Price(*I, L.Grade) * std::max(0, L.Count);
	return Sum;
}

ERefusal Catalogue::CanOrder(const std::vector<Line>& Basket, int Purse) const
{
	if (Basket.empty()) return ERefusal::Empty;
	for (const Line& L : Basket)
	{
		const Item* I = Find(L.Sku);
		if (!I) return ERefusal::NoSuchItem;
		if (!I->bSold) return ERefusal::NotSold;
		if (L.Count < 1 || L.Count > 99) return ERefusal::BadCount;
		if (!L.Place.empty() && std::find(I->Places.begin(), I->Places.end(), L.Place) == I->Places.end()) return ERefusal::NoSuchPlace;
	}
	return Total(Basket) > Purse ? ERefusal::CantAfford : ERefusal::None;
}

std::string Catalogue::PlaceOf(const Line& L) const
{
	const Item* I = Find(L.Sku);
	if (!I || I->Places.empty()) return std::string();
	return !L.Place.empty() && std::find(I->Places.begin(), I->Places.end(), L.Place) != I->Places.end() ? L.Place : I->Places.front();
}

int Catalogue::RefundFor(const Line& L) const
{
	const Item* I = Find(L.Sku);
	return I ? Price(*I, L.Grade) * std::max(0, L.Count) : 0;
}

std::string TierWhy(const Item& I, int TierOpen)
{
	if (I.Tier <= TierOpen) return std::string();
	return "Not sold to you yet: it comes on sale once tier " + std::to_string(I.Tier) + " contracts are open (your reputation opens tiers).";
}
} // namespace DeadIronShop
