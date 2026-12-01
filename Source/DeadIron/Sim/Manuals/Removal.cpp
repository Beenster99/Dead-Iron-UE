#include "Manuals/Removal.h"

#include "Workshop/PartsRegister.h"

#include <algorithm>

namespace DeadIronManuals
{
using namespace DeadIronWorkshop;

std::string Step::Text() const
{
	return (Kind == EKind::Open ? "open:" : Kind == EKind::Tip ? "tip:" : Kind == EKind::Jack ? "jack:" : "off:") + Id;
}

bool Step::Parse(const std::string& S, Step& Out)
{
	const size_t C = S.find(':');
	if (C == std::string::npos) return false;
	const std::string K = S.substr(0, C);
	Out.Id = S.substr(C + 1);
	if (K == "open") Out.Kind = EKind::Open;
	else if (K == "tip") Out.Kind = EKind::Tip;
	else if (K == "jack") Out.Kind = EKind::Jack;
	else if (K == "off") Out.Kind = EKind::Off;
	else return false;
	return !Out.Id.empty();
}

namespace
{
struct Freer
{
	const Register& R;
	Teardown T;
	std::vector<Step> Steps;
	std::string Error;
	int Depth = 0;

	explicit Freer(const Register& InR) : R(InR) { T.Start(InR); }

	bool Has(const std::string& Id) const
	{
		for (const Step& S : Steps)
			if (S.Id == Id) return true;
		return false;
	}

	// Ready Id to be lifted: what is in its way off, its bonnet open, its corner jacked.
	bool Free(const Place& P)
	{
		if (++Depth > 64)
		{
			Error = "the parts' `under` and `on` lists go round in a circle at " + P.Id;
			return false;
		}
		for (const std::string& W : T.InTheWay(P))
		{
			const Place* Q = R.Find(W);
			if (!Q || !Free(*Q) || !Off(*Q)) return false;
		}
		if (P.bOpen && !T.BonnetOpen())
		{
			bool bDone = false;
			for (const Place& B : R.Places)
				if ((B.Drawn == EDrawn::Bonnet || B.Drawn == EDrawn::Lid) && B.bHinged && !T.IsGone(B.Id) && T.SetOpen(B.Id, true))
				{
					Steps.push_back({Step::EKind::Open, B.Id, false});
					bDone = true;
					break;
				}
			// (No bonnet panel: the cab tips forward instead, Teardown::BonnetOpen.)
			bool bPanel = false;
			for (const Place& B : R.Places) bPanel = bPanel || B.Drawn == EDrawn::Bonnet || B.Drawn == EDrawn::Lid;
			if (!bDone && !bPanel)
			{
				T.bCabUp = true;
				Steps.push_back({Step::EKind::Tip, "cab", false});
				bDone = true;
			}
			if (!bDone)
			{
				Error = P.Id + " needs the bonnet open, and there is no bonnet panel to open";
				return false;
			}
		}
		if (P.Wheel >= 0 && !T.WheelFree(P))
		{
			T.Jacked.insert(P.Wheel);
			if (T.WheelLoad.size() <= size_t(P.Wheel)) T.WheelLoad.resize(size_t(P.Wheel) + 1, 0.0);
			T.WheelLoad[size_t(P.Wheel)] = 0.0;
			Steps.push_back({Step::EKind::Jack, P.Id, false});
		}
		--Depth;
		return true;
	}

	bool Off(const Place& P)
	{
		if (T.IsGone(P.Id)) return true;
		T.Unbolted[P.Id] = Teardown::AllOut(P);
		const bool bCrane = P.Mass > T.Tune.HandMost;
		const ERefusal Why = T.TakeOff(P.Id, bCrane);
		if (Why != ERefusal::None)
		{
			Error = P.Id + " won't come off: " + RefusalText(Why);
			return false;
		}
		Steps.push_back({Step::EKind::Off, P.Id, bCrane});
		return true;
	}
};
} // namespace

std::vector<Step> RemoveFirst(const Register& R, const std::string& Id, std::string* Error)
{
	const Place* P = R.Find(Id);
	if (!P)
	{
		if (Error) *Error = "no part " + Id;
		return {};
	}
	Freer F(R);
	if (!F.Free(*P))
	{
		if (Error) *Error = F.Error;
		return {};
	}
	return F.Steps;
}

bool FreesIt(const Register& R, const std::string& Id, const std::vector<Step>& Steps, std::string* Why)
{
	auto Say = [Why](const std::string& S) { if (Why) *Why = S; return false; };
	const Place* P = R.Find(Id);
	if (!P) return Say("no part " + Id);
	Teardown T;
	T.Start(R);
	for (const Step& S : Steps)
	{
		if (S.Kind == Step::EKind::Tip)
		{
			T.bCabUp = true;
			continue;
		}
		const Place* Q = R.Find(S.Id);
		if (!Q) return Say("no part " + S.Id);
		if (S.Kind == Step::EKind::Open)
		{
			if (!T.SetOpen(S.Id, true)) return Say(S.Id + " won't open");
			continue;
		}
		if (S.Kind == Step::EKind::Jack)
		{
			T.Jacked.insert(Q->Wheel);
			if (Q->Wheel >= 0 && T.WheelLoad.size() <= size_t(Q->Wheel)) T.WheelLoad.resize(size_t(Q->Wheel) + 1, 0.0);
			continue;
		}
		T.Unbolted[S.Id] = Teardown::AllOut(*Q);
		const ERefusal E = T.TakeOff(S.Id, Q->Mass > T.Tune.HandMost);
		if (E != ERefusal::None) return Say(S.Text() + ": " + RefusalText(E));
	}
	T.Unbolted[Id] = Teardown::AllOut(*P);
	const ERefusal E = T.CanTakeOff(Id, P->Mass > T.Tune.HandMost);
	if (E != ERefusal::None) return Say(Id + " still won't come off: " + RefusalText(E));
	return true;
}
} // namespace DeadIronManuals
