#include "Radio/Despatcher.h"

#include <algorithm>
#include <cmath>

#include "Vehicle/SimJson.h"

namespace DeadIronRadio
{
using namespace DeadIronDirector;

namespace
{
std::string Trim(const std::string& S)
{
	size_t A = 0, B = S.size();
	while (A < B && (unsigned char)S[A] <= ' ') ++A;
	while (B > A && (unsigned char)S[B - 1] <= ' ') --B;
	return S.substr(A, B - A);
}

// Whole spaces, no quotes or asterisks round it, one space between words.
std::string Squash(const std::string& In)
{
	std::string Out;
	bool bSpace = false;
	for (char C : In)
	{
		if (C == '*' || C == '"' || C == '\n' || C == '\r' || C == '\t') C = C == '*' || C == '"' ? '\0' : ' ';
		if (C == '\0') continue;
		if (C == ' ')
		{
			bSpace = !Out.empty();
			continue;
		}
		if (bSpace) Out += ' ';
		bSpace = false;
		Out += C;
	}
	return Trim(Out);
}

bool Has(const std::string& PlainText, const std::string& Word)
{
	// (Padded with spaces, so "run" matches "run" and "running" but "tow" not "town" when asked " tow".)
	return (" " + PlainText + " ").find(Word) != std::string::npos;
}

bool Any(const std::string& PlainText, std::initializer_list<const char*> Words)
{
	for (const char* W : Words)
		if (Has(PlainText, W)) return true;
	return false;
}

void Fill(std::string& S, const std::string& Key, const std::string& Value)
{
	const std::string K = "{" + Key + "}";
	for (size_t At = S.find(K); At != std::string::npos; At = S.find(K, At + Value.size())) S.replace(At, K.size(), Value);
}

std::string Cap(std::string S)
{
	if (!S.empty() && S[0] >= 'a' && S[0] <= 'z') S[0] = char(S[0] - 'a' + 'A');
	return S;
}

std::string StripStop(std::string S)
{
	while (!S.empty() && (S.back() == '.' || S.back() == ' ')) S.pop_back();
	return S;
}

void ReadMap(const DeadIronSim::Json* J, std::map<std::string, std::string>& Out)
{
	if (!J) return;
	for (const auto& KV : J->O)
		if (KV.second.T == DeadIronSim::Json::Type::String) Out[KV.first] = KV.second.S;
}

const std::vector<std::string> NoWords;
} // namespace

std::string Plain(const std::string& S)
{
	std::string Out;
	for (char C : S)
	{
		if (C >= 'A' && C <= 'Z') C = char(C - 'A' + 'a');
		if ((C >= 'a' && C <= 'z') || (C >= '0' && C <= '9') || C == '\'') Out += C;
		else if (!Out.empty() && Out.back() != ' ') Out += ' ';
	}
	return Trim(Out);
}

const std::string* Sheet::Get(const std::string& Key) const
{
	for (const auto& KV : Facts)
		if (KV.first == Key) return &KV.second;
	return nullptr;
}

std::string Sheet::Text() const
{
	std::string Out;
	for (const auto& KV : Facts) Out += KV.first + ": " + KV.second + "\n";
	return Out;
}

std::string Position::Text() const
{
	if (!bKnown) return "where the driver is: not known\n";
	std::string Out;
	if (bAtYard) Out += "where the driver is: at the yard\n";
	if (Dist < 120) Out += "distance from the driver to the job: right there, within a stone's throw\n";
	else
	{
		Out += "distance from the driver to the job: " + Roughly(Dist) + "\n";
		Out += "direction from the driver to the job: " + Compass(Bearing) + "\n";
	}
	if (!Mark.empty()) Out += "nearest landmark to the driver: " + Mark + ", " + Roughly(MarkDist) + " off\n";
	if (Trend < 0) Out += "since the driver last asked: closer\n";
	if (Trend > 0) Out += "since the driver last asked: further away\n";
	return Out;
}

bool Despatcher::Read(const DeadIronSim::Json& J, std::string* Error)
{
	HerName = J.Str("name", HerName);
	CallSign = J.Str("callSign", CallSign);
	if (const DeadIronSim::Json* V = J.Get("voice"))
	{
		Voice = V->Str("id");
		VoiceModelId = V->Str("model", "eleven_flash_v2_5");
		SttModelId = V->Str("sttModel", "scribe_v1");
		Lim.CreditsPerChar = V->Num("creditsPerChar", Lim.CreditsPerChar);
		Lim.CreditsPerSecondHeard = V->Num("creditsPerSecondHeard", Lim.CreditsPerSecondHeard);
	}
	if (const DeadIronSim::Json* A = J.Get("ai"))
	{
		AiModelId = A->Str("model", AiModelId);
		Effort = A->Str("effort", Effort);
		MaxTokens = int(A->Num("maxTokens", MaxTokens));
		Timeout = A->Num("timeout", Timeout);
	}
	if (const DeadIronSim::Json* L = J.Get("limits"))
	{
		Lim.ReplyChars = int(L->Num("replyChars", Lim.ReplyChars));
		Lim.QuestionChars = int(L->Num("questionChars", Lim.QuestionChars));
		Lim.SessionCredits = L->Num("sessionCredits", Lim.SessionCredits);
		Lim.TalkSeconds = L->Num("talkSeconds", Lim.TalkSeconds);
	}
	Rules.clear();
	Banned.clear();
	if (const DeadIronSim::Json* R = J.Get("rules"))
		for (const auto& L : R->A) Rules.push_back(L.S);
	CallerRules.clear();
	if (const DeadIronSim::Json* R = J.Get("callerRules"))
		for (const auto& L : R->A) CallerRules.push_back(L.S);
	Callers.clear();
	if (const DeadIronSim::Json* C = J.Get("callers"))
		for (const auto& KV : C->O) Callers[KV.first] = {KV.second.Str("voice"), KV.second.Str("who")};
	if (const DeadIronSim::Json* B = J.Get("banned"))
		for (const auto& L : B->A) Banned.push_back(Plain(L.S));
	Jobs.clear();
	if (const DeadIronSim::Json* Jb = J.Get("jobs"))
		for (const auto& KV : Jb->O) ReadMap(&KV.second, Jobs[KV.first]);
	ReadMap(J.Get("kinds"), Kinds);
	ReadMap(J.Get("spots"), Spots);
	ReadMap(J.Get("settings"), Settings);
	ReadMap(J.Get("lies"), Lies);
	ReadMap(J.Get("fallback"), Lines);
	Faults.clear();
	if (const DeadIronSim::Json* Fw = J.Get("faultWords"))
		for (const auto& KV : Fw->O)
			for (const auto& W : KV.second.A) Faults[KV.first].push_back(Plain(W.S));
	if (Rules.empty() || Jobs.empty() || Lines.empty())
	{
		if (Error) *Error = "despatcher: rules, jobs and fallback lines are needed";
		return false;
	}
	return true;
}

bool Despatcher::Load(const std::string& Path, std::string* Error)
{
	DeadIronSim::Json J;
	return DeadIronSim::Json::ParseFile(Path, J, Error) && Read(J, Error);
}

const std::vector<std::string>& Despatcher::FaultWords(const std::string& Condition) const
{
	const auto F = Faults.find(Condition);
	return F == Faults.end() ? NoWords : F->second;
}

Sheet Despatcher::SheetFor(const Radio& R, const Deal& D, const Site& S, const Features& F, Point From, double YardY, int CallBacks, int Pay) const
{
	// (Nothing here reads D.Condition: what the fixing did to it is the job to find out.)
	Sheet Out;
	Out.Deal = D.N;
	Out.Caller = R.CallerOf(D);
	auto Put = [&Out](const std::string& K, const std::string& V) {
		if (!V.empty()) Out.Facts.push_back({K, V});
	};
	Put("caller", Out.Caller);
	const auto Jb = Jobs.find(D.Type);
	auto JobSays = [&Jb, this](const char* K) {
		if (Jb == Jobs.end()) return std::string();
		const auto I = Jb->second.find(K);
		return I == Jb->second.end() ? std::string() : I->second;
	};
	Put("the job", JobSays("what"));
	Put("what the caller said when they rang", R.First(D, S, F, From, YardY, D.bHeardAway).Text);
	const auto K = Kinds.find(D.Kind);
	Put("the vehicle", K != Kinds.end() ? K->second : std::string("a four-by-four, they didn't say what"));
	Put("the caller's mood", JobSays("mood"));
	Put("does it roll", JobSays("rolls"));
	Put("does it run", JobSays("runs"));
	const auto Sp = Spots.find(SpotName(S.Kind));
	const auto Se = Settings.find(S.Setting);
	Put("how it sits", (Sp != Spots.end() ? Sp->second : std::string()) + (Se != Settings.end() ? std::string(Sp != Spots.end() ? ", " : "") + Se->second : std::string()));
	if (!D.Lie.empty())
	{
		const auto L = Lies.find(D.Lie);
		if (L != Lies.end()) Put("how the wreck lies", L->second);
	}
	// Only the clues already given on the call backs (the call-in had the first).
	const std::vector<std::string> Clue = R.Clues(D, S, F);
	std::string Seen;
	for (int I = 1; I <= CallBacks && I < int(Clue.size()); ++I) Seen += (Seen.empty() ? "" : " ") + Clue[size_t(I)];
	Put("what else the caller has said", Seen);
	if (Pay > 0) Put("the pay", std::to_string(Pay) + " pounds");
	return Out;
}

Position Despatcher::Fix(const Deal& D, const Site& S, const Features& F, Point Asker, double YardNear, int CallBacks, double LastDist) const
{
	Position P;
	P.bKnown = true;
	P.bAtYard = DistanceTo(Asker.X, Asker.Z, F.Yard.X, F.Yard.Z) < YardNear;
	const double True = DistanceTo(Asker.X, Asker.Z, S.X, S.Z);
	// A little off, as she reads it off the map, less so after each call back; the same way off for the deal.
	Stream R(Mix(D.Luck, 900));
	const double K = std::pow(0.6, std::max(0, CallBacks));
	P.Dist = std::max(0.0, True * (1.0 + R.Signed() * 0.12 * K));
	P.Bearing = BearingTo(Asker.X, Asker.Z, S.X, S.Z) + R.Signed() * 8.0 * K;
	double Best = 1500;
	for (const Landmark& M : F.Landmarks)
	{
		if (M.Kind == "yard") continue;
		const double Dm = DistanceTo(Asker.X, Asker.Z, M.X, M.Z);
		if (Dm < Best)
		{
			Best = Dm;
			P.Mark = M.Name;
			P.MarkDist = Dm;
		}
	}
	if (LastDist >= 0) P.Trend = True < LastDist - 50 ? -1 : True > LastDist + 50 ? 1 : 0;
	return P;
}

std::string Despatcher::Line(const std::string& Key, const std::vector<std::pair<std::string, std::string>>& Fills, bool bCaller) const
{
	auto L = bCaller ? Lines.find("caller." + Key) : Lines.end();
	if (L == Lines.end()) L = Lines.find(Key);
	if (L == Lines.end()) return std::string();
	std::string S = L->second;
	for (const auto& KV : Fills) Fill(S, KV.first, KV.second);
	return S;
}

std::string Despatcher::System() const
{
	std::string Out;
	for (std::string R : Rules)
	{
		Fill(R, "name", HerName);
		Out += "- " + R + "\n";
	}
	return Out;
}

namespace
{
// "Donald from the forestry" -> "Donald"; "a walker" stays.
std::string NameOf(const std::string& Caller, const std::map<std::string, std::pair<std::string, std::string>>& Callers)
{
	for (const auto& KV : Callers)
		if (Caller.compare(0, KV.first.size(), KV.first) == 0 && (Caller.size() == KV.first.size() || Caller[KV.first.size()] == ' ')) return KV.first;
	return std::string();
}
} // namespace

std::string Despatcher::CallerSystem(const Sheet& S) const
{
	const std::string Name = NameOf(S.Caller, Callers);
	const auto C = Callers.find(Name);
	const std::string* Mood = S.Get("the caller's mood");
	std::string Out;
	for (std::string R : CallerRules)
	{
		Fill(R, "caller", S.Caller.empty() ? std::string("the caller") : S.Caller);
		Fill(R, "who", C != Callers.end() && !C->second.second.empty() ? C->second.second : std::string("someone local"));
		Fill(R, "mood", Mood ? *Mood : std::string("matter-of-fact"));
		Out += "- " + R + "\n";
	}
	return Out;
}

const std::string& Despatcher::CallerVoice(const std::string& Caller) const
{
	static const std::string None;
	const auto C = Callers.find(NameOf(Caller, Callers));
	return C == Callers.end() ? None : C->second.first;
}

std::string Despatcher::Turn(const Sheet& S, const Position& P, const std::string& Question, bool bCaller) const
{
	if (bCaller)
	{
		const std::string Hear = P.bKnown && P.Dist < CallerHears ? "an engine close by: the driver is near you" : "nothing yet: you can't see or hear the driver";
		return "FACT SHEET (what you told Despatch)\n" + S.Text() + "\nWHAT YOU CAN HEAR: " + Hear + "\n\nTHE DRIVER SAYS ON THE CB: \"" + Question +
			"\"\n\nReply as " + (S.Caller.empty() ? std::string("the caller") : S.Caller) + ", one or two short sentences.";
	}
	return "FACT SHEET\n" + S.Text() + "\nPOSITION (worked out by the yard's map; use exactly as given)\n" + P.Text() + "\nTHE DRIVER SAYS ON THE CB: \"" + Question +
		"\"\n\nReply as " + HerName + " (" + CallSign + "), one or two short sentences.";
}

Ask Despatcher::WhatKind(const std::string& Question) const
{
	const std::string Q = Plain(Question);
	if (Any(Q, {" put me through", " put us through", " patch me", " patch us", " talk to the caller", " speak to the caller", " talk to them", " speak to them", " talk to him", " talk to her", " speak to him", " speak to her", " connect me", " through to the caller", " through to them"}))
		return Ask::PutThrough;
	if (Any(Q, {" back to despatch", " despatch please", " get me despatch", " give me despatch", " dispatch please", " back to dispatch", " over and out", " thanks bye", " cheerio"}))
		return Ask::Back;
	return Ask::Question;
}

std::string Despatcher::PutThroughLine(const Sheet* S) const
{
	return S ? Line("putThrough", {{"caller", S->Caller}}) : Line("noJob", {});
}

std::string Despatcher::BackLine() const { return Line("back", {}); }

std::string Despatcher::Tidy(const std::string& Heard) const
{
	std::string Q = Squash(Heard);
	if (int(Q.size()) > Lim.QuestionChars) Q.resize(size_t(Lim.QuestionChars));
	return Plain(Q).empty() ? std::string() : Q;
}

std::string Despatcher::Scripted(const Sheet* S, const Position& P, const std::string& Question, bool bCaller) const
{
	const std::string Q = Plain(Question);
	const bool C = bCaller && S;
	if (Q.empty()) return Line("heard", {}, C);
	switch (WhatKind(Question))
	{
	case Ask::PutThrough: return PutThroughLine(S);
	case Ask::Back: return BackLine();
	default: break;
	}
	if (!S) return Line("noJob", {});
	auto Fact = [S](const char* K) {
		const std::string* V = S->Get(K);
		return V ? *V : std::string();
	};
	// Where am I against it.
	if (P.bKnown && Any(Q, {" close", " near", " far", " how far", " nearly", " getting", " where am i", " am i", " which way", " direction", " right way", " wrong way", " heading", " miles", " yards", " see me", " hear me"}))
	{
		if (C) return Line(P.Dist < CallerHears ? "onTop" : "close", {}, true);
		if (P.Dist < 120) return Line("onTop", {});
		std::string Out = Line("close", {{"dist", Roughly(P.Dist)}, {"dir", Compass(P.Bearing)}});
		if (P.Trend < 0) Out = Line("closer", {}) + " " + Out;
		if (P.Trend > 0) Out = Line("further", {}) + " " + Out;
		if (!P.Mark.empty() && P.MarkDist < 900) Out += " " + Line("nearMark", {{"mark", P.Mark}});
		return Out;
	}
	if (Any(Q, {" pay", " money", " worth", " pounds", " quid", " cash"}))
	{
		const std::string Pay = Fact("the pay");
		return Pay.empty() ? Line("unknown", {}, C) : Line("pay", {{"pay", StripStop(Pay.substr(0, Pay.find(' ')))}}, C);
	}
	if (Any(Q, {" who", " name", " caller", " calling", " rang"})) return Line("who", {{"caller", S->Caller}}, C);
	if (Any(Q, {" tow", " roll", " push", " pull it", " winch"}))
	{
		const std::string V = Fact("does it roll");
		return V.empty() ? Line("unknown", {}, C) : Line("rolls", {{"rolls", Cap(StripStop(V))}}, C);
	}
	if (Any(Q, {" run", " start", " going", " engine", " drive", " drivable"}))
	{
		const std::string V = Fact("does it run");
		return V.empty() ? Line("unknown", {}, C) : Line("runs", {{"runs", Cap(StripStop(V))}}, C);
	}
	if (Any(Q, {" make", " kind", " type", " what is it", " what's it", " truck", " vehicle", " model", " lorry", " motor", " car", " landy"}))
		return Line("vehicle", {{"kind", StripStop(Fact("the vehicle"))}}, C);
	if (Any(Q, {" see", " landmark", " anything", " near what", " clue"}))
	{
		const std::string V = Fact("what else the caller has said");
		return V.empty() ? Line("unknown", {}, C) : Line("seen", {{"seen", V}}, C);
	}
	// (A wreck's weather window, game loop L5: the sheet's "getting in", when it has one.)
	if (Any(Q, {" flood", " burn", " snow", " frost", " weather", " get in", " get to it", " reach it", " wait", " when should", " season"}))
	{
		const std::string V = Fact("getting in");
		if (!V.empty()) return V;
	}
	if (Any(Q, {" where", " location", " ground", " track", " field", " road", " stuck", " trees", " lying", " sitting", " barn", " wreck"}))
	{
		std::string Out = Cap(Fact("how it sits"));
		if (!Out.empty()) Out = StripStop(Out) + ".";
		const std::string Lie = Fact("how the wreck lies");
		if (!Lie.empty()) Out += (Out.empty() ? "" : " ") + Line("lie", {{"lie", Cap(StripStop(Lie))}}, C);
		return Out.empty() ? Line("unknown", {}, C) : Out;
	}
	if (Any(Q, {" wrong", " problem", " happened", " fault", " matter", " broke", " trouble", " issue", " the job", " what's up", " what happened"}))
		return Line("what", {{"what", StripStop(Fact("the job"))}}, C);
	return Line("unknown", {}, C);
}

bool Despatcher::Check(const std::string& Reply, const Sheet& S, std::string& Out) const
{
	Out = Squash(Reply);
	if (Plain(Out).empty()) return false;
	// Cut at the last sentence end within the limit; one long sentence with none is turned down.
	if (int(Out.size()) > Lim.ReplyChars)
	{
		const size_t End = Out.find_last_of(".!?", size_t(Lim.ReplyChars) - 1);
		if (End == std::string::npos || End < 8) return false;
		Out.resize(End + 1);
	}
	const std::string P = " " + Plain(Out) + " ";
	for (const std::string& B : Banned)
		if (!B.empty() && P.find(" " + B) != std::string::npos) return false;
	// A fault named that the sheet doesn't name: made up, or worse, right (any condition's words, so it can
	// neither give the real one away nor invent another).
	const std::string Known = " " + Plain(S.Text()) + " ";
	for (const auto& KV : Faults)
		for (const std::string& W : KV.second)
			if (!W.empty() && P.find(" " + W) != std::string::npos && Known.find(" " + W) == std::string::npos) return false;
	return true;
}
} // namespace DeadIronRadio
