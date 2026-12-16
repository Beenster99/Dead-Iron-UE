#include "Game/DIKeys.h"

#include "Front/FrontRules.h"
#include "Game/DISettings.h"
#include "EnhancedActionKeyMapping.h"
#include "InputMappingContext.h"
#include "GameFramework/PlayerController.h"
#include "HAL/PlatformTime.h"
#include "Misc/ConfigCacheIni.h"

namespace DIKeysDetail
{
const TCHAR* KeysSection = TEXT("DeadIron.Keys");
constexpr uint8 F = FDIKeys::Foot, D = FDIKeys::Drive, FD = FDIKeys::Both;
const TCHAR* Walk = TEXT("ON FOOT");
const TCHAR* Hands = TEXT("HANDS AND TOOLS");
const TCHAR* HotBar = TEXT("HOT BAR");
const TCHAR* Workshop = TEXT("WINCH AND PAINT");
const TCHAR* Driving = TEXT("DRIVING");
const TCHAR* Cab = TEXT("IN THE CAB");
const TCHAR* Anywhere = TEXT("ANYWHERE");

// Pad defaults: a button alone, with LB held, or none.
#define PAD_(K) FDIPadKey{EKeys::K, false}
#define LB_(K) FDIPadKey{EKeys::K, true}
#define NO_ FDIPadKey{}

// In EDIKey's order. The defaults are the keys each system read before rebinding came in.
// (Made the first time it's asked for, not at start-up: Unreal's EKeys must exist first.)
const FDIKeys::FAction* ActionList()
{
	static const FDIKeys::FAction List[] = {
	{TEXT("WalkForward"), TEXT("Walk forward"), F, Walk, {EKeys::W, FKey()}, {NO_, NO_}},
	{TEXT("WalkBack"), TEXT("Walk back"), F, Walk, {EKeys::S, FKey()}, {NO_, NO_}},
	{TEXT("WalkLeft"), TEXT("Walk left"), F, Walk, {EKeys::A, FKey()}, {NO_, NO_}},
	{TEXT("WalkRight"), TEXT("Walk right"), F, Walk, {EKeys::D, FKey()}, {NO_, NO_}},
	{TEXT("Run"), TEXT("Run (hold)"), F, Walk, {EKeys::LeftShift, FKey()}, {NO_, NO_}},
	{TEXT("Crouch"), TEXT("Crouch"), F, Walk, {EKeys::LeftControl, EKeys::C}, {PAD_(Gamepad_RightThumbstick), NO_}},
	{TEXT("Jump"), TEXT("Jump"), F, Walk, {EKeys::SpaceBar, FKey()}, {PAD_(Gamepad_FaceButton_Left), NO_}},
	{TEXT("Board"), TEXT("Get in the driving seat (at a door)"), F, Walk, {EKeys::F, FKey()}, {PAD_(Gamepad_FaceButton_Top), NO_}},
	{TEXT("Work"), TEXT("Work, or pick up / push (hold) what you look at; carrying: put it down at the square"), F, Hands, {EKeys::LeftMouseButton, FKey()}, {PAD_(Gamepad_FaceButton_Bottom), NO_}},
	{TEXT("AltWork"), TEXT("Second work button (hold)"), F, Hands, {EKeys::RightMouseButton, FKey()}, {LB_(Gamepad_FaceButton_Top), NO_}},
	{TEXT("Interact"), TEXT("Open or close, undo a cap, pick up a part, switch a work light (the left mouse does it too)"), F, Hands, {EKeys::E, EKeys::LeftMouseButton}, {PAD_(Gamepad_FaceButton_Bottom), NO_}},
	{TEXT("Drop"), TEXT("Put down what you're carrying where the square shows (as left mouse)"), F, Hands, {EKeys::G, FKey()}, {LB_(Gamepad_FaceButton_Bottom), NO_}},
	{TEXT("Pack"), TEXT("Put what you're carrying in the backpack"), F, Hands, {EKeys::Q, FKey()}, {PAD_(Gamepad_FaceButton_Right), NO_}},
	{TEXT("Backpack"), TEXT("Backpack open / closed"), F, Hands, {EKeys::Tab, EKeys::I}, {LB_(Gamepad_DPad_Up), NO_}},
	{TEXT("Hot1"), TEXT("Hot bar 1"), F, HotBar, {EKeys::One, FKey()}, {NO_, NO_}},
	{TEXT("Hot2"), TEXT("Hot bar 2"), F, HotBar, {EKeys::Two, FKey()}, {NO_, NO_}},
	{TEXT("Hot3"), TEXT("Hot bar 3"), F, HotBar, {EKeys::Three, FKey()}, {NO_, NO_}},
	{TEXT("Hot4"), TEXT("Hot bar 4"), F, HotBar, {EKeys::Four, FKey()}, {NO_, NO_}},
	{TEXT("Hot5"), TEXT("Hot bar 5"), F, HotBar, {EKeys::Five, FKey()}, {NO_, NO_}},
	{TEXT("Hot6"), TEXT("Hot bar 6"), F, HotBar, {EKeys::Six, FKey()}, {NO_, NO_}},
	{TEXT("Hot7"), TEXT("Hot bar 7"), F, HotBar, {EKeys::Seven, FKey()}, {NO_, NO_}},
	{TEXT("Hot8"), TEXT("Hot bar 8"), F, HotBar, {EKeys::Eight, FKey()}, {NO_, NO_}},
	{TEXT("Hot9"), TEXT("Hot bar 9"), F, HotBar, {EKeys::Nine, FKey()}, {NO_, NO_}},
	{TEXT("Hot10"), TEXT("Hot bar 10"), F, HotBar, {EKeys::Zero, FKey()}, {NO_, NO_}},
	{TEXT("AdjustUp"), TEXT("Tool setting up (the torque wrench's torque, the jack's handle, the strap's length...), or what you carry put down further off"), F, Hands, {EKeys::MouseScrollUp, FKey()}, {PAD_(Gamepad_DPad_Right), NO_}},
	{TEXT("AdjustDown"), TEXT("Tool setting down, or what you carry put down nearer"), F, Hands, {EKeys::MouseScrollDown, FKey()}, {PAD_(Gamepad_DPad_Left), NO_}},
	{TEXT("WinchIn"), TEXT("Winch in (hold, at the control box)"), F, Workshop, {EKeys::U, FKey()}, {PAD_(Gamepad_RightTrigger), NO_}},
	{TEXT("WinchOut"), TEXT("Winch out (hold, at the control box)"), F, Workshop, {EKeys::Y, FKey()}, {PAD_(Gamepad_LeftTrigger), NO_}},
	{TEXT("Hook"), TEXT("Take, hook on or hand over the winch hook; hook a part on the engine crane"), F, Workshop, {EKeys::H, FKey()}, {LB_(Gamepad_RightShoulder), NO_}},
	// (The person, 1 Dec 2026: Z lies down, so the spray gun's colours went to comma and full stop, < and >,
	// and its prompt names the bound keys, never a written-in "Z X". On a pad: LB + the D-pad's left and
	// right for the colour (Dead Iron's unported seat-hop keeps them in the seat only). SimTest/Prompts
	// checks that no two actions share a key or button where both are used.)
	{TEXT("ColourPrev"), TEXT("Spray gun: previous colour"), F, Workshop, {EKeys::Comma, FKey()}, {LB_(Gamepad_DPad_Left), NO_}},
	{TEXT("ColourNext"), TEXT("Spray gun: next colour"), F, Workshop, {EKeys::Period, FKey()}, {LB_(Gamepad_DPad_Right), NO_}},
	{TEXT("Finish"), TEXT("Spray gun: next finish"), F, Workshop, {EKeys::B, FKey()}, {NO_, NO_}},
	{TEXT("Coat"), TEXT("Spray gun: next coat (primer, colour, lacquer)"), F, Workshop, {EKeys::N, FKey()}, {NO_, NO_}},
	{TEXT("HoistUp"), TEXT("Hoist remote: hook up (each wheel notch; a key, held)"), F, Workshop, {EKeys::MouseScrollUp, FKey()}, {PAD_(Gamepad_RightTrigger), NO_}},
	{TEXT("HoistDown"), TEXT("Hoist remote: hook down (each wheel notch; a key, held)"), F, Workshop, {EKeys::MouseScrollDown, FKey()}, {PAD_(Gamepad_LeftTrigger), NO_}},
	{TEXT("HoistLeft"), TEXT("Hoist remote: trolley to your left (hold); a truck crane: turn it to your left"), F, Workshop, {EKeys::Left, FKey()}, {LB_(Gamepad_LeftTrigger), NO_}},
	{TEXT("HoistRight"), TEXT("Hoist remote: trolley to your right (hold); a truck crane: turn it to your right"), F, Workshop, {EKeys::Right, FKey()}, {LB_(Gamepad_RightTrigger), NO_}},
	{TEXT("CraneOut"), TEXT("Hoist remote: bridge forward, away from you (hold); a truck crane: boom out"), F, Workshop, {EKeys::Up, FKey()}, {LB_(Gamepad_DPad_Down), NO_}},
	{TEXT("CraneIn"), TEXT("Hoist remote: bridge back, toward you (hold); a truck crane: boom in"), F, Workshop, {EKeys::Down, FKey()}, {LB_(Gamepad_LeftThumbstick), NO_}},
	{TEXT("HotNext"), TEXT("Hot bar: next thing"), F, HotBar, {FKey(), FKey()}, {PAD_(Gamepad_RightShoulder), NO_}},
	{TEXT("HotPrev"), TEXT("Hot bar: last thing"), F, HotBar, {FKey(), FKey()}, {PAD_(Gamepad_LeftShoulder), NO_}},
	{TEXT("Lie"), TEXT("Lie down on your back (on the creeper you look at or stand over), again to get up"), F, Walk, {EKeys::Z, EKeys::L}, {LB_(Gamepad_RightThumbstick), NO_}},
	{TEXT("Push"), TEXT("Push the vehicle you face (her handbrake off: walk into her), again to stop"), F, Walk, {EKeys::P, FKey()}, {LB_(Gamepad_Special_Right), NO_}},
	// (The gun's trigger: the left mouse as Work is, and RT on a pad, a trigger for a trigger. Work sprays too.)
	{TEXT("Spray"), TEXT("Pressure washer gun in hand: spray (hold)"), F, Hands, {EKeys::LeftMouseButton, FKey()}, {PAD_(Gamepad_RightTrigger), NO_}},
	{TEXT("Throttle"), TEXT("Accelerator"), D, Driving, {EKeys::W, EKeys::Up}, {PAD_(Gamepad_RightTrigger), NO_}},
	{TEXT("Brake"), TEXT("Brake"), D, Driving, {EKeys::S, EKeys::Down}, {PAD_(Gamepad_LeftTrigger), NO_}},
	{TEXT("SteerLeft"), TEXT("Steer left"), D, Driving, {EKeys::A, EKeys::Left}, {NO_, NO_}},
	{TEXT("SteerRight"), TEXT("Steer right"), D, Driving, {EKeys::D, EKeys::Right}, {NO_, NO_}},
	{TEXT("Handbrake"), TEXT("Handbrake on / off"), D, Driving, {EKeys::SpaceBar, FKey()}, {PAD_(Gamepad_FaceButton_Right), NO_}},
	{TEXT("GearUp"), TEXT("Gear up"), D, Driving, {EKeys::LeftShift, FKey()}, {PAD_(Gamepad_RightShoulder), NO_}},
	{TEXT("GearDown"), TEXT("Gear down"), D, Driving, {EKeys::C, FKey()}, {PAD_(Gamepad_LeftShoulder), NO_}},
	{TEXT("Range"), TEXT("High / low range"), D, Driving, {EKeys::R, FKey()}, {PAD_(Gamepad_DPad_Up), NO_}},
	{TEXT("FourWD"), TEXT("Four-wheel drive in / out"), D, Driving, {EKeys::T, FKey()}, {PAD_(Gamepad_DPad_Left), NO_}},
	// (G since 16 Dec 2026: K became the compass, held on foot and driving. G is beside R and T, range and four-wheel drive.)
	{TEXT("DiffLock"), TEXT("Diff lock in / out"), D, Driving, {EKeys::G, FKey()}, {PAD_(Gamepad_DPad_Right), NO_}},
	{TEXT("Master"), TEXT("Battery master switch"), D, Cab, {EKeys::I, FKey()}, {LB_(Gamepad_FaceButton_Right), NO_}},
	{TEXT("Starter"), TEXT("Starter (hold)"), D, Cab, {EKeys::E, FKey()}, {LB_(Gamepad_FaceButton_Bottom), NO_}},
	{TEXT("Stop"), TEXT("Engine stop"), D, Cab, {EKeys::O, FKey()}, {LB_(Gamepad_FaceButton_Top), NO_}},
	{TEXT("HandThrottleUp"), TEXT("Hand throttle up"), D, Cab, {EKeys::RightBracket, FKey()}, {LB_(Gamepad_DPad_Up), NO_}},
	{TEXT("HandThrottleDown"), TEXT("Hand throttle down"), D, Cab, {EKeys::LeftBracket, FKey()}, {LB_(Gamepad_DPad_Down), NO_}},
	{TEXT("View"), TEXT("Camera: in the cab / outside"), D, Cab, {EKeys::V, FKey()}, {PAD_(Gamepad_Special_Left), NO_}},
	{TEXT("Leave"), TEXT("Get out"), D, Cab, {EKeys::F, FKey()}, {PAD_(Gamepad_FaceButton_Top), NO_}},
	{TEXT("SeatWork"), TEXT("Press the switch, or take the lever, you look at"), D, Cab, {EKeys::LeftMouseButton, FKey()}, {PAD_(Gamepad_FaceButton_Bottom), NO_}},
	{TEXT("SeatWorkBack"), TEXT("Move the lever you look at the other way (gear down, less)"), D, Cab, {EKeys::RightMouseButton, FKey()}, {NO_, NO_}},
	{TEXT("Horn"), TEXT("Horn (hold; it sounds with the master switch on, weaker on flat batteries)"), D, Cab, {EKeys::H, FKey()}, {LB_(Gamepad_RightShoulder), NO_}},
	{TEXT("Lights"), TEXT("Headlamps on / off (they want the master switch on)"), D, Cab, {EKeys::L, FKey()}, {LB_(Gamepad_FaceButton_Left), NO_}},
	{TEXT("CamCloser"), TEXT("The view from behind her: nearer (in the cab the D-pad works the range)"), D, Driving, {EKeys::MouseScrollUp, FKey()}, {PAD_(Gamepad_DPad_Up), NO_}},
	{TEXT("CamFurther"), TEXT("The view from behind her: further off"), D, Driving, {EKeys::MouseScrollDown, FKey()}, {PAD_(Gamepad_DPad_Down), NO_}},
	{TEXT("Help"), TEXT("Help (the in-game manual)"), FD, Anywhere, {EKeys::F1, FKey()}, {PAD_(Gamepad_DPad_Up), PAD_(Gamepad_Special_Right)}},
	{TEXT("Menu"), TEXT("The Esc menu (Esc on the keyboard always opens it)"), FD, Anywhere, {FKey(), FKey()}, {PAD_(Gamepad_Special_Right), LB_(Gamepad_Special_Right)}},
	{TEXT("RightTruck"), TEXT("Stand a truck on her side or roof back on her wheels"), FD, Anywhere, {EKeys::BackSpace, FKey()}, {NO_, NO_}},
	{TEXT("Map"), TEXT("The paper map and the CB radio"), FD, Anywhere, {EKeys::M, FKey()}, {PAD_(Gamepad_DPad_Down), NO_}},
	// (The person, 30 Nov 2026: the build sheets on a screen of their own on Tab. LB + View: free in both places.)
	{TEXT("Trucks"), TEXT("Your trucks: each one's upgrades and their wear"), FD, Anywhere, {EKeys::F2, FKey()}, {LB_(Gamepad_Special_Left), LB_(Gamepad_Special_Left)}},
	// (The person, 3 Dec 2026: a passenger seat, and "change seat option when inside". Docs/Passengers.md.)
	{TEXT("ChangeSeat"), TEXT("Change seat: driver's to passenger's, or a passenger to the free seat"), FD, Cab, {EKeys::X, FKey()}, {NO_, NO_}},
	// (The person, 3 Dec 2026: "Add ping in the same way as torque shed". Docs/Ping.md.)
	{TEXT("Ping"), TEXT("Ping: mark the spot you look at for everyone"), FD, Anywhere, {EKeys::MiddleMouseButton, FKey()}, {NO_, NO_}},
	// (The person, 7 Dec 2026: the despatcher's talk key "mappable - T can be default if it isnt used". T is
	// four-wheel drive in the seat, and J and the keys round T are taken, so Caps Lock: under the left hand
	// as T is, free on foot and driving. Docs/Despatcher.md.)
	{TEXT("Talk"), TEXT("CB: hold to talk to the despatcher (at the shed's set or in a cab)"), FD, Anywhere, {EKeys::CapsLock, FKey()}, {NO_, NO_}},
	// (Engine plan E6, 14 Dec 2026, Docs/Clutch.md) Only with Settings > Gameplay > Clutch on "clutch button" or "full
	// pedal": held, the clutch is down. Q is free in the seat (it packs the backpack on foot); on a pad the left stick
	// pressed in (free while driving; LB + LT would brake too). Bound to a trigger or a pedal's axis, its travel is the pedal's.
	{TEXT("Clutch"), TEXT("Clutch (hold; with Settings > Gameplay > Clutch on button or full pedal)"), D, Driving, {EKeys::Q, FKey()}, {PAD_(Gamepad_LeftThumbstick), NO_}},
	// (15 Dec 2026, the person's Wetherby feedback: "an UP and DOWN for the crane additional to the side to side and
	// the extension".) Page Up / Page Down, free on foot; on a pad LB + the D-pad's right and left, the spray gun's
	// colour buttons (never in a hand with the crane's controls).
	{TEXT("CraneRaise"), TEXT("A truck crane's controls: boom up (hold)"), F, Workshop, {EKeys::PageUp, FKey()}, {LB_(Gamepad_DPad_Right), NO_}},
	{TEXT("CraneLower"), TEXT("A truck crane's controls: boom down (hold)"), F, Workshop, {EKeys::PageDown, FKey()}, {LB_(Gamepad_DPad_Left), NO_}},
	// (16 Dec 2026, the person: "hold the K key and an actual compass is brought up in hand so that we can just look at
	// the compass. This should be accessible on foot and also while driving." Compass/DIHandCompass, Docs/Ping.md. No pad
	// button by default: every one is taken in one place or the other; one can be set in Key bindings.)
	{TEXT("Compass"), TEXT("Compass: hold to bring it up in your hand and read it (on foot or driving)"), FD, Anywhere, {EKeys::K, FKey()}, {NO_, NO_}},
	};
	static_assert(UE_ARRAY_COUNT(List) == (int32)EDIKey::Count, "one action per EDIKey");
	return List;
}
#undef PAD_
#undef LB_
#undef NO_
} // namespace DIKeysDetail

