// A small JSON reader for the truck sim's tuning (Data/Sim/Vehicles/*.json) and the tests' traces.
// Plain C++17, no Unreal types. Not fast and not meant to be: it runs when a kind is loaded, never
// in a step.
#pragma once

#include <map>
#include <memory>
#include <string>
#include <vector>

namespace DeadIronSim
{
struct Json
{
	enum class Type { Null, Bool, Number, String, Array, Object };
	Type T = Type::Null;
	bool B = false;
	double N = 0.0;
	std::string S;
	std::vector<Json> A;
	std::map<std::string, Json> O;

	bool IsNull() const { return T == Type::Null; }
	bool IsNumber() const { return T == Type::Number; }
	bool IsObject() const { return T == Type::Object; }
	bool IsArray() const { return T == Type::Array; }
	// A member, or nullptr.
	const Json* Get(const std::string& Key) const;
	// A member's number (or bool as 0/1), or Fallback when missing or null.
	double Num(const std::string& Key, double Fallback = 0.0) const;
	bool Bool(const std::string& Key, bool Fallback = false) const;
	std::string Str(const std::string& Key, const std::string& Fallback = std::string()) const;
	// The element's number (arrays).
	double At(size_t I, double Fallback = 0.0) const;
	size_t Size() const { return T == Type::Array ? A.size() : O.size(); }

	// Parses text; on an error returns false and says where in Error.
	static bool Parse(const std::string& Text, Json& Out, std::string* Error = nullptr);
	static bool ParseFile(const std::string& Path, Json& Out, std::string* Error = nullptr);
};
} // namespace DeadIronSim
