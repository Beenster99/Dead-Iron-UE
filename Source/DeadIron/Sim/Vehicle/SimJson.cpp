#include "SimJson.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <sstream>

namespace DeadIronSim
{
const Json* Json::Get(const std::string& Key) const
{
	if (T != Type::Object) return nullptr;
	auto It = O.find(Key);
	return It == O.end() ? nullptr : &It->second;
}

double Json::Num(const std::string& Key, double Fallback) const
{
	const Json* J = Get(Key);
	if (!J) return Fallback;
	if (J->T == Type::Number) return J->N;
	if (J->T == Type::Bool) return J->B ? 1.0 : 0.0;
	return Fallback;
}

bool Json::Bool(const std::string& Key, bool Fallback) const
{
	const Json* J = Get(Key);
	if (!J) return Fallback;
	if (J->T == Type::Bool) return J->B;
	if (J->T == Type::Number) return J->N != 0.0;
	return Fallback;
}

std::string Json::Str(const std::string& Key, const std::string& Fallback) const
{
	const Json* J = Get(Key);
	return J && J->T == Type::String ? J->S : Fallback;
}

double Json::At(size_t I, double Fallback) const
{
	if (T != Type::Array || I >= A.size()) return Fallback;
	const Json& J = A[I];
	if (J.T == Type::Number) return J.N;
	if (J.T == Type::Bool) return J.B ? 1.0 : 0.0;
	return Fallback;
}

// (Named, not anonymous: Unreal builds several .cpp files as one, and anonymous namespaces would meet.)
namespace JsonDetail
{
struct Reader
{
	const char* P;
	const char* End;
	const char* Begin;
	std::string Err;

	void Ws()
	{
		while (P < End && (*P == ' ' || *P == '\n' || *P == '\r' || *P == '\t')) ++P;
	}
	bool Fail(const char* What)
	{
		if (Err.empty())
		{
			std::ostringstream S;
			S << What << " at byte " << (P - Begin);
			Err = S.str();
		}
		return false;
	}
	bool Lit(const char* W)
	{
		const size_t L = std::strlen(W);
		if (size_t(End - P) < L || std::strncmp(P, W, L) != 0) return Fail("bad literal");
		P += L;
		return true;
	}
	bool Str(std::string& Out)
	{
		++P; // the opening quote
		while (P < End && *P != '"')
		{
			if (*P == '\\')
			{
				++P;
				if (P >= End) return Fail("bad escape");
				switch (*P)
				{
				case 'n': Out += '\n'; break;
				case 't': Out += '\t'; break;
				case 'r': Out += '\r'; break;
				case 'b': Out += '\b'; break;
				case 'f': Out += '\f'; break;
				case 'u':
				{
					if (End - P < 5) return Fail("bad \\u");
					const unsigned Code = unsigned(std::strtoul(std::string(P + 1, P + 5).c_str(), nullptr, 16));
					// (UTF-8 for the basic plane; the tuning is ASCII in practice.)
					if (Code < 0x80) Out += char(Code);
					else if (Code < 0x800) { Out += char(0xC0 | (Code >> 6)); Out += char(0x80 | (Code & 0x3F)); }
					else { Out += char(0xE0 | (Code >> 12)); Out += char(0x80 | ((Code >> 6) & 0x3F)); Out += char(0x80 | (Code & 0x3F)); }
					P += 4;
					break;
				}
				default: Out += *P; break;
				}
				++P;
			}
			else Out += *P++;
		}
		if (P >= End) return Fail("unterminated string");
		++P;
		return true;
	}
	bool Value(Json& J)
	{
		Ws();
		if (P >= End) return Fail("unexpected end");
		const char C = *P;
		if (C == '{')
		{
			J.T = Json::Type::Object;
			++P;
			Ws();
			if (P < End && *P == '}') { ++P; return true; }
			for (;;)
			{
				Ws();
				if (P >= End || *P != '"') return Fail("expected a key");
				std::string Key;
				if (!Str(Key)) return false;
				Ws();
				if (P >= End || *P != ':') return Fail("expected ':'");
				++P;
				if (!Value(J.O[Key])) return false;
				Ws();
				if (P < End && *P == ',') { ++P; continue; }
				if (P < End && *P == '}') { ++P; return true; }
				return Fail("expected ',' or '}'");
			}
		}
		if (C == '[')
		{
			J.T = Json::Type::Array;
			++P;
			Ws();
			if (P < End && *P == ']') { ++P; return true; }
			for (;;)
			{
				J.A.emplace_back();
				if (!Value(J.A.back())) return false;
				Ws();
				if (P < End && *P == ',') { ++P; continue; }
				if (P < End && *P == ']') { ++P; return true; }
				return Fail("expected ',' or ']'");
			}
		}
		if (C == '"') { J.T = Json::Type::String; return Str(J.S); }
		if (C == 't') { J.T = Json::Type::Bool; J.B = true; return Lit("true"); }
		if (C == 'f') { J.T = Json::Type::Bool; J.B = false; return Lit("false"); }
		if (C == 'n') { J.T = Json::Type::Null; return Lit("null"); }
		// A number: strtod reads JavaScript's shortest round-trip form back to the same double.
		char* Stop = nullptr;
		const std::string Tmp(P, std::min<size_t>(size_t(End - P), 64));
		J.N = std::strtod(Tmp.c_str(), &Stop);
		if (Stop == Tmp.c_str()) return Fail("bad value");
		J.T = Json::Type::Number;
		P += (Stop - Tmp.c_str());
		return true;
	}
};
} // namespace JsonDetail
using namespace JsonDetail;

bool Json::Parse(const std::string& Text, Json& Out, std::string* Error)
{
	Reader R{Text.data(), Text.data() + Text.size(), Text.data(), {}};
	Out = Json();
	const bool Ok = R.Value(Out);
	if (!Ok && Error) *Error = R.Err;
	return Ok;
}

bool Json::ParseFile(const std::string& Path, Json& Out, std::string* Error)
{
	std::ifstream F(Path, std::ios::binary);
	if (!F)
	{
		if (Error) *Error = "cannot open " + Path;
		return false;
	}
	std::ostringstream S;
	S << F.rdbuf();
	return Parse(S.str(), Out, Error);
}
} // namespace DeadIronSim
