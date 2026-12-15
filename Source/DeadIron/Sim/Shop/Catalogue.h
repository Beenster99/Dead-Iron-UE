// The Shed Shop's catalogue, plain C++17 with no Unreal types (Docs/Shop.md).
//
// One list of everything the team can buy, made from what the game already knows, so nothing is
// written twice: every place on every kind of vehicle where a part comes off (the workshop's parts
// register, Data/Vehicles/<kind>/vehicle.json), what has a model but does not come off on its own
// yet (a tank's road wheels: listed, not sold, until it does), every tool and piece of kit (Data/Kit/items.json), and
// the consumables (Data/Shop/shop.json). A part added to a vehicle is in the shop by itself.
//
// Prices are Data/Shop/prices.json: original Dead Iron's lists and rules (CONFIG.shop and
// CONFIG.catalogue at 64766a9), scaled to what contracts pay. Money itself is the contract core's
// purse (Sim/Contracts): this file works out what things cost, the shop's Unreal side charges it.
//
// The page is Torque Shed's parts computer (torque-shed-ue Shed/TorquePartsComputer): aisles, groups,
// a list with filters and an order, and the one picked with what the catalogue knows of it.
#pragma once

#include <functional>
#include <map>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json;
}
namespace DeadIronLoop
{
struct ScarcityTuning;
}

namespace DeadIronShop
{
// (Upgrades last in the enum so stored values keep their meaning; the book binds them after the
// vehicles' parts and before the kit: AisleOrder.)
enum class EAisle { Parts, Kit, Consumables, Upgrades };
const char* AisleName(EAisle A);
int AisleOrder(EAisle A);

// The three ways a part comes (Dead Iron): new from the makers, reconditioned (sound, aged), or used
// (cheap, worn, with something wrong). What there is of each on a day, how a second-hand one arrives
// and what a part sells for: Shop/Trade.h.
enum class EGrade { New, Recon, Used };
const char* GradeName(EGrade G);

struct Item
{
	std::string Sku;       // unique and stable: "ranger/doorL", "kit/spanner", "use/diesel"
	std::string Number;    // the parts book's number: "RG-014", "K-003", "C-021"
	EAisle Aisle = EAisle::Parts;
	std::string Name;      // "Driver's door"
	std::string Group;     // a shop.json group id ("doors"), a kit category ("tool"), or "" for consumables
	double Kg = 0;
	int Price = 0;         // new, whole pounds (on the game's Economy level: Catalogue::Reprice)
	int ListPrice = 0;     // new, as prices.json and shop.json set it (Price at the Fair level)
	bool bFuel = false;    // diesel or petrol: the Economy level's fuel price applies too
	bool bSold = true;     // false: shown but not for sale yet (Why says why)
	std::string Why;

	// A part.
	std::string Kind;                  // the vehicle kind it is for
	std::string KindName;              // "Ranger"
	std::vector<std::string> Places;   // the places it goes: {"doorL"}, a wheel {"wheel0".."wheel3"}
	std::string Model;                 // its mesh under Data/: "Vehicles/ranger/parts/doorL.glb"
	std::string Family;                // "starter heavy" when it is priced as a family part, else ""
	int Side = -1;                     // 0 her left, 1 her right
	std::string Fixing;                // "bolts", "screws", "hand"
	int Fixings = 0;                   // how many
	std::vector<std::string> Under;    // what must come off first (labels)
	std::vector<std::string> On;       // what it hangs on (labels)
	bool bBonnet = false;              // only got at with her bonnet open
	bool bJack = false;                // a road wheel: that corner jacked clear
	bool bCrane = false;               // too heavy for hands
	bool bTwoHands = false;
	bool bAddon = false;               // not on her as she comes
	std::vector<std::string> Paints;   // the surfaces that take paint ("paint", "paint_frame")
	std::vector<std::string> Bare;     // the rest ("glass", "rubber")

	// A vehicle upgrade (Docs/VehicleUpgrades.md), on its own aisle: a line for each kind it goes on
	// (15 Dec 2026: the book has a section per vehicle, each with that vehicle's own model and caption).
	// Kind is that vehicle (its model in the picture and on the pallet); Places its place "upg_<id>", the
	// same on each. Sku "upgrade/<id>/<kind>"; "upgrade/<id>" still finds the first kind's line.
	std::string Upgrade;
	std::vector<std::string> FitsKinds;   // the names of every vehicle it is made for
	std::string PointLabel, About;
	// (V6) The contract tier (1..5) from which it is sold: the book shows it before, but won't take an
	// order for it until the team's reputation has opened that tier (TierWhy).
	int Tier = 1;

