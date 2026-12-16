// The despatcher on the CB (Source/DeadIron/Sim/Radio/Despatcher.h; Docs/Despatcher.md). No estate is
// loaded: a few landmarks and places stand in for it, so the checks are quick and about her alone.
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

#include "Director/Director.h"
#include "Radio/CBVoice.h"
#include "Radio/CallIn.h"
#include "Radio/Despatcher.h"
#include "Vehicle/SimJson.h"
#include "simtest.h"

using namespace DeadIronDirector;
using namespace DeadIronRadio;

static bool Contains(const std::string& Text, const std::string& Word)
{
	return (" " + Plain(Text) + " ").find(" " + Plain(Word)) != std::string::npos;
}

static bool Word(const std::string& Text, const std::string& W)
{
	return (" " + Plain(Text) + " ").find(" " + Plain(W) + " ") != std::string::npos;
}

int main()
{
	SIMTEST_SECTION("despatcher.json loads, and has words for every job, truck, place and condition");
	std::string Err;
	Despatcher Des;
	SIMTEST_CHECK(Des.Load("Data/Radio/despatcher.json", &Err), ("despatcher.json loads " + Err).c_str());
	Radio R;
	SIMTEST_CHECK(R.Load("Data/Radio/radio.json", "Data/Radio/lines.json", &Err), ("the radio's lines load " + Err).c_str());
	Director Dir;
	SIMTEST_CHECK(Dir.Load("Data/Director/director.json", &Err), ("director.json loads " + Err).c_str());
	DeadIronSim::Json J;
	DeadIronSim::Json::ParseFile("Data/Radio/despatcher.json", J, &Err);
	auto HasKey = [&J](const char* Group, const std::string& Key) { return J.Get(Group) && J.Get(Group)->Get(Key); };
	for (const TypeRule& T : Dir.Rules())
	{
		SIMTEST_CHECK(HasKey("jobs", T.Type), ("a job's words for " + T.Type).c_str());
		for (const std::string& K : T.Kinds) SIMTEST_CHECK(HasKey("kinds", K), ("what a " + K + " looks like").c_str());
		for (const std::string& C : T.Conditions) SIMTEST_CHECK(HasKey("faultWords", C), ("fault words for " + C).c_str());
		for (const LieRule& L : T.Lies) SIMTEST_CHECK(HasKey("lies", L.Lie), ("how a wreck lies: " + L.Lie).c_str());
	}
	for (int S = 0; S < int(Spot::Count); ++S) SIMTEST_CHECK(HasKey("spots", SpotName(Spot(S))), (std::string("words for the spot ") + SpotName(Spot(S))).c_str());
	SIMTEST_CHECK(!Des.VoiceId().empty() && !Des.AiModel().empty(), "a voice and a model are named");
	SIMTEST_CHECK(Des.System().find("Shona") != std::string::npos && Des.System().find("'it'") != std::string::npos, "the rules name her and say vehicles are 'it'");

	// A small estate: the yard, a quarry, a bridge.
	Features F;
	F.Yard = {0, 0};
	F.Landmarks = {{"yard", "the yard", 0, 0, 0}, {"quarry", "the quarry", 800, -900, 40}, {"bridge", "the bridge on the Saddell Water", -600, -300, 10}};
	Site S;
	S.Kind = Spot::Track;
	S.X = 900;
	S.Z = -1200;   // north-east of the yard, past the quarry
	S.Y = 60;
	S.Setting = "trees";

	SIMTEST_SECTION("Every job has a sheet, and no sheet can hold the hidden fault");
	int Sheets = 0;
	bool bAllSame = true, bNoFaultWords = true, bNoCondition = true;
	for (const TypeRule& T : Dir.Rules())
		for (const std::string& K : T.Kinds)
			for (int Sp = 0; Sp < int(Spot::Count); ++Sp)
			{
				std::vector<std::string> Lies{""};
				for (const LieRule& L : T.Lies) Lies.push_back(L.Lie);
				for (const std::string& Lie : Lies)
				{
					Deal D;
					D.N = 7;
					D.Type = T.Type;
					D.Kind = K;
					D.Lie = Lie;
					D.Luck = Mix(1234, uint32_t(Sheets));
					S.Kind = Spot(Sp);
					std::vector<std::string> Conds = T.Conditions;
					if (Conds.empty()) Conds.push_back("");
					std::string First;
					for (const std::string& C : Conds)
					{
						D.Condition = C;
						const Sheet Sh = Des.SheetFor(R, D, S, F, F.Yard, 0, 3, 450);
						const std::string Text = Sh.Text();
						++Sheets;
						if (First.empty()) First = Text;
						// The proof: the sheet reads the same whatever the fixing did to the truck.
						if (Text != First) bAllSame = false;
						if (Conds.size() > 1)
						{
							if (Word(Text, C)) { bNoCondition = false; std::printf("       %s: \"%s\" named\n", T.Type.c_str(), C.c_str()); }
							for (const std::string& C2 : Conds)
								for (const std::string& W : Des.FaultWords(C2))
									if (Contains(Text, W) && W != "battery")   // (a caller may guess "the battery": the same line whatever the fault)
									{
										bNoFaultWords = false;
										std::printf("       %s/%s: \"%s\" on the sheet\n", T.Type.c_str(), C.c_str(), W.c_str());
									}
						}
						if (!Sh.Get("the job") || !Sh.Get("the vehicle") || !Sh.Get("caller")) bAllSame = false;
					}
				}
			}
	S.Kind = Spot::Track;
	std::printf("       %d sheets\n", Sheets);
	SIMTEST_CHECK(Sheets > 100, "sheets for every type, truck, spot and lie");
	SIMTEST_CHECK(bAllSame, "every sheet has its job, truck and caller, and is the same whatever the hidden condition");
	SIMTEST_CHECK(bNoCondition, "no sheet names its condition");
	SIMTEST_CHECK(bNoFaultWords, "no sheet with a choice of faults names one");

	Deal D;
	D.N = 3;
	D.Type = "fixOnSite";
	D.Kind = "ranger";
	D.Condition = "starter";
	D.Luck = 99;
	{
		const Sheet None = Des.SheetFor(R, D, S, F, F.Yard, 0, 0, 500);
		const Sheet Two = Des.SheetFor(R, D, S, F, F.Yard, 0, 2, 400);
		SIMTEST_CHECK(!None.Get("what else the caller has said"), "before any call back, only the call-in's clue");
		SIMTEST_CHECK(Two.Get("what else the caller has said") != nullptr, "after call backs, their clues are on the sheet");
		SIMTEST_CHECK(Two.Get("the pay") && *Two.Get("the pay") == "400 pounds", "the pay is the contract's now");
	}

	SIMTEST_SECTION("\"Am I close?\" from where the driver is");
	{
		const double True = std::hypot(900 - 400, -1200 + 500);
		const Position P = Des.Fix(D, S, F, {400, -500}, 300, 0, -1);
		SIMTEST_CHECK(std::fabs(P.Dist - True) <= True * 0.121, "the distance said is within 12% of the truth");
		const double Tb = BearingTo(400, -500, 900, -1200);
		SIMTEST_CHECK(std::fabs(std::remainder(P.Bearing - Tb, 360.0)) <= 8.01, "the direction said is within 8 degrees");
		SIMTEST_CHECK(Compass(P.Bearing) == "north-east" || Compass(P.Bearing) == "north", "north-east of the driver");
		SIMTEST_CHECK(!P.bAtYard && P.Mark == "the quarry", "away from the yard, the quarry the nearest landmark");
		const Position Nearer = Des.Fix(D, S, F, {700, -1000}, 300, 0, True);
		SIMTEST_CHECK(Nearer.Trend < 0, "driving toward it: closer");
		const Position Away = Des.Fix(D, S, F, {-200, 300}, 300, 0, True);
		SIMTEST_CHECK(Away.Trend > 0, "driving away: further");
		const Position After = Des.Fix(D, S, F, {400, -500}, 300, 3, -1);
		SIMTEST_CHECK(std::fabs(After.Dist - True) <= True * 0.03, "after three call backs she reads it closer to the truth");
		const Position Yard = Des.Fix(D, S, F, {20, 10}, 300, 0, -1);
		SIMTEST_CHECK(Yard.bAtYard, "at the yard, she knows it");
		SIMTEST_CHECK(Des.Fix(D, S, F, {890, -1190}, 300, 0, -1).Dist < 120, "beside it: right on top");
	}

	SIMTEST_SECTION("Her scripted replies (no AI), from typed questions");
	{
		const Sheet Sh = Des.SheetFor(R, D, S, F, F.Yard, 0, 1, 450);
		const Position P = Des.Fix(D, S, F, {400, -500}, 300, 0, -1);
		auto Ask = [&](const std::string& Q) {
			const std::string A = Des.Scripted(&Sh, P, Q);
			std::printf("       \"%s\" -> \"%s\"\n", Q.c_str(), A.c_str());
			return A;
		};
		SIMTEST_CHECK(Ask("Despatch, am I close?").find(Roughly(P.Dist)) != std::string::npos, "am I close: her distance");
		SIMTEST_CHECK(Contains(Ask("What kind of truck is it?"), "army"), "what is it: the Ranger as a caller sees it");
		SIMTEST_CHECK(Contains(Ask("Can it be towed?"), "roll"), "can it be towed: whether it rolls");
		SIMTEST_CHECK(Contains(Ask("How much does it pay?"), "450"), "the pay");
		SIMTEST_CHECK(Contains(Ask("Who called it in?"), Sh.Caller), "who rang");
		SIMTEST_CHECK(Contains(Ask("Is it on the road or in a field?"), "track"), "where it sits");
		SIMTEST_CHECK(Contains(Ask("What colour is it?"), "didn't say"), "not on the sheet: she doesn't know");
		const std::string Wrong = Ask("What's wrong with it?");
		SIMTEST_CHECK(!Contains(Wrong, "starter") && !Contains(Wrong, "solenoid"), "what's wrong: never the hidden fault");
		SIMTEST_CHECK(Contains(Des.Scripted(&Sh, P, "  "), "say again"), "nothing heard: say again");
		SIMTEST_CHECK(Contains(Des.Scripted(nullptr, P, "Am I close?"), "nothing on the books"), "no job: she says so");
		SIMTEST_CHECK(Des.Tidy("  \"am   I\nclose?\" ") == "am I close?", "a question tidied");
		SIMTEST_CHECK(int(Des.Tidy(std::string(1000, 'a')).size()) == Des.Limits().QuestionChars, "a question cut to the limit");
	}

	SIMTEST_SECTION("Callers with their own voices, and put through to them");
	{
		bool bVoices = true;
		for (const Caller& Cl : R.Said().Callers)
		{
			const std::string Who = Cl.From.empty() ? Cl.Name : Cl.Name + " " + Cl.From;
			const std::string& V = Des.CallerVoice(Who);
			if (V.empty() || V == Des.VoiceId())
			{
				bVoices = false;
				std::printf("       no voice of their own for %s\n", Who.c_str());
			}
		}
		SIMTEST_CHECK(bVoices, "every caller in lines.json has a voice, and none is Despatch's");
		SIMTEST_CHECK(Des.CallerVoice("Donaldson from the bank").empty(), "a name that only starts like a caller's isn't theirs");
		SIMTEST_CHECK(Des.WhatKind("Can you put me through to the caller?") == Ask::PutThrough, "\"put me through\"");
		SIMTEST_CHECK(Des.WhatKind("Let me talk to them") == Ask::PutThrough, "\"let me talk to them\"");
		SIMTEST_CHECK(Des.WhatKind("Back to Despatch please") == Ask::Back, "\"back to Despatch\"");
		SIMTEST_CHECK(Des.WhatKind("Am I close?") == Ask::Question, "a plain question");
		const Sheet Sh = Des.SheetFor(R, D, S, F, F.Yard, 0, 1, 450);
		SIMTEST_CHECK(Sh.Get("the caller's mood") != nullptr, "the caller's mood is on the sheet");
		const std::string Sys = Des.CallerSystem(Sh);
		SIMTEST_CHECK(Sys.find(Sh.Caller) != std::string::npos && Sys.find(*Sh.Get("the caller's mood")) != std::string::npos && Sys.find("'it'") != std::string::npos,
			"the caller's rules name them, their mood, and say vehicles are 'it'");
		const Position Far = Des.Fix(D, S, F, {400, -500}, 300, 0, -1), Near = Des.Fix(D, S, F, {800, -1100}, 300, 0, -1);
		const std::string T = Des.Turn(Sh, Far, "Can you see me?", true);
		SIMTEST_CHECK(T.find("WHAT YOU CAN HEAR: nothing yet") != std::string::npos && T.find("distance") == std::string::npos, "the caller can't see you, and gets no distances");
		SIMTEST_CHECK(Des.Turn(Sh, Near, "Can you hear me?", true).find("an engine close by") != std::string::npos, "near, they hear your engine");
		auto Ask2 = [&](const Position& P, const std::string& Q) {
			const std::string A = Des.Scripted(&Sh, P, Q, true);
			std::printf("       to the caller: \"%s\" -> \"%s\"\n", Q.c_str(), A.c_str());
			return A;
		};
		SIMTEST_CHECK(Contains(Ask2(Far, "Can you see me?"), "can't see"), "far off: they can't see you");
		SIMTEST_CHECK(Contains(Ask2(Near, "Am I close?"), "hear your engine"), "near: they hear your engine");
		SIMTEST_CHECK(Contains(Ask2(Far, "How much does it pay?"), "despatch"), "money: ask Despatch");
		SIMTEST_CHECK(Contains(Ask2(Far, "What colour is it?"), "couldn't tell"), "not on the sheet: they don't know");
		SIMTEST_CHECK(Contains(Des.Scripted(&Sh, Far, "Put me through to the caller"), Sh.Caller), "Despatch puts you through by name");
		SIMTEST_CHECK(Contains(Des.Scripted(&Sh, Far, "Back to despatch", true), "despatch here"), "and comes back on");
	}

	SIMTEST_SECTION("An AI's reply is checked before it is spoken");
	{
		const Sheet Sh = Des.SheetFor(R, D, S, F, F.Yard, 0, 0, 450);
		std::string Out;
		SIMTEST_CHECK(Des.Check("Aye, it's about a mile north-east of you. Keep going.", Sh, Out), "a plain reply passes");
		SIMTEST_CHECK(Out == "Aye, it's about a mile north-east of you. Keep going.", "... as it was said");
		SIMTEST_CHECK(!Des.Check("Sounds like the starter motor's gone.", Sh, Out), "a fault guessed is turned down");
		SIMTEST_CHECK(!Des.Check("As an AI I can't see the truck.", Sh, Out), "out of the world is turned down");
		SIMTEST_CHECK(!Des.Check("Press the button on the screen.", Sh, Out), "controls and screens are turned down");
		SIMTEST_CHECK(!Des.Check("   ", Sh, Out), "nothing is turned down");
		const std::string Long = "It's out past the quarry. " + std::string(300, 'x');
		SIMTEST_CHECK(Des.Check(Long, Sh, Out) && Out == "It's out past the quarry.", "a long reply is cut at a sentence");
		SIMTEST_CHECK(Des.Check("*crackle* \"It's by the quarry, over.\"", Sh, Out) && Out.find('*') == std::string::npos && Out.find('"') == std::string::npos, "no asterisks or quotes spoken");
		Spend Sp;
		Sp.SetLimit(Des.Limits().SessionCredits);
		int Replies = 0;
		const std::string Reply = "You're about a mile off, north-east of you. Nearest thing is the quarry.";
		while (Sp.Afford(Des.SpeakCost(Reply) + Des.HearCost(4))) { Sp.Add(Des.SpeakCost(Reply) + Des.HearCost(4)); ++Replies; }
		std::printf("       %d replies of %zu characters in a session's %.0f credits\n", Replies, Reply.size(), Des.Limits().SessionCredits);
		SIMTEST_CHECK(Replies >= 30 && !Sp.Afford(Des.SpeakCost(Reply)), "the session limit holds, with room for a good few calls");
	}

	SIMTEST_SECTION("The CB filter and the microphone's sound");
	{
		const int Rate = 16000;
		std::vector<int16_t> Low, High;
		for (int I = 0; I < Rate; ++I)
		{
			Low.push_back(int16_t(12000 * std::sin(2 * 3.14159265 * 80 * I / Rate)));
			High.push_back(int16_t(12000 * std::sin(2 * 3.14159265 * 1000 * I / Rate)));
		}
		std::vector<int16_t> L = Low, H = High;
		CBFilter(L, Rate, 0, 1);
		CBFilter(H, Rate, 0, 1);
		SIMTEST_CHECK(L.size() > Low.size() + Rate / 5, "a squelch tail is added");
		SIMTEST_CHECK(Rms(L, Rate / 10, Rate / 2) < Rms(H, Rate / 10, Rate / 2) * 0.35, "the low hum is cut, the voice band kept");
		std::vector<int16_t> Quiet(Rate, 0), Far = Quiet;
		CBFilter(Quiet, Rate, 0, 2);
		CBFilter(Far, Rate, 1, 2);
		SIMTEST_CHECK(Rms(Far, Rate / 10, Rate / 2) > Rms(Quiet, Rate / 10, Rate / 2) * 2, "a weak signal has more static");
		std::vector<float> Mic(48000 * 2);
		for (size_t I = 0; I < Mic.size(); ++I) Mic[I] = 0.5f;
		const std::vector<int16_t> Mono = ToMono16(Mic.data(), 48000, 2, 48000);
		SIMTEST_CHECK(Mono.size() == 16000 && std::abs(Mono[100] - 16384) < 2, "a stereo 48 kHz second becomes 16 kHz mono");
		const std::vector<uint8_t> W = Wav(Mono, 16000);
		SIMTEST_CHECK(W.size() == 44 + 32000 && W[0] == 'R' && W[8] == 'W', "a .wav file of it");
		// (Co-op: a voice crosses the network as mu-law, a byte a sample.)
		std::vector<int16_t> Tone(Rate);
		for (int I = 0; I < Rate; ++I) Tone[size_t(I)] = int16_t(12000.0 * std::sin(I * 2 * 3.14159265 * 440.0 / Rate) + (I % 7 == 0 ? -31000 * (I % 2) : 0));
		Tone[0] = 32767;
		Tone[1] = -32768;
		Tone[2] = 0;
		const std::vector<uint8_t> U = MuLaw(Tone);
		const std::vector<int16_t> Back = UnMuLaw(U.data(), U.size());
		double Worst = 0;
		for (size_t I = 0; I < Tone.size(); ++I)
			Worst = std::max(Worst, std::abs(double(Back[I]) - Tone[I]) / std::max(256.0, std::abs(double(Tone[I]))));
		SIMTEST_CHECK(U.size() == Tone.size() && Back.size() == Tone.size(), "mu-law is a byte a sample, and back");
		SIMTEST_CHECK(Worst < 0.07, ("mu-law keeps every sample within its step (worst " + std::to_string(Worst) + ")").c_str());
		SIMTEST_CHECK(Back[2] == 0 && Back[0] > 32000 && Back[1] < -32000, "silence stays silent and the peaks stay peaks");
	}
	return SimTest::Finish("despatcher_test");
}
