#include "Game/DIKeys.h"

#include "Front/FrontRules.h"
#include "Game/DISettings.h"
#include "EnhancedActionKeyMapping.h"
#include "InputMappingContext.h"
#include "GameFramework/PlayerController.h"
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

// In EDIKey's order. The defaults are the keys each system read before rebinding came in.
// (Made the first time it's asked for, not at start-up: Unreal's EKeys must exist first.)
const FDIKeys::FAction* ActionList()
{
	static const FDIKeys::FAction List[] = {
	{TEXT("WalkForward"), TEXT("Walk forward"), F, Walk, {EKeys::W, FKey()}},
	{TEXT("WalkBack"), TEXT("Walk back"), F, Walk, {EKeys::S, FKey()}},
	{TEXT("WalkLeft"), TEXT("Walk left"), F, Walk, {EKeys::A, FKey()}},
	{TEXT("WalkRight"), TEXT("Walk right"), F, Walk, {EKeys::D, FKey()}},
	{TEXT("Run"), TEXT("Run (hold)"), F, Walk, {EKeys::LeftShift, FKey()}},
	{TEXT("Crouch"), TEXT("Crouch"), F, Walk, {EKeys::LeftControl, EKeys::C}},
	{TEXT("Jump"), TEXT("Jump"), F, Walk, {EKeys::SpaceBar, FKey()}},
	{TEXT("Board"), TEXT("Get in the driving seat (at a door)"), F, Walk, {EKeys::F, FKey()}},
	{TEXT("Work"), TEXT("Work / use what's in your hands (hold)"), F, Hands, {EKeys::LeftMouseButton, FKey()}},
	{TEXT("AltWork"), TEXT("Second work button (hold)"), F, Hands, {EKeys::RightMouseButton, FKey()}},
	{TEXT("Interact"), TEXT("Open or close, undo a cap, pick up a part"), F, Hands, {EKeys::E, FKey()}},
	{TEXT("Drop"), TEXT("Drop what you're carrying"), F, Hands, {EKeys::G, FKey()}},
	{TEXT("Pack"), TEXT("Put what you're carrying in the backpack"), F, Hands, {EKeys::Q, FKey()}},
	{TEXT("Backpack"), TEXT("Backpack open / closed"), F, Hands, {EKeys::Tab, FKey()}},
	{TEXT("Hot1"), TEXT("Hot bar 1"), F, HotBar, {EKeys::One, FKey()}},
	{TEXT("Hot2"), TEXT("Hot bar 2"), F, HotBar, {EKeys::Two, FKey()}},
	{TEXT("Hot3"), TEXT("Hot bar 3"), F, HotBar, {EKeys::Three, FKey()}},
	{TEXT("Hot4"), TEXT("Hot bar 4"), F, HotBar, {EKeys::Four, FKey()}},
	{TEXT("Hot5"), TEXT("Hot bar 5"), F, HotBar, {EKeys::Five, FKey()}},
	{TEXT("Hot6"), TEXT("Hot bar 6"), F, HotBar, {EKeys::Six, FKey()}},
	{TEXT("Hot7"), TEXT("Hot bar 7"), F, HotBar, {EKeys::Seven, FKey()}},
	{TEXT("Hot8"), TEXT("Hot bar 8"), F, HotBar, {EKeys::Eight, FKey()}},
	{TEXT("Hot9"), TEXT("Hot bar 9"), F, HotBar, {EKeys::Nine, FKey()}},
	{TEXT("Hot10"), TEXT("Hot bar 10"), F, HotBar, {EKeys::Zero, FKey()}},
	{TEXT("AdjustUp"), TEXT("Tool setting up (the jack's handle, the strap's length...)"), F, Hands, {EKeys::MouseScrollUp, FKey()}},
	{TEXT("AdjustDown"), TEXT("Tool setting down"), F, Hands, {EKeys::MouseScrollDown, FKey()}},
	{TEXT("WinchIn"), TEXT("Winch in (hold, at the control box)"), F, Workshop, {EKeys::U, FKey()}},
	{TEXT("WinchOut"), TEXT("Winch out (hold, at the control box)"), F, Workshop, {EKeys::Y, FKey()}},
	{TEXT("Hook"), TEXT("Take, hook on or hand over the winch hook"), F, Workshop, {EKeys::H, FKey()}},
	{TEXT("ColourPrev"), TEXT("Spray gun: previous colour"), F, Workshop, {EKeys::Z, FKey()}},
	{TEXT("ColourNext"), TEXT("Spray gun: next colour"), F, Workshop, {EKeys::X, FKey()}},
	{TEXT("Finish"), TEXT("Spray gun: next finish"), F, Workshop, {EKeys::B, FKey()}},
	{TEXT("Coat"), TEXT("Spray gun: next coat (primer, colour, lacquer)"), F, Workshop, {EKeys::N, FKey()}},
	{TEXT("Throttle"), TEXT("Accelerator"), D, Driving, {EKeys::W, EKeys::Up}},
	{TEXT("Brake"), TEXT("Brake"), D, Driving, {EKeys::S, EKeys::Down}},
	{TEXT("SteerLeft"), TEXT("Steer left"), D, Driving, {EKeys::A, EKeys::Left}},
	{TEXT("SteerRight"), TEXT("Steer right"), D, Driving, {EKeys::D, EKeys::Right}},
	{TEXT("Handbrake"), TEXT("Handbrake on / off"), D, Driving, {EKeys::SpaceBar, FKey()}},
	{TEXT("GearUp"), TEXT("Gear up"), D, Driving, {EKeys::LeftShift, FKey()}},
	{TEXT("GearDown"), TEXT("Gear down"), D, Driving, {EKeys::C, FKey()}},
	{TEXT("Range"), TEXT("High / low range"), D, Driving, {EKeys::R, FKey()}},
	{TEXT("FourWD"), TEXT("Four-wheel drive in / out"), D, Driving, {EKeys::T, FKey()}},
	{TEXT("DiffLock"), TEXT("Diff lock in / out"), D, Driving, {EKeys::K, FKey()}},
	{TEXT("Master"), TEXT("Battery master switch"), D, Cab, {EKeys::I, FKey()}},
	{TEXT("Starter"), TEXT("Starter (hold)"), D, Cab, {EKeys::E, FKey()}},
	{TEXT("Stop"), TEXT("Engine stop"), D, Cab, {EKeys::O, FKey()}},
	{TEXT("HandThrottleUp"), TEXT("Hand throttle up"), D, Cab, {EKeys::RightBracket, FKey()}},
	{TEXT("HandThrottleDown"), TEXT("Hand throttle down"), D, Cab, {EKeys::LeftBracket, FKey()}},
	{TEXT("View"), TEXT("Camera: in the cab / outside"), D, Cab, {EKeys::V, FKey()}},
	{TEXT("Leave"), TEXT("Get out"), D, Cab, {EKeys::F, FKey()}},
	{TEXT("Help"), TEXT("Help (the in-game manual)"), FD, Anywhere, {EKeys::F1, FKey()}},
	{TEXT("RightTruck"), TEXT("Stand a truck on her side or roof back on her wheels"), FD, Anywhere, {EKeys::L, FKey()}},
	};
	static_assert(UE_ARRAY_COUNT(List) == (int32)EDIKey::Count, "one action per EDIKey");
	return List;
}
} // namespace DIKeysDetail