using namespace DIKeysDetail;

const FDIKeys::FAction& FDIKeys::Action(EDIKey A)
{
	return ActionList()[FMath::Clamp((int32)A, 0, (int32)EDIKey::Count - 1)];
}

namespace DIKeysDetail
{
FString PadToText(const FDIPadKey& P)
{
	return P.IsValid() ? FString(P.bLB ? TEXT("LB+") : TEXT("")) + P.Key.ToString() : FString();
}
FDIPadKey PadFromText(const FString& T)
{
	FDIPadKey P;
	FString K = T.TrimStartAndEnd();
	if (K.RemoveFromStart(TEXT("LB+"))) P.bLB = true;
	if (!K.IsEmpty()) P.Key = FKey(FName(*K));
	if (!FDIKeys::PadBindable(P.Key)) P = FDIPadKey();
	return P;
}

// Saved as "key,key,pad,pad" ("LB+" before a combo).
void LoadKeys(TArray<FKey>& T, TArray<FDIPadKey>& Pads)
{
	const FDIKeys::FAction* Actions = ActionList();
	T.SetNum((int32)EDIKey::Count * FDIKeys::Slots);
	Pads.SetNum((int32)EDIKey::Count * 2);
	for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
	{
		for (int32 S = 0; S < FDIKeys::Slots; ++S) T[I * FDIKeys::Slots + S] = Actions[I].Default[S];
		for (int32 S = 0; S < 2; ++S) Pads[I * 2 + S] = Actions[I].Pad[S];
		FString Saved;
		if (GConfig && GConfig->GetString(KeysSection, Actions[I].Id, Saved, GGameUserSettingsIni))
		{
			TArray<FString> Names;
			Saved.ParseIntoArray(Names, TEXT(","), false);
			for (int32 S = 0; S < FDIKeys::Slots; ++S)
			{
				const FKey Key = Names.IsValidIndex(S) && !Names[S].IsEmpty() ? FKey(FName(*Names[S])) : FKey();
				T[I * FDIKeys::Slots + S] = FDIKeys::Bindable(Key) ? Key : FKey();
			}
			// (A line saved before the controller column keeps the pad's defaults.)
			for (int32 S = 0; S < 2; ++S)
				if (Names.IsValidIndex(FDIKeys::Slots + S)) Pads[I * 2 + S] = PadFromText(Names[FDIKeys::Slots + S]);
		}
	}
	// Tab opens the backpack (the person, 2026-12-03: "Remove the tab menu and replace with the inventory"): keys
	// saved before that had Tab on Your trucks. Moved here each start until the keys are next saved (Version 2).
	int32 Ver = 0;
	if (GConfig) GConfig->GetInt(KeysSection, TEXT("Version"), Ver, GGameUserSettingsIni);
	if (Ver < 2)
	{
		const int32 Tr = (int32)EDIKey::Trucks * FDIKeys::Slots, Bp = (int32)EDIKey::Backpack * FDIKeys::Slots;
		for (int32 S = 0; S < FDIKeys::Slots; ++S)
			if (T[Tr + S] == EKeys::Tab) T[Tr + S] = S == 0 ? FKey(EKeys::F2) : FKey();
		if (T[Bp] != EKeys::Tab && T[Bp + 1] != EKeys::Tab)
		{
			T[Bp + 1] = T[Bp];
			T[Bp] = EKeys::Tab;
		}
	}
}
} // namespace DIKeysDetail

