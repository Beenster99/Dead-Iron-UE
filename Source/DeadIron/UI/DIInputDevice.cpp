#include "UI/DIInputDevice.h"

#include "Pad/DIPlayStationPad.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformTime.h"
#include "Input/Events.h"

namespace DIInputDeviceDetail
{
bool GPad = false;
TOptional<DeadIronPrompts::EDevice> GTest;

// Sees every input before the game does, and lets it all through.
class FWatcher : public IInputProcessor
{
public:
	virtual void Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor) override {}
	virtual bool HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent) override
	{
		FDIInputDevice::Used(InKeyEvent.GetKey().IsGamepadKey());
		return false;
	}
	virtual bool HandleAnalogInputEvent(FSlateApplication& SlateApp, const FAnalogInputEvent& InAnalogInputEvent) override
	{
		// (A stick resting off its middle or a trigger barely touched isn't the player.)
		if (InAnalogInputEvent.GetKey().IsGamepadKey() && FMath::Abs(InAnalogInputEvent.GetAnalogValue()) > 0.35f) FDIInputDevice::Used(true);
		return false;
	}
	virtual bool HandleMouseMoveEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		// The mouse moved by a hand, not a nudge of the desk: a few pixels within a quarter second.
		const FVector2D D = MouseEvent.GetCursorDelta();
		const double Now = FPlatformTime::Seconds();
		if (Now - MovedSince > 0.25)
		{
			MovedSince = Now;
			Moved = 0.f;
		}
		Moved += FMath::Abs(D.X) + FMath::Abs(D.Y);
		if (Moved > 8.f) FDIInputDevice::Used(false);
		return false;
	}
	virtual bool HandleMouseButtonDownEvent(FSlateApplication& SlateApp, const FPointerEvent& MouseEvent) override
	{
		FDIInputDevice::Used(false);
		return false;
	}
	virtual bool HandleMouseWheelOrGestureEvent(FSlateApplication& SlateApp, const FPointerEvent& InWheelEvent, const FPointerEvent* InGestureEvent) override
	{
		FDIInputDevice::Used(false);
		return false;
	}
	virtual const TCHAR* GetDebugName() const override { return TEXT("DIInputDevice"); }

private:
	double MovedSince = 0.0;
	float Moved = 0.f;
};
} // namespace DIInputDeviceDetail

using namespace DIInputDeviceDetail;

void FDIInputDevice::Register()
{
	static bool bDone = false;
	if (bDone || !FSlateApplication::IsInitialized()) return;
	bDone = true;
	FSlateApplication::Get().RegisterInputPreProcessor(MakeShared<FWatcher>());
}

void FDIInputDevice::Used(bool bPad) { GPad = bPad; }

DeadIronPrompts::EDevice FDIInputDevice::PadKind()
{
	return FDIPlayStationPad::Status().Name.IsEmpty() ? DeadIronPrompts::EDevice::Xbox : DeadIronPrompts::EDevice::PlayStation;
}

DeadIronPrompts::EDevice FDIInputDevice::Current()
{
	if (GTest.IsSet()) return GTest.GetValue();
	return GPad ? PadKind() : DeadIronPrompts::EDevice::Keyboard;
}

void FDIInputDevice::SetForTest(TOptional<DeadIronPrompts::EDevice> Device) { GTest = Device; }
