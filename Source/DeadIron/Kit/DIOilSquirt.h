// The penetrating oil can's spray, seen and heard (the person, 1 Dec 2026: "penetrating oil needs to squirt
// oil from the nozzle and make a sound"). Hold left mouse with the can in hand, anywhere: a thin amber jet
// comes out of the end of its straw where you are looking (Sim/Jet Jet, EJet::Oil, drawn by
// Jet/ADIJetFx) and lands on what it meets, with the can's own sounds (Data/Sounds/Workshop
// oil_squirt_on_0, the looped oil_squirt_0 while held, oil_squirt_off_0; Tools/workshop/make_oil_sounds.py).
// The oiling itself (the stop lever, a wheel's studs) is the fix and machine hands' as before: this is
// what it looks and sounds like, on every machine but a dedicated server. Where it lands, the part is
// wetted (Leak/DIOilSpots: wet, dark and glossy on rust, soaking in over minutes).
//
// Whether it is squirting is UDIKitComponent's (the owner's left mouse, told to the host, replicated to
// the others). The nozzle: the in-hand mesh's "Nozzle" socket (Tools/tools/blender_hand_tools.py writes it
// into Data/Tools/tools.json), or, on a mesh imported before it, the far end of the straw from its bounds.
#pragma once

#include "CoreMinimal.h"

class ADIJetFx;
class UAudioComponent;
class UDIKitComponent;

struct FDIOilSquirt
{
	// One frame: whether this player's can is squirting now.
	void Tick(UDIKitComponent* Kit, bool bOn, float Dt);
	// Put away (the player gone).
	void End();
	// For the tests: drops in the air now, and whether the can's spray is heard.
	int32 Drops() const;
	bool Sounding() const;
	// Where the spray leaves the straw and which way (world), from the in-hand mesh and the aim.
	static bool NozzleOf(const UDIKitComponent* Kit, FVector& OutAt, FVector& OutDir);
	// The oil's colour in the jet (linear): a clear deep amber.
	static FLinearColor OilColour();
	// How much of it lands where it meets something (ml a second): Leak/DIOilSpots wets the part there.
	static constexpr double MlPerSecond = 1.5;

private:
	TWeakObjectPtr<ADIJetFx> Fx;
	TWeakObjectPtr<UAudioComponent> Loop;
	bool bWas = false;
};
