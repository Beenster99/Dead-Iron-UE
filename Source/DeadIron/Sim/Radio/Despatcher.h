// The despatcher you talk to on the CB, plain C++ (Docs/Despatcher.md; the person's plan, 7 Dec 2026).
// You hold the talk key at a set and ask; she answers from the job's fact sheet and nothing else.
//
//   Sheet:     what a caller would really know of a job: who rang, what it is, what they said, where and
//              how it sits, what they can see (only the clues already given), the pay. Built from the deal
//              alone, never from her fixing's condition, so the hidden fault cannot be on it
//              (SimTest/Despatcher proves the sheet is the same whatever the condition).
//   Position:  the game's own sums for "am I close?": distance, direction and the nearest landmark from
//              where the asker is, a little rounded as a person says them, closer or further than last time.
//   Prompt:    the rules and the sheet and position as text, for the AI (Data/Radio/despatcher.json "rules").
//   Scripted:  her answer without the AI: a few plain lines picked by the question's words. Used when there
//              is no key, no connection or the spend limit is reached, and when the AI's reply fails Check.
//   Check:     an AI reply is kept only if it is short, stays in the world and names no fault the sheet doesn't.
//   Callers:   each caller's own voice (a call-in is spoken in it), and "put me through to the caller": the
//              caller answers from the same sheet, in the first person (CallerSystem, bCaller). They can't
//              see you; they hear your engine once you're near (CallerHears).
//
// Everything here is the same on every machine for the same deal; places are sim metres, bearings degrees
// from north (-z) clockwise.
#pragma once

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "Director/Director.h"
#include "Director/Sites.h"
#include "Radio/CallIn.h"

namespace DeadIronRadio
{
// One job's sheet: lines of "what: words", in order.
struct Sheet
{
	int Deal = 0;
	std::string Caller;
	std::vector<std::pair<std::string, std::string>> Facts;
	const std::string* Get(const std::string& Key) const;
	std::string Text() const;
};

// What the game works out of where the asker is.
struct Position
{
	bool bKnown = false;      // the asker's place is known (from a cab, or on foot anywhere)
	bool bAtYard = false;     // at (or by) the yard
	double Dist = 0;          // what she says, rounded (m)
	double Bearing = 0;       // from the asker to the job, rounded a little (degrees)
	std::string Mark;         // the nearest named landmark to the asker, "" none in reach
	double MarkDist = 0;
	int Trend = 0;            // -1 closer than last asked, 1 further, 0 first time or about the same
	std::string Text() const; // lines for the prompt and the sheet
};

// What a question asks of the set: an ordinary question, to be put through to the caller, or back to Despatch.
enum class Ask
{
	Question,
	PutThrough,
	Back
};

struct DespatchLimits
{
	int ReplyChars = 200;
	int QuestionChars = 300;
	double SessionCredits = 3000;
	double TalkSeconds = 15;
	double CreditsPerChar = 0.5;
	double CreditsPerSecondHeard = 0.3;
};

// The ElevenLabs session spend (the person: a limit in credits, 7 Dec 2026).
class Spend
{
public:
	void SetLimit(double Credits) { Limit = Credits; }
	double Used() const { return Spent; }
	double Left() const { return Limit - Spent; }
	bool Afford(double Credits) const { return Spent + Credits <= Limit; }
	void Add(double Credits) { Spent += Credits; }

private:
	double Limit = 3000, Spent = 0;
};

class Despatcher
{
public:
	bool Read(const DeadIronSim::Json& J, std::string* Error = nullptr);
	bool Load(const std::string& Path, std::string* Error = nullptr);

	const std::string& Name() const { return HerName; }
	const std::string& VoiceId() const { return Voice; }
	const std::string& VoiceModel() const { return VoiceModelId; }
	const std::string& SttModel() const { return SttModelId; }
	const std::string& AiModel() const { return AiModelId; }
	const std::string& AiEffort() const { return Effort; }
	int AiMaxTokens() const { return MaxTokens; }
	double AiTimeout() const { return Timeout; }
	const DespatchLimits& Limits() const { return Lim; }

	// The sheet for a deal. CallBacks: how many call backs were made (the clues given so far); Pay: the
	// contract's pay now (0 unknown).
	Sheet SheetFor(const Radio& R, const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S, const DeadIronDirector::Features& F,
		DeadIronDirector::Point Yard, double YardY, int CallBacks, int Pay) const;
	// Where the asker is against the job. LastDist: the true distance when they last asked (<0 never).
	// CallBacks narrows her rounding as it narrows the wedges.
	Position Fix(const DeadIronDirector::Deal& D, const DeadIronDirector::Site& S, const DeadIronDirector::Features& F,
		DeadIronDirector::Point Asker, double YardNear, int CallBacks, double LastDist) const;

	// The AI's instructions (the rules, her name filled in), and the turn: sheet, position, the question.
	// bCaller: the caller's rules and what the caller can hear in place of the position.
	std::string System() const;
	std::string CallerSystem(const Sheet& S) const;
	std::string Turn(const Sheet& S, const Position& P, const std::string& Question, bool bCaller = false) const;
	// Her answer (or, bCaller, the caller's) without the AI.
	std::string Scripted(const Sheet* S, const Position& P, const std::string& Question, bool bCaller = false) const;
	// What a question asks: put through to the caller, back to Despatch, or a question.
	Ask WhatKind(const std::string& Question) const;
	// Despatch's line putting you through, and coming back on.
	std::string PutThroughLine(const Sheet* S) const;
	std::string BackLine() const;
	// A caller's voice by who they are ("Donald from the forestry"; "" none: Despatch's), and whether a
	// caller near the asker hears their engine (within this many metres).
	const std::string& CallerVoice(const std::string& Caller) const;
	static constexpr double CallerHears = 400;
	// Whether an AI reply may be spoken: not empty, short enough, in the world, and naming no fault (of any
	// condition, Data/Radio/despatcher.json "faultWords") that the sheet doesn't. Out: the reply tidied.
	bool Check(const std::string& Reply, const Sheet& S, std::string& Out) const;
	// A question as heard, tidied and cut to the limit ("" if nothing was said).
	std::string Tidy(const std::string& Heard) const;
	// What a reply costs to speak, and a question to hear (seconds of talk), in credits.
	double SpeakCost(const std::string& Reply) const { return double(Reply.size()) * Lim.CreditsPerChar; }
	double HearCost(double Seconds) const { return Seconds * Lim.CreditsPerSecondHeard; }

	// The fault words for a condition (the checks).
	const std::vector<std::string>& FaultWords(const std::string& Condition) const;

private:
	std::string HerName = "Shona", CallSign = "Despatch";
	std::string Voice, VoiceModelId, SttModelId, AiModelId = "claude-opus-5-5", Effort = "low";
	int MaxTokens = 1024;
	double Timeout = 12;
	DespatchLimits Lim;
	std::vector<std::string> Rules, CallerRules, Banned;
	std::map<std::string, std::pair<std::string, std::string>> Callers;   // name: voice, who they are
	std::map<std::string, std::map<std::string, std::string>> Jobs;
	std::map<std::string, std::string> Kinds, Spots, Settings, Lies, Lines;
	std::map<std::string, std::vector<std::string>> Faults;
	std::string Line(const std::string& Key, const std::vector<std::pair<std::string, std::string>>& Fill, bool bCaller = false) const;
};

// Lower case, letters, digits and spaces only (what the matching and the checks read).
std::string Plain(const std::string& S);
} // namespace DeadIronRadio
