// Hand-authored Niagara systems (Docs/WorkshopFx.md; the rules in Docs/Authoring.md).
//
// The workshop's effects (blasting, primer and paint spray, the oil can, welding, leak drips and puddles,
// wheel water) are Niagara systems made by hand in the editor on Si-Beast and kept under
// Content/Authored/Niagara/Workshop (/Game/Authored/Niagara/Workshop). No script or builder makes them. The game only feeds
// each one its user parameters (where, which way, how hard, what colour, what was born this frame); the
// particles themselves are simulated by Niagara on the GPU, colliding with what is really there.
//
// Each system has a CONTRACT: the user parameters, by name and type, that the code sets. The editor author
// keeps to it, and -DIWorkFxCheck (Fx/DIWorkFxCheck) fails any authored system that lacks one or has the
// wrong type, so the two can't drift apart. A missing system is an error in the log and in its test, never a
// quiet fallback to an older look (Docs/Authoring.md rule 3).
#pragma once

#include "CoreMinimal.h"

class AActor;
class UNiagaraComponent;
class UNiagaraSystem;
class USceneComponent;
struct FNiagaraTypeDefinition;

namespace DIAuthoredFx
{
// The types a contract's parameter can have (as in the editor's "User Parameters" panel).
enum class EParam : uint8
{
	Float,
	Int,
	Bool,
	Vec3,       // a direction or a velocity (Vector)
	Position,   // a place in the world (Position, LWC-safe)
	Colour,     // Linear Color
	Vec4,
	ArrayFloat, // Array Float data interface
	ArrayVec4,  // Array Float4 (Vector 4) data interface
};

struct FParam
{
	const TCHAR* Name;   // without "User."
	EParam Type;
	const TCHAR* What;   // what the code puts in it (units)
};

struct FContract
{
	const TCHAR* System;   // NS_DI..., under /Game/Authored/Niagara/Workshop
	const TCHAR* What;
	TArray<FParam> Params;
};

// Every authored workshop system and its parameters (the same table Docs/WorkshopFx.md lists).
const TArray<FContract>& Contracts();
const FContract* ContractOf(const TCHAR* System);

// "/Game/Authored/Niagara/Workshop/<System>.<System>".
FString PathOf(const TCHAR* System);
// The authored system, or nullptr after an error in the log (once a system) naming what's missing.
UNiagaraSystem* Load(const TCHAR* System);
// "" when System exposes every parameter of its contract with the right type; else what's wrong.
FString Check(const UNiagaraSystem* System, const FContract& Contract);
FNiagaraTypeDefinition TypeOf(EParam Type);

// A Niagara component wearing the authored system, registered on Owner (attached to AttachTo, or in world
// space when that's null), not active yet. Null (and the error logged) when the system is missing.
UNiagaraComponent* Make(AActor* Owner, const TCHAR* System, FName Name, USceneComponent* AttachTo = nullptr);
// The system's fixed bounds for this frame, from World, a box (world, cm) around what is being fed and
// where it can fly. The systems are GPU sims with fixed bounds; their particles live in world space while
// the component sits at its owner's root (often the world's origin), so the code sets the bounds where
// the work is. While the component is active the box only grows (what is still in the air stays covered),
// unless it would pass 15 m across, when it starts again from World; bKeep false always takes World.
void Cover(UNiagaraComponent* C, const FBox& World, bool bKeep = true);
// On while wanted, and for Linger seconds after (what is in the air finishes); off when long quiet.
void Wake(UNiagaraComponent* C, bool bWanted, double& Quiet, double Dt, double Linger = 4.0);
} // namespace DIAuthoredFx
