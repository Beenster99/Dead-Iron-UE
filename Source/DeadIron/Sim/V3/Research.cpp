#include "V3/Research.h"

#include "Vehicle/SimJson.h"

namespace DeadIronV3
{
namespace ResearchRead
{
using DeadIronSim::Json;

static std::vector<std::string> Ids(const Json& R, const char* Key)
{
	std::vector<std::string> Out;
	if (const Json* A = R.Get(Key); A && A->IsArray())
		for (const Json& E : A->A) Out.push_back(E.S);
	return Out;
}

// The rows of Data/V3/research/<Name>.json ({"<Name>": [ ... ]}), or null (named in Errors).
static const Json* Rows(const std::string& Dir, const std::string& Name, Json& File, std::vector<std::string>& Errors)
{
	std::string Err;
	const std::string Path = (Dir.empty() ? std::string() : Dir + "/") + "Data/V3/research/" + Name + ".json";
	if (!Json::ParseFile(Path, File, &Err))
	{
		Errors.push_back(Path + ": " + Err);
		return nullptr;
	}
	const Json* R = File.Get(Name);
	if (!R || !R->IsArray())
	{
		Errors.push_back(Path + ": no " + Name + " list");
		return nullptr;
	}
	return R;
}

template <typename T>
static void Put(std::map<std::string, T>& Map, const T& V, const std::string& What, std::vector<std::string>& Errors)
{
	if (V.Id.empty()) Errors.push_back(What + ": a row with no id");
	else if (!Map.emplace(V.Id, V).second) Errors.push_back(What + ": " + V.Id + " twice");
}
} // namespace ResearchRead

bool Research::Load(const std::string& Dir, std::vector<std::string>* ErrorsOut)
{
	using namespace ResearchRead;
	std::vector<std::string> Errors;
	*this = Research();
	Json F;
	if (const Json* R = Rows(Dir, "components", F, Errors))
		for (const Json& E : R->A) Put(Components, Component{E.Str("id"), E.Str("system"), E.Str("name")}, "component", Errors);
	if (const Json* R = Rows(Dir, "outputs", F, Errors))
		for (const Json& E : R->A)
		{
			Output O;
			O.Id = E.Str("id");
			O.Healthy = E.Num("healthy", 1);
			O.bMax = E.Str("combine") == "MAX";
			if (E.Str("combine") != "MAX" && E.Str("combine") != "MIN") Errors.push_back("output " + O.Id + ": combine is neither MIN nor MAX");
			Put(Outputs, O, "output", Errors);
		}
	if (const Json* R = Rows(Dir, "faults", F, Errors))
		for (const Json& E : R->A)
		{
			Fault X;
			X.Id = E.Str("id");
			X.Component = E.Str("component");
			X.System = E.Str("system");
			X.Mode = E.Str("mode");
			X.Severity = int(E.Num("severity", 1));
			X.Symptoms = Ids(E, "symptom");
			X.Tests = Ids(E, "test");
			X.Repairs = Ids(E, "repair");
			X.Output = E.Str("output");
			X.Value = E.Num("value", 1);
			const std::string G = E.Str("gate");
			X.Gate = G == "load" ? EGate::Load : G == "cold" ? EGate::Cold : EGate::Always;
			if (G != "load" && G != "cold" && G != "always") Errors.push_back("fault " + X.Id + ": gate " + G);
			X.bCore = E.Bool("enabled", false);
			if (X.Value < 0 || X.Value > 1) Errors.push_back("fault " + X.Id + ": value out of 0..1");
			Put(Faults, X, "fault", Errors);
		}
	if (const Json* R = Rows(Dir, "tests", F, Errors))
		for (const Json& E : R->A) Put(Tests, Test{E.Str("id"), E.Str("action"), E.Num("seconds"), E.Num("cost")}, "test", Errors);
	if (const Json* R = Rows(Dir, "outcomes", F, Errors))
		for (const Json& E : R->A) Outcomes.push_back(Outcome{E.Str("test"), E.Str("fault"), E.Str("abnormal"), E.Str("normal")});
	if (const Json* R = Rows(Dir, "repairs", F, Errors))
		for (const Json& E : R->A)
			Put(Repairs, Repair{E.Str("id"), E.Str("fault"), E.Str("component"), E.Str("action"), E.Num("seconds"), E.Num("cost")}, "repair", Errors);
	if (const Json* R = Rows(Dir, "wrecks", F, Errors))
		for (const Json& E : R->A)
			Put(Wrecks, Wreck{E.Str("id"), E.Str("name"), E.Str("history"), E.Str("terrain"), E.Str("risk"), Ids(E, "fixed"), Ids(E, "pool")}, "wreck", Errors);
	if (const Json* R = Rows(Dir, "cases", F, Errors))
		for (const Json& E : R->A) Put(Cases, Case{E.Str("id"), E.Str("scenario"), Ids(E, "faults"), E.Str("priority") == "Core"}, "case", Errors);

	// Every reference names a row.
	auto Need = [&](std::size_t Have, const std::string& What) { if (Have == 0) Errors.push_back(What); };
	for (const auto& [Id, X] : Faults)
	{
		Need(Components.count(X.Component), "fault " + Id + ": component " + X.Component);
		Need(Outputs.count(X.Output), "fault " + Id + ": output " + X.Output);
		for (const std::string& T : X.Tests) Need(Tests.count(T), "fault " + Id + ": test " + T);
		for (const std::string& R : X.Repairs) Need(Repairs.count(R), "fault " + Id + ": repair " + R);
	}
	for (const Outcome& O : Outcomes)
	{
		Need(Tests.count(O.Test), "outcome: test " + O.Test);
		Need(Faults.count(O.Fault), "outcome: fault " + O.Fault);
	}
	for (const auto& [Id, R] : Repairs) Need(Faults.count(R.Fault), "repair " + Id + ": fault " + R.Fault);
	for (const auto& [Id, W] : Wrecks)
	{
		for (const std::string& X : W.Fixed) Need(Faults.count(X), "wreck " + Id + ": fault " + X);
		for (const std::string& X : W.Pool) Need(Faults.count(X), "wreck " + Id + ": fault " + X);
	}
	for (const auto& [Id, C] : Cases)
		for (const std::string& X : C.Faults) Need(Faults.count(X), "case " + Id + ": fault " + X);

	if (ErrorsOut) *ErrorsOut = Errors;
	return Errors.empty();
}

const Fault* Research::FindFault(const std::string& Id) const
{
	const auto It = Faults.find(Id);
	return It == Faults.end() ? nullptr : &It->second;
}

std::vector<const Outcome*> Research::OutcomesOf(const std::string& TestId) const
{
	std::vector<const Outcome*> Out;
	for (const Outcome& O : Outcomes)
		if (O.Test == TestId) Out.push_back(&O);
	return Out;
}
} // namespace DeadIronV3
