#include "Sim/Contracts/Pinboard.h"

#include <algorithm>
#include <cstdint>
#include <set>

namespace DeadIronContracts
{
namespace
{
// A steady number in -1..1 from a contract's id (so a note hangs the same on every machine).
double PinNoise(int Id, int Salt)
{
	uint32_t H = uint32_t(Id) * 2654435761u + uint32_t(Salt) * 40503u;
	H ^= H >> 15;
	H *= 2246822519u;
	H ^= H >> 13;
	return double(H % 2001u) / 1000.0 - 1.0;
}

// (Counts letters, not bytes: "£" is two bytes.)
int PinLetters(const std::string& S)
{
	int N = 0;
	for (unsigned char C : S)
		if ((C & 0xC0) != 0x80) ++N;
	return N;
}
} // namespace

std::vector<std::string> PinWrap(const std::string& Text, int Chars, int MaxLines)
{
	std::vector<std::string> Lines;
	if (Chars < 4 || MaxLines < 1) return Lines;
	std::string Line;
	bool bCut = false;
	size_t I = 0;
	while (I < Text.size())
	{
		while (I < Text.size() && (Text[I] == ' ' || Text[I] == '\n')) ++I;
		size_t J = I;
		while (J < Text.size() && Text[J] != ' ' && Text[J] != '\n') ++J;
		if (J == I) break;
		const std::string Word = Text.substr(I, J - I);
		I = J;
		if (!Line.empty() && PinLetters(Line) + 1 + PinLetters(Word) > Chars)
		{
			if (int(Lines.size()) + 1 >= MaxLines)
			{
				bCut = true;
				break;
			}
			Lines.push_back(Line);
			Line.clear();
		}
		Line += (Line.empty() ? "" : " ") + Word;
	}
	if (!Line.empty()) Lines.push_back(Line);
	if (bCut && !Lines.empty()) Lines.back() += "...";
	return Lines;
}

const std::vector<PinNote>& Pinboard::Pin(const std::vector<PinIn>& In)
{
	Out.clear();
	Off = 0;
	std::vector<const PinIn*> Live;
	std::set<int> Ids;
	for (const PinIn& P : In)
		if ((P.At == Stage::Offered || P.At == Stage::Taken) && Ids.insert(P.Id).second) Live.push_back(&P);
	// Notes whose contracts are over come down, and their places are free again.
	for (auto It = SlotOf.begin(); It != SlotOf.end();)
		It = Ids.count(It->first) ? std::next(It) : SlotOf.erase(It);
	std::set<int> Used;
	for (const auto& KV : SlotOf) Used.insert(KV.second);
	std::vector<const PinIn*> New;
	for (const PinIn* P : Live)
		if (!SlotOf.count(P->Id)) New.push_back(P);
	std::stable_sort(New.begin(), New.end(), [](const PinIn* A, const PinIn* B) {
		if ((A->At == Stage::Taken) != (B->At == Stage::Taken)) return A->At == Stage::Taken;
		return A->Id < B->Id;
	});
	for (const PinIn* P : New)
	{
		int Slot = 0;
		while (Slot < Slots() && Used.count(Slot)) ++Slot;
		if (Slot >= Slots())
		{
			++Off;
			continue;
		}
		Used.insert(Slot);
		SlotOf[P->Id] = Slot;
	}

	const double CellW = Tune.CorkW / Tune.Cols, CellH = Tune.CorkH / Tune.Rows;
	for (const PinIn* P : Live)
	{
		const auto It = SlotOf.find(P->Id);
		if (It == SlotOf.end()) continue;
		PinNote N;
		N.Id = P->Id;
		N.Slot = It->second;
		N.bSlip = P->From != Source::Board;
		N.W = N.bSlip ? Tune.SlipW : Tune.SheetW;
		N.H = N.bSlip ? Tune.SlipH : Tune.SheetH;
		N.Tilt = 2.5 * PinNoise(P->Id, 1);
		// As far off the middle of its place as leaves it wholly on the cork and clear of its neighbours.
		const double RoomX = std::max(0.0, (CellW - N.W) / 2.0 - 0.007), RoomY = std::max(0.0, (CellH - N.H) / 2.0 - 0.005);
		const int Col = N.Slot % Tune.Cols, Row = N.Slot / Tune.Cols;
		N.X = (Col + 0.5) * CellW + RoomX * PinNoise(P->Id, 2);
		N.Y = Tune.CorkH - (Row + 0.5) * CellH + RoomY * PinNoise(P->Id, 3);
		N.bTaken = P->At == Stage::Taken;
		N.bLate = N.bTaken && P->WorkSeconds > 0.0 && P->WorkLeft < 0.0;

		N.Title = PinWrap(P->Title, Tune.TitleChars, Tune.TitleLines);
		// (In words: the world's lettering has no pound sign.)
		N.Body.push_back(P->Parts > 0 ? "Pays " + std::to_string(P->Pay) + " pounds labour, plus " + std::to_string(P->Parts) + " for the parts, tier " + std::to_string(P->Tier)
								   : "Pays " + std::to_string(P->Pay) + " pounds, tier " + std::to_string(P->Tier));
		std::string From = P->Caller;
		if (!P->Where.empty()) From += (From.empty() ? "" : ", ") + P->Where;
		for (const std::string& L : PinWrap(From, Tune.BodyChars, Tune.WhereLines)) N.Body.push_back(L);
		for (const std::string& L : PinWrap(P->Brief, Tune.BodyChars, Tune.BriefLines)) N.Body.push_back(L);
		if (N.bTaken)
		{
			N.Stamp = P->TakenBy.empty() ? std::string("TAKEN") : "TAKEN: " + P->TakenBy;
			N.Body.push_back(P->WorkSeconds <= 0.0 ? std::string("No hurry.") : N.bLate ? std::string("LATE: pays less by the minute") : TimeLeft(P->WorkLeft) + " left");
		}
		else
		{
			N.Body.push_back(P->WorkSeconds > 0.0 ? TimeLeft(P->WorkSeconds) + " to do it" : std::string("No hurry once taken"));
			N.Body.push_back(P->BoardLeft > 0.0 ? "Up for " + TimeLeft(P->BoardLeft) + " more" : std::string("Up until taken"));
		}
		Out.push_back(N);
	}
	std::sort(Out.begin(), Out.end(), [](const PinNote& A, const PinNote& B) { return A.Slot < B.Slot; });
	return Out;
}
} // namespace DeadIronContracts