	// Kit: its Data/Kit/items.json id. A consumable: the kit thing it comes as ("" if none), the tool
	// it feeds, what is in a pack, and its spray colour or coat.
	std::string KitId, Tool, Pack, Unit, For, Coat;
	// Shed equipment on the Kit aisle that is its own machine, not a thing of the kit: the shed's
	// order sheet offer it stands (Sim/Shed/Orders.h, "crane" for the engine crane). Ordered through
	// UDIShedSubsystem::HostOrderIn, which charges its own price (Data/Contracts/prices.json).
	std::string Stands;
	double Amount = 0;
	int Colour = -1;
	// A consumable that goes on the shed's shelf of supplies (Shop/Supplies.h) and not into the hands:
	// primer, a colour, a top coat. Shelf is its name there ("primer", "paint7").
	bool bShelf = false;
	std::string Shelf;

	// (Game loop L3, Docs/RestoreOrBreak.md) A big part (an engine, a gearbox, an axle, a cab or body panel,
	// glass), and whether it is scarce: big, of a kind that isn't common (Sim/Loop/Scarcity.h). A scarce part
	// costs its Premium over the list in every grade, the makers have one on NewIn of days, Mr Hughes's
	// chances are times ReconBy and UsedBy, and one not in today comes to order in OrderDays shop days.
	// Supply: the book's words ("hard to come by"). Set by Catalogue::SetScarcity; as below without it.
	bool bBig = false, bScarce = false;
	double Premium = 1, NewIn = 1, ReconBy = 1, UsedBy = 1;
	int OrderDays = 0;
	std::string Supply;
};

struct Group
{
	std::string Id, Name;
	int Count = 0;
};

// How a list is ordered (Torque Shed's 0 the shop's, 1 cheapest, 2 dearest, 3 lightest).
enum class ESort { Shop, Cheapest, Dearest, Lightest };

struct Filter
{
	EAisle Aisle = EAisle::Parts;
	std::string Kind;      // parts: a vehicle kind, "" for all
	std::string Group;     // "" for all
	// Several at once (the book's drop-downs): a part passes if its kind is Kind or one of Kinds, or both
	// are empty; groups the same.
	std::vector<std::string> Kinds, Groups;
	int Side = -1;         // -1 either
	bool bSoldOnly = false;
	std::string Search;    // words that must all be in its name, number, kind or group
	ESort Sort = ESort::Shop;
};

// The book's contents page: a chapter for each vehicle with parts (its upgrades the last section, on pages of
// their own after its parts: Section::Kind), then the kit and the consumables;
// each chapter's sections (shop.json groups, in its order) with how many lines and the page it is on.
struct Section
{
	std::string Id, Name;
	std::string Kind;      // a vehicle's upgrades, the last section of its chapter (Id empty): that vehicle's kind
	int Count = 0, Page = 0;
};
struct Chapter
{
	EAisle Aisle = EAisle::Parts;
	std::string Kind, Name;    // Kind: a vehicle's ("" for kit and consumables)
	int Count = 0, Page = 0;
	std::vector<Section> Sections;
};

// A basket's line, and what stops an order.
struct Line
{
	std::string Sku;
	int Count = 1;
	EGrade Grade = EGrade::New;
	std::string Place;     // a part sold for several places (a road wheel): which one it is for ("": its first)
};
enum class ERefusal { None, Empty, NoSuchItem, NotSold, BadCount, CantAfford, NoSuchPlace };
const char* RefusalText(ERefusal R);

class Catalogue
{
public:
	// Shop: Data/Shop/shop.json. Prices: Data/Shop/prices.json. Index: Data/Vehicles/index.json.
	// Vehicle(kind, Out): that kind's vehicle.json. Kit: Data/Kit/items.json. HandMost and OneHand: the
	// workshop's lifting limits (Sim/Workshop Tuning). False, and Error says why, if it does not hold together.
	bool Build(const DeadIronSim::Json& Shop, const DeadIronSim::Json& Prices, const DeadIronSim::Json& Index,
		const std::function<bool(const std::string&, DeadIronSim::Json&)>& Vehicle, const DeadIronSim::Json& Kit,
		std::string* Error = nullptr, double HandMost = 150, double OneHand = 20);
	// From the Data folder ("Data" from the repository root; the game passes its own).
	bool BuildFromFiles(const std::string& DataDir, std::string* Error = nullptr);

