#include "Map/MapTransfer.h"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>

namespace DeadIronSim
{
namespace
{
bool Fail(std::string* Error, const std::string& Why)
{
	if (Error) *Error = Why;
	return false;
}
template <typename T> void Put(std::vector<uint8_t>& Out, T V)
{
	for (size_t I = 0; I < sizeof(T); ++I) Out.push_back(uint8_t((uint64_t(V) >> (8 * I)) & 0xff));
}
template <typename T> bool Get(const uint8_t* D, size_t N, size_t& At, T& V)
{
	if (N - At < sizeof(T) || At > N) return false;
	uint64_t R = 0;
	for (size_t I = 0; I < sizeof(T); ++I) R |= uint64_t(D[At + I]) << (8 * I);
	V = T(R);
	At += sizeof(T);
	return true;
}
} // namespace

bool SafeMapPath(const std::string& Rel)
{
	if (Rel.empty() || Rel.size() > 400 || Rel.front() == '/' || Rel.find('\\') != std::string::npos || Rel.find(':') != std::string::npos) return false;
	size_t Start = 0;
	while (Start <= Rel.size())
	{
		const size_t End = std::min(Rel.find('/', Start), Rel.size());
		const std::string Part = Rel.substr(Start, End - Start);
		if (Part.empty() || Part == "." || Part == "..") return false;
		Start = End + 1;
	}
	return true;
}

std::vector<uint8_t> PackMapFolder(const std::string& Dir, std::string* Error)
{
	namespace fs = std::filesystem;
	std::vector<std::string> Files;
	std::error_code Ec;
	const fs::path Root(Dir);
	for (fs::recursive_directory_iterator It(Root, Ec), End; !Ec && It != End; It.increment(Ec))
		if (It->is_regular_file(Ec)) Files.push_back(fs::relative(It->path(), Root, Ec).generic_string());
	if (Ec || Files.empty())
	{
		Fail(Error, Dir + " can't be read");
		return {};
	}
	std::sort(Files.begin(), Files.end());
	std::vector<uint8_t> Out;
	Out.insert(Out.end(), {'D', 'I', 'M', 'X'});
	Put<uint32_t>(Out, uint32_t(Files.size()));
	for (const std::string& Rel : Files)
	{
		std::ifstream F(Root / Rel, std::ios::binary);
		std::vector<uint8_t> Bytes((std::istreambuf_iterator<char>(F)), std::istreambuf_iterator<char>());
		if (!F.good() && !F.eof())
		{
			Fail(Error, Rel + " can't be read");
			return {};
		}
		Put<uint16_t>(Out, uint16_t(Rel.size()));
		Out.insert(Out.end(), Rel.begin(), Rel.end());
		Put<uint64_t>(Out, uint64_t(Bytes.size()));
		Out.insert(Out.end(), Bytes.begin(), Bytes.end());
	}
	return Out;
}

bool UnpackMapFolder(const uint8_t* D, size_t N, const std::string& Dir, std::string* Error)
{
	namespace fs = std::filesystem;
	size_t At = 0;
	if (N < 8 || std::memcmp(D, "DIMX", 4) != 0) return Fail(Error, "not a map");
	At = 4;
	uint32_t Count = 0;
	if (!Get(D, N, At, Count) || Count == 0 || Count > 100000) return Fail(Error, "a bad file count");
	// Every path checked before anything is written.
	struct FFile { std::string Rel; size_t At, Size; };
	std::vector<FFile> Files;
	for (uint32_t K = 0; K < Count; ++K)
	{
		uint16_t Len = 0;
		if (!Get(D, N, At, Len) || N - At < Len) return Fail(Error, "cut short");
		std::string Rel(reinterpret_cast<const char*>(D + At), Len);
		At += Len;
		uint64_t Size = 0;
		if (!Get(D, N, At, Size) || N - At < Size) return Fail(Error, "cut short");
		if (!SafeMapPath(Rel)) return Fail(Error, "a bad path in it: " + Rel);
		Files.push_back({Rel, At, size_t(Size)});
		At += size_t(Size);
	}
	if (At != N) return Fail(Error, "extra bytes at the end");
	std::error_code Ec;
	const fs::path Root(Dir);
	fs::create_directories(Root, Ec);
	for (const FFile& F : Files)
	{
		const fs::path P = Root / fs::path(F.Rel);
		fs::create_directories(P.parent_path(), Ec);
		std::ofstream O(P, std::ios::binary | std::ios::trunc);
		O.write(reinterpret_cast<const char*>(D + F.At), std::streamsize(F.Size));
		if (!O.good()) return Fail(Error, "couldn't write " + F.Rel);
	}
	return true;
}
} // namespace DeadIronSim
