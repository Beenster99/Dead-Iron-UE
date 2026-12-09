#include "Loop/History.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <sstream>

#include "Loop/Words.h"
#include "Vehicle/SimJson.h"
#include "Workshop/PartsRegister.h"

namespace DeadIronLoop
{
namespace
{
const char* const OriginWords[] = {"unknown", "start", "bought", "wreck"};
const char* const FateWords[] = {"original", "reused", "renewed", "salvaged"};
} // namespace

const char* OriginWord(EOrigin O) { return OriginWords[size_t(O) < 4 ? size_t(O) : 0]; }
EOrigin OriginOf(const std::string& Word)
{
	for (size_t I = 0; I < 4; ++I)
		if (Word == OriginWords[I]) return EOrigin(I);
	return EOrigin::Unknown;
}
const char* FateWord(EFate F) { return FateWords[size_t(F) < 4 ? size_t(F) : 0]; }
EFate FateOf(const std::string& Word)
{
	for (size_t I = 0; I < 4; ++I)
		if (Word == FateWords[I]) return EFate(I);
	return EFate::Original;
}

// ----- a part's tag -----

bool PartTag::operator==(const PartTag& O) const
{
	return Kind == O.Kind && Place == O.Place && From == O.From && FromKind == O.FromKind && Fate == O.Fate && bFromWreck == O.bFromWreck && bNew == O.bNew && bWorked == O.bWorked;
}

PartTag PartTag::New(const std::string& Kind, const std::string& Place)
{
	PartTag T;
	T.Kind = Kind;
	T.Place = Place;
	T.Fate = EFate::Renewed;
	T.bNew = true;
	return T;
}

std::string PartTag::Save() const
{
	if (Kind.empty() && Place.empty()) return std::string();
	LineOut W;
	W.S(Kind).S(Place).S(From).S(FromKind).S(FateWord(Fate)).B(bFromWreck).B(bNew).B(bWorked);
	return W.Str();
}

bool PartTag::Load(const std::string& Text)
{
	LineIn L(Text);
	if (!L.More()) return false;
	Kind = L.S();
	Place = L.S();
	From = L.S();
	FromKind = L.S();
	Fate = FateOf(L.S());
	bFromWreck = L.B();
	bNew = L.B();
	bWorked = L.B();
	return true;
}

std::string PartTag::Words() const
{
	if (bNew) return "new";
	if (bFromWreck) return "off a wreck";
	if (!From.empty()) return "used";
	return std::string();
}

bool PlaceRecord::operator==(const PlaceRecord& O) const
{
	return Fate == O.Fate && From == O.From && FromKind == O.FromKind && bFromWreck == O.bFromWreck && bWorked == O.bWorked;
}

double Counts::Restored() const
{
	if (Places <= 0) return 0;
	return std::min(1.0, double(Hand) / double(Places));
}

bool HistoryTuning::Load(const DeadIronSim::Json& J)
{
	MinKg = J.Num("minKg", MinKg);
	RestoredShare = J.Num("restoredShare", RestoredShare);
	WreckAge = J.Num("wreckAge", WreckAge);
	return true;
}

// ----- a truck's history -----

bool History::operator==(const History& O) const
{
	return Origin == O.Origin && Lie == O.Lie && Condition == O.Condition && Age == O.Age && Hour == O.Hour && Restorers == O.Restorers &&
		Places == O.Places;
}

void History::Became(EOrigin O, const std::string& InCondition, double InAge, double InHour, const std::string& InLie)
{
	if (Origin != EOrigin::Unknown || O == EOrigin::Unknown) return;
	Origin = O;
	Condition = InCondition;
	Age = InAge;
	Hour = InHour;
	Lie = InLie;
}

void History::WorkedBy(const std::string& Who)
{
	if (Who.empty()) return;
	if (std::find(Restorers.begin(), Restorers.end(), Who) == Restorers.end()) Restorers.push_back(Who);
}

PartTag History::TakeOff(const std::string& Self, const std::string& Kind, const std::string& Id, bool bWreck)
{
	PartTag T;
	T.Kind = Kind;
	T.Place = Id;
	T.From = Self;
	T.FromKind = Kind;
	const auto It = Places.find(Id);
	if (It == Places.end())
	{
		// Its own part, never off it: a wreck's own if it is a wreck.
		T.Fate = EFate::Original;
		T.bFromWreck = bWreck;
	}
	else
	{
		const PlaceRecord& R = It->second;
		T.Fate = R.Fate;
		T.bWorked = R.bWorked;
		// (Its own part, reused, is still a wreck's own if it is a wreck; a salvaged one keeps its own flag;
		// a new one put on a wreck is not a wreck's part.)
		T.bFromWreck = R.Fate == EFate::Salvaged ? R.bFromWreck : (R.Fate == EFate::Renewed ? false : bWreck);
		// A renewed part off it again is a nearly new part, but no longer new from the book.
		if (R.Fate == EFate::Salvaged && !R.From.empty())
		{
			// (Where it came from first is kept: L3's wants and L4's originality read the first truck.)
			T.From = R.From;
			T.FromKind = R.FromKind.empty() ? Kind : R.FromKind;
		}
		Places.erase(It);
	}
	// Off it, the place holds nothing (Count reads it as missing from Gone). Its own part coming back to
	// its own place is told by its tag: From this truck, Place this place.
	return T;
}

void History::Fit(const std::string& Self, const std::string& Kind, const std::string& Id, const PartTag& Tag)
{
	PlaceRecord R;
	R.bWorked = Tag.bWorked;
	if (Tag.bNew)
	{
		R.Fate = EFate::Renewed;
	}
	else if (Tag.From == Self && Tag.Place == Id && Tag.Kind == Kind)
	{
		// Its own part back in its own place: an original one is now reused; anything else keeps what it was.
		R.Fate = Tag.Fate == EFate::Original ? EFate::Reused : Tag.Fate;
		if (R.Fate == EFate::Salvaged)
		{
			R.bFromWreck = Tag.bFromWreck;
			R.FromKind = Tag.FromKind;
		}
	}
	else if (Tag.Kind.empty() && Tag.From.empty())
	{
		// A part with no tag (from before L0, or a test's): the most a history can say is that it is not hers.
		R.Fate = EFate::Salvaged;
	}
	else
	{
		R.Fate = EFate::Salvaged;
		R.From = Tag.From;
		R.FromKind = Tag.FromKind.empty() ? Tag.Kind : Tag.FromKind;
		R.bFromWreck = Tag.bFromWreck;
	}
	Places[Id] = R;
}

void History::Worked(const std::string& Id)
{
	Places[Id].bWorked = true;
}

const PlaceRecord* History::Find(const std::string& Id) const
{
	const auto It = Places.find(Id);
	return It == Places.end() ? nullptr : &It->second;
}

EFate History::FateAt(const std::string& Id) const
{
	const PlaceRecord* R = Find(Id);
	return R ? R->Fate : EFate::Original;
}

Counts History::Count(const DeadIronWorkshop::Register& Reg, const std::vector<std::string>& Gone, const HistoryTuning& T) const
{
	Counts C;
	const std::vector<std::string> AtStart = Reg.GoneAtStart();
	for (const DeadIronWorkshop::Place& P : Reg.Places)
	{
		if (!P.Upgrade.empty() || P.bLeftOff || P.bAddon || P.Mass < T.MinKg) continue;
		// (A place of the other fuel, or a second engine's, is not hers unless something is in it.)
		const bool bGone = std::find(Gone.begin(), Gone.end(), P.Id) != Gone.end();
		if (bGone && (!P.Fuel.empty() || !P.Instead.empty() || Reg.IsEngine(P)) &&
			std::find(AtStart.begin(), AtStart.end(), P.Id) != AtStart.end())
			continue;
		++C.Places;
		const PlaceRecord* R = Find(P.Id);
		if (bGone)
		{
			++C.Missing;
			continue;
		}
		const EFate F = R ? R->Fate : EFate::Original;
		switch (F)
		{
		case EFate::Original: ++C.Original; break;
		case EFate::Reused: ++C.Reused; break;
		case EFate::Renewed: ++C.Renewed; break;
		case EFate::Salvaged:
			++C.Salvaged;
			if (R && R->bFromWreck) ++C.FromWreck;
			break;
		}
		if (R && R->bWorked) ++C.Worked;
		// (A place is the team's work if anything of theirs is in it, or they worked on what is.)
		if (F != EFate::Original || (R && R->bWorked)) ++C.Hand;
	}
	return C;
}

bool History::OwnRestoration(const DeadIronWorkshop::Register& R, const std::vector<std::string>& Gone, const HistoryTuning& T) const
{
	if (Origin != EOrigin::Wreck) return false;
	return Count(R, Gone, T).Restored() >= T.RestoredShare;
}

std::string History::Save() const
{
	LineOut W;
	W.Key("origin").S(OriginWord(Origin)).S(Condition).D(Age).D(Hour).S(Lie).End();
	if (!Restorers.empty())
	{
		W.Key("restorers");
		for (const std::string& R : Restorers) W.S(R);
		W.End();
	}
	for (const auto& KV : Places)
	{
		const PlaceRecord& R = KV.second;
		W.Key("place").S(KV.first).S(FateWord(R.Fate)).S(R.From).S(R.FromKind).B(R.bFromWreck).B(R.bWorked).End();
	}
	return W.Str();
}

bool History::Load(const std::string& Text)
{
	bool bAny = false;
	std::istringstream In(Text);
	std::string Row;
	bool bPlaces = false;
	while (std::getline(In, Row))
	{
		LineIn L(Row);
		if (!L.More()) continue;
		const std::string Key = L.Word();
		if (Key == "origin")
		{
			Origin = OriginOf(L.S());
			Condition = L.S();
			Age = L.D();
			Hour = L.D();
			Lie = L.S();
			bAny = true;
		}
		else if (Key == "restorers")
		{
			Restorers.clear();
			while (L.More()) Restorers.push_back(L.S());
			bAny = true;
		}
		else if (Key == "place")
		{
			// (The places are the text's whole list: the first one read clears what was there.)
			if (!bPlaces) Places.clear();
			bPlaces = true;
			const std::string Id = L.S();
			PlaceRecord R;
			R.Fate = FateOf(L.S());
			R.From = L.S();
			R.FromKind = L.S();
			R.bFromWreck = L.B();
			R.bWorked = L.B();
			if (!Id.empty()) Places[Id] = R;
			bAny = true;
		}
	}
	// A history with an origin line and no places has none.
	if (bAny && !bPlaces) Places.clear();
	return bAny;
}

std::string History::Words(const DeadIronWorkshop::Register& R, const std::vector<std::string>& Gone, const HistoryTuning& T, const std::string& KindName) const
{
	std::string O;
	char B[256];
	switch (Origin)
	{
	case EOrigin::Unknown: O = "Not the yard's."; break;
	case EOrigin::Start: O = "The truck the yard started with."; break;
	case EOrigin::Bought:
		O = Condition.empty() ? std::string("Bought off the order board.") : "Bought off the order board (" + Condition + ").";
		break;
	case EOrigin::Wreck:
	{
		O = "Recovered as a wreck";
		if (!Lie.empty()) O += " (" + Lie + ")";
		O += ".";
		break;
	}
	}
	const Counts C = Count(R, Gone, T);
	if (C.Places > 0)
	{
		std::snprintf(B, sizeof B, " Restored %d%%", int(std::lround(C.Restored() * 100.0)));
		O += B;
		std::vector<std::string> Bits;
		auto Bit = [&](int N, const char* What) {
			if (N <= 0) return;
			std::snprintf(B, sizeof B, "%d %s", N, What);
			Bits.push_back(B);
		};
		Bit(C.Renewed, "new");
		Bit(C.Reused, "reused");
		Bit(C.Salvaged, C.Salvaged == 1 ? "from another truck" : "from other trucks");
		Bit(C.FromWreck, C.FromWreck == 1 ? "of those off a wreck" : "of those off wrecks");
		Bit(C.Worked, "worked on");
		Bit(C.Missing, "missing");
		for (size_t I = 0; I < Bits.size(); ++I) O += (I ? ", " : ": ") + Bits[I];
		O += ".";
	}
	if (OwnRestoration(R, Gone, T)) O += " The yard's own restoration" + (KindName.empty() ? std::string() : ": a " + KindName + " brought back from a wreck") + ".";
	if (!Restorers.empty())
	{
		O += " Worked on by ";
		for (size_t I = 0; I < Restorers.size(); ++I)
		{
			if (I > 0) O += I + 1 == Restorers.size() ? " and " : ", ";
			O += Restorers[I];
		}
		O += ".";
	}
	return O;
}
} // namespace DeadIronLoop