using namespace DIKeysDetail;

const FDIKeys::FAction& FDIKeys::Action(EDIKey A)
{
	return ActionList()[FMath::Clamp((int32)A, 0, (int32)EDIKey::Count - 1)];
}

TArray<FKey>& FDIKeys::Table()
{
	const FAction* Actions = ActionList();
	static TArray<FKey> T;
	if (T.Num() == 0)
	{
		T.SetNum((int32)EDIKey::Count * Slots);
		for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
		{
			for (int32 S = 0; S < Slots; ++S) T[I * Slots + S] = Actions[I].Default[S];
			FString Saved;
			if (GConfig && GConfig->GetString(KeysSection, Actions[I].Id, Saved, GGameUserSettingsIni))
			{
				TArray<FString> Names;
				Saved.ParseIntoArray(Names, TEXT(","), false);
				for (int32 S = 0; S < Slots; ++S)
				{
					const FKey Key = Names.IsValidIndex(S) && !Names[S].IsEmpty() ? FKey(FName(*Names[S])) : FKey();
					T[I * Slots + S] = Bindable(Key) ? Key : FKey();
				}
			}
		}
	}
	return T;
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
	for (int32 I = 0; I < (int32)EDIKey::Count; ++I)
		for (int32 S = 0; S < Slots; ++S) T[I * Slots + S] = Actions[I].Default[S];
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
			// Only what differs from the defaults (an empty slot is saved as an empty name).
			if (Now[0] == Actions[I].Default[0] && Now[1] == Actions[I].Default[1])
				GConfig->RemoveKey(KeysSection, Actions[I].Id, GGameUserSettingsIni);
			else
				GConfig->SetString(KeysSection, Actions[I].Id,
					*FString::Printf(TEXT("%s,%s"), Now[0].IsValid() ? *Now[0].ToString() : TEXT(""), Now[1].IsValid() ? *Now[1].ToString() : TEXT("")),
					GGameUserSettingsIni);
		}
		GConfig->Flush(false, GGameUserSettingsIni);
	}
	OnChanged().Broadcast();
}

FSimpleMulticastDelegate& FDIKeys::OnChanged()
{
	static FSimpleMulticastDelegate D;
	return D;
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
		All.push_back(MoveTemp(B));
	}
	const std::string Other = DeadIronFront::Clash(All, (size_t)A);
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
