#include "Look/Describe.h"

#include <cctype>

#include "Vehicle/SimJson.h"
#include "Workshop/PartsRegister.h"

namespace DeadIronDescribe
{
using DeadIronSim::Json;

bool Book::Read(const Json& J)
{
	const Json* T = J.Get("things");
	if (!T || !T->IsObject()) return false;
	for (const auto& KV : T->O)
	{
		Thing Th;
		Th.Name = KV.second.Str("name");
		Th.About = KV.second.Str("about");
		if (!Th.Name.empty()) Things[KV.first] = Th;
	}
	return !Things.empty();
}

const Thing* Book::Find(const std::string& Key) const
{
	const auto It = Things.find(Key);
	return It == Things.end() ? nullptr : &It->second;
}

bool ReadBookFile(const std::string& Path, Book& Out, std::string* Error)
{
	Json J;
	if (!Json::ParseFile(Path, J, Error)) return false;
	return Out.Read(J);
}

std::string Humanise(const std::string& Id)
{
	std::string Out;
	for (size_t i = 0; i < Id.size(); i++)
	{
		const char C = Id[i];
		if (C == '_' || C == '-')
		{
			if (!Out.empty() && Out.back() != ' ') Out += ' ';
			continue;
		}
		if (std::isupper(static_cast<unsigned char>(C)) && !Out.empty() && Out.back() != ' ') Out += ' ';
		Out += char(std::tolower(static_cast<unsigned char>(C)));
	}
	// (Trailing numbers of a model's copies say nothing: "crate 01" is a crate.)
	while (!Out.empty() && (std::isdigit(static_cast<unsigned char>(Out.back())) || Out.back() == ' ')) Out.pop_back();
	if (!Out.empty()) Out[0] = char(std::toupper(static_cast<unsigned char>(Out[0])));
	return Out;
}

std::string FirstSentence(const std::string& Text, size_t Most)
{
	std::string S = Text;
	const size_t Stop = S.find_first_of(".:;");
	if (Stop != std::string::npos) S = S.substr(0, Stop);
	if (S.size() > Most)
	{
		size_t Cut = S.rfind(' ', Most - 3);
		if (Cut == std::string::npos) Cut = Most - 3;
		S = S.substr(0, Cut) + "...";
	}
	return S;
}

Thing OfPart(const DeadIronWorkshop::Place& P, const std::string& KindName)
{
	using DeadIronWorkshop::EFixing;
	Thing T;
	T.Name = P.Label.empty() ? Humanise(P.Id) : P.Label;
	const std::string On = KindName.empty() ? std::string("Off a truck") : "On " + KindName;
	const size_t N = P.Bolts.size();
	std::string How;
	if (P.Fixing == EFixing::Hand)
		How = "comes off by hand";
	else if (P.Fixing == EFixing::Screws)
		How = "held by " + std::to_string(N) + (N == 1 ? " screw" : " screws") + ": the screwdriver takes it off";
	else
		How = "held by " + std::to_string(N) + (N == 1 ? " bolt" : " bolts") + ": the torque wrench takes it off";
	if (P.bHinged) How = "opens and shuts; " + How;
	T.About = On + ", " + How;
	if (P.bOpen) T.About += " (with the bonnet open)";
	return T;
}

std::string Line(const Thing& T)
{
	if (T.About.empty()) return T.Name;
	return T.Name + ": " + T.About;
}
} // namespace DeadIronDescribe
