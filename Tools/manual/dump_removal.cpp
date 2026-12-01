// Prints, for every part of a vehicle, what must come off first and in what order, by the game's own teardown
// rules (Source/DeadIron/Sim/Manuals/Removal.h), as JSON for Tools/manual/manual_data.py:
//   {"<part>": {"steps": ["open:bonnetL", "off:headlampL", ...], "error": ""}, ...}
// Usage (from the repository root): dump_removal <kind>
#include "Manuals/Removal.h"
#include "Workshop/PartsRegister.h"

#include <cstdio>
#include <string>

namespace
{
std::string Quote(const std::string& S)
{
	std::string O = "\"";
	for (char C : S)
	{
		if (C == '"' || C == '\\') O += '\\';
		O += C;
	}
	return O + "\"";
}
} // namespace

int main(int Argc, char** Argv)
{
	if (Argc < 2)
	{
		std::fprintf(stderr, "usage: dump_removal <kind>\n");
		return 2;
	}
	DeadIronWorkshop::Register R;
	std::string Err;
	if (!R.LoadFile(std::string("Data/Vehicles/") + Argv[1] + "/vehicle.json", &Err))
	{
		std::fprintf(stderr, "%s\n", Err.c_str());
		return 1;
	}
	std::printf("{");
	bool bFirst = true;
	for (const DeadIronWorkshop::Place& P : R.Places)
	{
		std::string Why;
		const std::vector<DeadIronManuals::Step> S = DeadIronManuals::RemoveFirst(R, P.Id, &Why);
		std::printf("%s\n %s: {\"steps\": [", bFirst ? "" : ",", Quote(P.Id).c_str());
		for (size_t I = 0; I < S.size(); ++I) std::printf("%s%s", I ? ", " : "", Quote(S[I].Text()).c_str());
		std::printf("], \"error\": %s}", Quote(Why).c_str());
		bFirst = false;
	}
	std::printf("\n}\n");
	return 0;
}