	const std::vector<Item>& All() const { return Items; }
	const Item* Find(const std::string& Sku) const;
	// The part sold for a kind's place ("ranger", "wheel2"), or null.
	const Item* ForPlace(const std::string& Kind, const std::string& Place) const;
	// What a set of a kind's places costs new at the Fair level (list prices, whatever the game's level):
	// a contract's parts at book price (Contracts TypeDef::PartsPlaces). A place with no part in the book
	// is added to Missing (when given) and counts nothing.
	int ListTotal(const std::string& Kind, const std::vector<std::string>& Places, std::vector<std::string>* Missing = nullptr) const;
	// The vehicle kinds with parts, in the index's order (the Ranger first), with their names.
	const std::vector<std::pair<std::string, std::string>>& Kinds() const { return KindList; }
	// The groups an aisle shows (parts and upgrades: for Kind, "" all kinds), with how many are in each; empty ones left out.
	std::vector<Group> Groups(EAisle Aisle, const std::string& Kind = std::string()) const;
	// The contents (PerPage lines to a page, a section's heading taking one; every chapter starts a new
	// page and her sections follow on down it; the contents themselves are page 1).
	std::vector<Chapter> Contents(int PerPage) const;
	// A list (as List gives it) cut into the book's sheets: the index each sheet starts at, and (InChapter)
	// which page of its chapter each one is. bPrinted (the book's own order): every chapter starts a sheet
	// and each section's heading takes a line; else PerPage lines a sheet.
	static std::vector<int> Sheets(const std::vector<const Item*>& List, bool bPrinted, int PerPage, std::vector<int>* InChapter = nullptr);
	// The page a section starts on, 0 if there is no such section.
	int PageOf(EAisle Aisle, const std::string& Kind, const std::string& Group, int PerPage) const;
	// The list for a filter, in its order (parts: by vehicle, then by section, as the book is bound).
	std::vector<const Item*> List(const Filter& F) const;

	// What it costs in a grade (reconditioned and used are a share of new, never under a pound).
	int Price(const Item& I, EGrade G = EGrade::New) const;
	// What the catalogue knows of it, a "Label: value" line each, in plain words (Torque Shed's PartDetails).
	std::vector<std::string> Details(const Item& I) const;

	// A basket: its total, and why it cannot be ordered with Purse pounds (None: it can).
	int Total(const std::vector<Line>& Basket) const;
	ERefusal CanOrder(const std::vector<Line>& Basket, int Purse) const;
	// The place a line's part is for: its own, or the item's first ("" for kit and consumables).
	std::string PlaceOf(const Line& L) const;
	// What comes back for one put back unused (all of what was paid).
	int RefundFor(const Line& L) const;

	// The book shows only what the team has discovered (new vehicles plan N0b, Docs/Discovery.md): the
	// kinds it leaves out on this machine. Their parts are not listed (looked up or browsed), their chapter
	// is not in the contents and they are not in ShownKinds. Kinds() still names every kind; Find and
	// ForPlace still find their parts (a wreck's value, a part already in the yard). Empty: all shown.
	void Hide(const std::vector<std::string>& Kinds) { HiddenKinds = Kinds; }
	// A kind shown under another name everywhere in the book (a V3 variant marked "only" replaced its base
	// kind: the Surveyor is the Carrick Surveyor III). Full is index.json-style, "Name: about"; only Name is used.
	void RenameKind(const std::string& Kind, const std::string& Full);
	bool Hidden(const std::string& Kind) const;
	std::vector<std::pair<std::string, std::string>> ShownKinds() const;

	double Scale() const { return PriceScale; }
	// Every price on an Economy level (Contracts/Economy.h): list price times Prices, fuel times Fuel as
	// well, to the nearest pound, never under one. 1, 1 puts the list prices back.
	void Reprice(double Prices, double Fuel);
	// (Game loop L3) Marks every part big or scarce by those rules, and prices it again with its premium.
	void SetScarcity(const DeadIronLoop::ScarcityTuning& T);
	// What it costs new without its scarcity's premium (what Mr Hughes pays on).
	static int ListOf(const Item& I);

private:
	std::vector<Item> Items;
	std::map<std::string, size_t> BySku;
	std::vector<std::pair<std::string, std::string>> KindList;
	std::vector<std::string> HiddenKinds;
	std::vector<Group> PartGroups, KitGroups, UpgradeGroups;
	double PriceScale = 1, Recon = 0.45, Used = 0.25;
	double LastPrices = 1, LastFuel = 1;
};

// (V6) Why an item is not sold to a team whose contracts are open to TierOpen ("" if it is).
std::string TierWhy(const Item& I, int TierOpen);
// "wheel12" -> "wheel"; "doorL" stays.
std::string PlaceStem(const std::string& Place);
// Does a shop.json pattern ("lamp*", "roof", "*") take this place id?
bool Matches(const std::string& Pattern, const std::string& Place);
} // namespace DeadIronShop