TArray<FKey>& FDIKeys::Table()
{
	static TArray<FKey> T;
	if (T.Num() == 0) LoadKeys(T, PadTable());
	return T;
}

TArray<FDIPadKey>& FDIKeys::PadTable()
{
	static TArray<FDIPadKey> P;
	return P;
}

FKey FDIKeys::Get(EDIKey A, int32 Slot)
{
	return Table()[(int32)A * Slots + FMath::Clamp(Slot, 0, Slots - 1)];
}

void FDIKeys::Set(EDIKey A, int32 Slot, const FKey& Key)
{
	Table()[(int32)A * Slots + FMath::Clamp(Slot, 0, Slots - 1)] = Bindable(Key) ? Key : FKey();
	Save();
}

void FDIKeys::ResetAll()
{
	const FAction* Actions = ActionList();
	TArray<FKey>& T = Table();
	TArray<FDIPadKey>& P = PadTable();
	for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
	{
		for (int32 S = 0; S < Slots; ++S) T[I * Slots + S] = Actions[I].Default[S];
		for (int32 S = 0; S < 2; ++S) P[I * 2 + S] = Actions[I].Pad[S];
	}
	Save();
}

void FDIKeys::Save()
{
	const FAction* Actions = ActionList();
	if (GConfig && !FDISettings::IsMenuTest())   // (the menus' check binds for its run only)
	{
		const TArray<FKey>& T = Table();
		for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
		{
			const FKey Now[Slots] = {T[I * Slots], T[I * Slots + 1]};
			const FDIPadKey PadNow[2] = {PadTable()[I * 2], PadTable()[I * 2 + 1]};
			// Only what differs from the defaults (an empty slot is saved as an empty name).
			if (Now[0] == Actions[I].Default[0] && Now[1] == Actions[I].Default[1] && PadNow[0] == Actions[I].Pad[0] && PadNow[1] == Actions[I].Pad[1])
				GConfig->RemoveKey(KeysSection, Actions[I].Id, GGameUserSettingsIni);
			else
				GConfig->SetString(KeysSection, Actions[I].Id,
					*FString::Printf(TEXT("%s,%s,%s,%s"), Now[0].IsValid() ? *Now[0].ToString() : TEXT(""), Now[1].IsValid() ? *Now[1].ToString() : TEXT(""),
						*PadToText(PadNow[0]), *PadToText(PadNow[1])),
					GGameUserSettingsIni);
		}
		GConfig->SetInt(KeysSection, TEXT("Version"), 2, GGameUserSettingsIni);
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	OnChanged().Broadcast();
}

FSimpleMulticastDelegate& FDIKeys::OnChanged()
{
	static FSimpleMulticastDelegate Changed;
	return Changed;
}

bool FDIKeys::Down(const APlayerController* PC, EDIKey A)
{
	if (!PC) return false;
	for (int32 S = 0; S < Slots; ++S)
	{
		const FKey Key = Get(A, S);
		if (Key.IsValid() && PC->IsInputKeyDown(Key)) return true;
	}
	return false;
}

bool FDIKeys::Just(const APlayerController* PC, EDIKey A)
{
	if (!PC) return false;
	for (int32 S = 0; S < Slots; ++S)
	{
		const FKey Key = Get(A, S);
		if (Key.IsValid() && PC->WasInputKeyJustPressed(Key)) return true;
	}
	return false;
}

FString FDIKeys::KeyName(const FKey& Key)
{
	if (!Key.IsValid()) return FString();
	if (Key == EKeys::LeftMouseButton) return TEXT("Left mouse");
	if (Key == EKeys::RightMouseButton) return TEXT("Right mouse");
	if (Key == EKeys::MiddleMouseButton) return TEXT("Middle mouse");
	if (Key == EKeys::MouseScrollUp) return TEXT("Wheel up");
	if (Key == EKeys::MouseScrollDown) return TEXT("Wheel down");
	// (Unreal names them "Comma" and "Period": the help and the prompts show the marks on the key.)
	if (Key == EKeys::Comma) return TEXT(",");
	if (Key == EKeys::Period) return TEXT(".");
	return Key.GetDisplayName().ToString();
}

FString FDIKeys::Text(EDIKey A)
{
	TArray<FString> Names;
	for (int32 S = 0; S < Slots; ++S)
	{
		const FKey Key = Get(A, S);
		if (Key.IsValid()) Names.Add(KeyName(Key));
	}
	return Names.IsEmpty() ? FString(TEXT("(none)")) : FString::Join(Names, TEXT(" / "));
}

FString FDIKeys::Clash(EDIKey A)
{
	// The plain rule (Sim/Front/FrontRules, tested in SimTest/Front) over the table as it stands.
	std::vector<DeadIronFront::FBinding> All;
	All.reserve((size_t)EDIKey::Count);
	for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
	{
		DeadIronFront::FBinding B;
		B.Id = TCHAR_TO_UTF8(ActionList()[I].Id);
		B.Where = ActionList()[I].Where;
		for (int32 S = 0; S < Slots; ++S)
		{
			const FKey K = Get((EDIKey)I, S);
			B.Keys.push_back(K.IsValid() ? std::string(TCHAR_TO_UTF8(*K.ToString())) : std::string());
		}
		// A pad button is its place's: on foot, or driving (a Both action has one of each).
		for (int32 S = 0; S < PadSlots((EDIKey)I); ++S)
		{
			const FDIPadKey P = GetPad((EDIKey)I, S == 1);
			const bool bDrivingSlot = ActionList()[I].Where == Drive || S == 1;
			if (P.IsValid()) B.Keys.push_back(std::string(bDrivingSlot ? "padD:" : "padF:") + std::string(TCHAR_TO_UTF8(*PadToText(P))));
		}
		All.push_back(MoveTemp(B));
	}
	// Dead Iron's own pair: on foot A both works and opens (its "use" was one button).
	// And the winch's control box shares the triggers with the hoist remote in hand (never both in use).
	// And the left click opens and picks up as it sprays the pressure washer (the gun in hand: it sprays).
	// And the D-pad up: the range in the cab, the view from behind her nearer outside (the person, 30 Nov 2026).
	// And the spray gun's colour buttons on a pad: a truck crane's boom up and down with its controls in hand.
	// And the wheel: the hoist's hook with its remote in hand, a tool's setting otherwise (the person, 2 Dec
	// 2026: "lower and raise the hook on wheelmouse"; the remote carried puts down at a fixed reach).
	static const std::vector<std::string> Allowed = {"Work|Interact", "HoistUp|WinchIn", "HoistDown|WinchOut", "Range|CamCloser", "Spray|WinchIn", "Spray|HoistUp", "Work|Spray", "Interact|Spray",
		"HoistUp|AdjustUp", "HoistDown|AdjustDown", "ColourNext|CraneRaise", "ColourPrev|CraneLower"};
	const std::string Other = DeadIronFront::Clash(All, (size_t)A, Allowed);
	if (Other.empty()) return FString();
	for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
		if (Other == TCHAR_TO_UTF8(ActionList()[I].Id)) return ActionList()[I].Label;
	return FString(UTF8_TO_TCHAR(Other.c_str()));
}

bool FDIKeys::Bindable(const FKey& Key)
{
	return Key.IsValid() && !Key.IsGamepadKey() && !Key.IsTouch() && !Key.IsGesture() && !Key.IsAxis1D() && !Key.IsAxis2D() &&
		   !Key.IsAxis3D() && Key != EKeys::AnyKey && Key != EKeys::Escape && !Key.IsDeprecated();
}

void FDIKeys::MapInto(UInputMappingContext* Mapping, UInputAction* InAction, EDIKey A, TFunctionRef<void(FEnhancedActionKeyMapping&)> Modify)
{
	if (!Mapping || !InAction) return;
	for (int32 S = 0; S < Slots; ++S)
	{
		const FKey Key = Get(A, S);
		if (!Key.IsValid()) continue;
		Modify(Mapping->MapKey(InAction, Key));
	}
}

void FDIKeys::MapInto(UInputMappingContext* Mapping, UInputAction* InAction, EDIKey A)
{
	MapInto(Mapping, InAction, A, [](FEnhancedActionKeyMapping&) {});
}

// ---- The controller ----

namespace DIKeysDetail
{
int32 PadIndex(EDIKey A, bool bDriving)
{
	return (int32)A * 2 + (FDIKeys::Action(A).Where == FDIKeys::Both && bDriving ? 1 : 0);
}

// The buttons LB makes a second set of: every pad button but LB itself (the triggers too are
// pedals in Dead Iron and never combos: they are left out).
bool Comboable(const FKey& K)
{
	return K.IsGamepadKey() && K != EKeys::Gamepad_LeftShoulder && K != EKeys::Gamepad_LeftTrigger && K != EKeys::Gamepad_RightTrigger &&
		   K != EKeys::Gamepad_LeftTriggerAxis && K != EKeys::Gamepad_RightTriggerAxis && !K.IsAxis1D() && !K.IsAxis2D();
}

const FKey& ComboButtons(int32 I)
{
	static const FKey B[] = {EKeys::Gamepad_FaceButton_Bottom, EKeys::Gamepad_FaceButton_Right, EKeys::Gamepad_FaceButton_Left,
		EKeys::Gamepad_FaceButton_Top, EKeys::Gamepad_RightShoulder, EKeys::Gamepad_Special_Left, EKeys::Gamepad_Special_Right,
		EKeys::Gamepad_LeftThumbstick, EKeys::Gamepad_RightThumbstick, EKeys::Gamepad_DPad_Up, EKeys::Gamepad_DPad_Down,
		EKeys::Gamepad_DPad_Left, EKeys::Gamepad_DPad_Right};
	return B[FMath::Clamp(I, 0, (int32)UE_ARRAY_COUNT(B) - 1)];
}
constexpr int32 ComboCount = 13;

// LB's tap, worked out once a frame for each player controller (Dead Iron's Gamepad.update).
struct FPadState
{
	uint64 Frame = 0;
	double Since = 0.0;
	bool bUsed = false, bTapped = false;
};
const FPadState& PadState(const APlayerController* PC)
{
	static TMap<TWeakObjectPtr<const APlayerController>, FPadState> All;
	FPadState& S = All.FindOrAdd(PC);
	if (S.Frame == GFrameCounter) return S;
	S.Frame = GFrameCounter;
	const double Now = FPlatformTime::Seconds();
	const FKey& LB = EKeys::Gamepad_LeftShoulder;
	if (PC->WasInputKeyJustPressed(LB))
	{
		S.Since = Now;
		S.bUsed = false;
	}
	if (PC->IsInputKeyDown(LB))
		for (int32 I = 0; I < ComboCount; ++I)
			if (PC->WasInputKeyJustPressed(ComboButtons(I))) S.bUsed = true;
	S.bTapped = PC->WasInputKeyJustReleased(LB) && !S.bUsed && Now - S.Since <= FDIKeys::LBTap;
	return S;
}

FKey AxisOf(const FKey& K)
{
	if (K == EKeys::Gamepad_RightTrigger) return EKeys::Gamepad_RightTriggerAxis;
	if (K == EKeys::Gamepad_LeftTrigger) return EKeys::Gamepad_LeftTriggerAxis;
	return K;
}
} // namespace DIKeysDetail

FDIPadKey FDIKeys::GetPad(EDIKey A, bool bDriving)
{
	Table();   // (loaded together)
	return PadTable()[PadIndex(A, bDriving)];
}

void FDIKeys::SetPad(EDIKey A, bool bDriving, const FDIPadKey& Pad)
{
	Table();
	FDIPadKey P = Pad;
	if (!PadBindable(P.Key) || P.Key == EKeys::Gamepad_LeftShoulder) P.bLB = false;   // (LB + LB is LB)
	if (!PadBindable(P.Key)) P = FDIPadKey();
	PadTable()[PadIndex(A, bDriving)] = P;
	Save();
}

bool FDIKeys::PadBindable(const FKey& Key)
{
	if (!Key.IsValid() || !Key.IsGamepadKey() || Key.IsAxis2D() || Key.IsDeprecated()) return false;
	// The sticks' directions and axes are walking, looking and steering, not buttons.
	if (Key.IsAxis1D()) return Key == EKeys::Gamepad_LeftTriggerAxis || Key == EKeys::Gamepad_RightTriggerAxis;
	static const FKey Sticks[] = {EKeys::Gamepad_LeftStick_Up, EKeys::Gamepad_LeftStick_Down, EKeys::Gamepad_LeftStick_Left, EKeys::Gamepad_LeftStick_Right,
		EKeys::Gamepad_RightStick_Up, EKeys::Gamepad_RightStick_Down, EKeys::Gamepad_RightStick_Left, EKeys::Gamepad_RightStick_Right};
	for (const FKey& S : Sticks)
		if (Key == S) return false;
	return true;
}

FString FDIKeys::PadName(const FDIPadKey& Pad)
{
	if (!Pad.IsValid()) return FString();
	const FKey K = AxisOf(Pad.Key) == EKeys::Gamepad_RightTriggerAxis ? EKeys::Gamepad_RightTrigger
				 : AxisOf(Pad.Key) == EKeys::Gamepad_LeftTriggerAxis ? EKeys::Gamepad_LeftTrigger : Pad.Key;
	struct FName2 { const FKey* Key; const TCHAR* Name; };
	static const FName2 Names[] = {{&EKeys::Gamepad_FaceButton_Bottom, TEXT("A")}, {&EKeys::Gamepad_FaceButton_Right, TEXT("B")},
		{&EKeys::Gamepad_FaceButton_Left, TEXT("X")}, {&EKeys::Gamepad_FaceButton_Top, TEXT("Y")}, {&EKeys::Gamepad_LeftShoulder, TEXT("LB")},
		{&EKeys::Gamepad_RightShoulder, TEXT("RB")}, {&EKeys::Gamepad_LeftTrigger, TEXT("LT")}, {&EKeys::Gamepad_RightTrigger, TEXT("RT")},
		{&EKeys::Gamepad_Special_Left, TEXT("View")}, {&EKeys::Gamepad_Special_Right, TEXT("Menu")}, {&EKeys::Gamepad_LeftThumbstick, TEXT("Left stick click")},
		{&EKeys::Gamepad_RightThumbstick, TEXT("Right stick click")}, {&EKeys::Gamepad_DPad_Up, TEXT("D-pad up")}, {&EKeys::Gamepad_DPad_Down, TEXT("D-pad down")},
		{&EKeys::Gamepad_DPad_Left, TEXT("D-pad left")}, {&EKeys::Gamepad_DPad_Right, TEXT("D-pad right")}};
	FString Name = K.GetDisplayName().ToString();
	for (const FName2& N : Names)
		if (*N.Key == K) Name = N.Name;
	return Pad.bLB ? TEXT("LB + ") + Name : Name;
}

FString FDIKeys::PadText(EDIKey A, bool bDriving)
{
	return PadName(GetPad(A, bDriving));
}

bool FDIKeys::PadModifier(const APlayerController* PC)
{
	return PC && PC->IsInputKeyDown(EKeys::Gamepad_LeftShoulder);
}

bool FDIKeys::PadDown(const APlayerController* PC, EDIKey A, bool bDriving)
{
	const FDIPadKey P = GetPad(A, bDriving);
	if (!PC || !P.IsValid()) return false;
	const bool bMod = PadModifier(PC);
	if (P.Key == EKeys::Gamepad_LeftShoulder) return false;   // (LB alone is a tap: PadJust)
	if (P.bLB) return bMod && PC->IsInputKeyDown(P.Key);
	if (bMod && Comboable(P.Key)) return false;   // a combo is never also its plain button
	if (P.Key == EKeys::Gamepad_LeftTrigger || P.Key == EKeys::Gamepad_RightTrigger || P.Key.IsAxis1D())
		return PC->GetInputAnalogKeyState(AxisOf(P.Key)) > 0.06f;   // (Dead Iron's triggerDead)
	return PC->IsInputKeyDown(P.Key);
}

bool FDIKeys::PadJust(const APlayerController* PC, EDIKey A, bool bDriving)
{
	const FDIPadKey P = GetPad(A, bDriving);
	if (!PC || !P.IsValid()) return false;
	if (P.Key == EKeys::Gamepad_LeftShoulder) return PadState(PC).bTapped;
	PadState(PC);
	const bool bMod = PadModifier(PC);
	if (P.bLB) return bMod && PC->WasInputKeyJustPressed(P.Key);
	if (bMod && Comboable(P.Key)) return false;
	return PC->WasInputKeyJustPressed(P.Key.IsAxis1D() ? (P.Key == EKeys::Gamepad_LeftTriggerAxis ? EKeys::Gamepad_LeftTrigger : EKeys::Gamepad_RightTrigger) : P.Key);
}

float FDIKeys::PadValue(const APlayerController* PC, EDIKey A, bool bDriving)
{
	const FDIPadKey P = GetPad(A, bDriving);
	if (!PC || !P.IsValid()) return 0.f;
	const FKey Axis = AxisOf(P.Key);
	if (Axis.IsAxis1D() && !P.bLB) return FMath::Clamp(PC->GetInputAnalogKeyState(Axis), 0.f, 1.f);
	return PadDown(PC, A, bDriving) ? 1.f : 0.f;
}

FKey FDIKeys::PadAxisKey(const FDIPadKey& Pad)
{
	return AxisOf(Pad.Key);
}
