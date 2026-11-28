#include "Pad/DIPlayStationPad.h"

#include "DeadIron.h"
#include "Sim/Pad/PlayStationPad.h"
#include "Framework/Application/SlateApplication.h"
#include "GenericPlatform/GenericApplication.h"
#include "GenericPlatform/GenericApplicationMessageHandler.h"
#include "GenericPlatform/GenericPlatformInputDeviceMapper.h"
#include "IInputDevice.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsApplication.h"
#endif
#include "HAL/PlatformTime.h"

#if PLATFORM_WINDOWS
#include "Windows/AllowWindowsPlatformTypes.h"
#include <setupapi.h>
#include <hidsdi.h>
#include "Windows/HideWindowsPlatformTypes.h"
#endif

using namespace DeadIronPad;

namespace DIPlayStationPadDetail
{
FDIPlayStationPad::FStatus GStatus;
bool GRegistered = false;

#if PLATFORM_WINDOWS
class FReader : public IInputDevice
{
public:
	explicit FReader(const TSharedRef<FGenericApplicationMessageHandler>& InHandler) : Handler(InHandler)
	{
		FMemory::Memzero(Overlap);
		Overlap.hEvent = CreateEventW(nullptr, 1, 0, nullptr);   // (TRUE / FALSE are hidden again after HideWindowsPlatformTypes)
	}
	virtual ~FReader() override
	{
		Close();
		if (Overlap.hEvent) CloseHandle(Overlap.hEvent);
	}

	virtual void Tick(float DeltaTime) override {}

	virtual void SendControllerEvents() override
	{
		if (Device == INVALID_HANDLE_VALUE)
		{
			const double Now = FPlatformTime::Seconds();
			if (Now < NextLook) return;
			NextLook = Now + 2.0;
			if (!Open()) return;
		}
		// Every report that has come in since the last frame; the newest wins.
		bool bGot = false;
		for (int32 N = 0; N < 64 && Device != INVALID_HANDLE_VALUE; ++N)
		{
			if (!bReading && !StartRead()) break;
			DWORD Len = 0;
			if (!GetOverlappedResult(Device, &Overlap, &Len, 0))
			{
				if (GetLastError() == ERROR_IO_INCOMPLETE) break;
				UE_LOG(LogDeadIron, Log, TEXT("pad: the %s went away"), *GStatus.Name);
				Close();
				break;
			}
			bReading = false;
			FPadState S;
			if (ReadSonyReport(Pad, Buffer.GetData(), Len, S))
			{
				Latest = S;
				bGot = true;
				++GStatus.Reports;
			}
		}
		if (Device == INVALID_HANDLE_VALUE)
		{
			Latest = FPadState();   // let go of everything it held
			bGot = true;
		}
		if (bGot || Latest.LX != 0.f || Latest.LY != 0.f || Latest.RX != 0.f || Latest.RY != 0.f) Send(Latest);
	}

	virtual void SetMessageHandler(const TSharedRef<FGenericApplicationMessageHandler>& InHandler) override { Handler = InHandler; }
	virtual bool Exec(UWorld*, const TCHAR*, FOutputDevice&) override { return false; }
	virtual void SetChannelValue(int32, FForceFeedbackChannelType, float) override {}
	virtual void SetChannelValues(int32, const FForceFeedbackValues&) override {}
	virtual bool IsGamepadAttached() const override { return Device != INVALID_HANDLE_VALUE; }

private:
	TSharedRef<FGenericApplicationMessageHandler> Handler;
	HANDLE Device = INVALID_HANDLE_VALUE;
	ESonyPad Pad = ESonyPad::None;
	OVERLAPPED Overlap;
	TArray<uint8> Buffer;
	bool bReading = false;
	double NextLook = 0.0;
	FPadState Latest, Sent;
	bool bSentAny = false;

	bool Open()
	{
		GUID Hid;
		HidD_GetHidGuid(&Hid);
		HDEVINFO Set = SetupDiGetClassDevsW(&Hid, nullptr, nullptr, DIGCF_PRESENT | DIGCF_DEVICEINTERFACE);
		if (Set == INVALID_HANDLE_VALUE) return false;
		bool bOpen = false;
		SP_DEVICE_INTERFACE_DATA If;
		If.cbSize = sizeof(If);
		for (DWORD I = 0; !bOpen && SetupDiEnumDeviceInterfaces(Set, nullptr, &Hid, I, &If); ++I)
		{
			DWORD Need = 0;
			SetupDiGetDeviceInterfaceDetailW(Set, &If, nullptr, 0, &Need, nullptr);
			if (Need == 0) continue;
			TArray<uint8> Mem;
			Mem.SetNumZeroed(Need);
			SP_DEVICE_INTERFACE_DETAIL_DATA_W* Detail = reinterpret_cast<SP_DEVICE_INTERFACE_DETAIL_DATA_W*>(Mem.GetData());
			Detail->cbSize = sizeof(SP_DEVICE_INTERFACE_DETAIL_DATA_W);
			if (!SetupDiGetDeviceInterfaceDetailW(Set, &If, Detail, Need, nullptr, nullptr)) continue;
			// Shared, so Steam or another program can have it open too. Read-only if writing is refused.
			HANDLE H = CreateFileW(Detail->DevicePath, GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
			if (H == INVALID_HANDLE_VALUE)
				H = CreateFileW(Detail->DevicePath, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, FILE_FLAG_OVERLAPPED, nullptr);
			if (H == INVALID_HANDLE_VALUE) continue;
			HIDD_ATTRIBUTES At;
			At.Size = sizeof(At);
			const ESonyPad Kind = HidD_GetAttributes(H, &At) ? SonyPadOf(At.VendorID, At.ProductID) : ESonyPad::None;
			if (Kind == ESonyPad::None)
			{
				CloseHandle(H);
				continue;
			}
			// How long its input reports are (64 on USB, 78 over Bluetooth).
			int32 ReportLen = 128;
			PHIDP_PREPARSED_DATA Pre = nullptr;
			if (HidD_GetPreparsedData(H, &Pre))
			{
				HIDP_CAPS Caps;
				if (HidP_GetCaps(Pre, &Caps) == HIDP_STATUS_SUCCESS && Caps.InputReportByteLength > 0) ReportLen = Caps.InputReportByteLength;
				HidD_FreePreparsedData(Pre);
			}
			// Over Bluetooth a pad sends a short report until its calibration is asked for; then the full one.
			{
				uint8 Feature[64] = {};
				Feature[0] = Kind == ESonyPad::DualShock4 ? 0x02 : 0x05;
				HidD_GetFeature(H, Feature, Kind == ESonyPad::DualShock4 ? 37 : 41);
			}
			Device = H;
			Pad = Kind;
			Buffer.SetNumZeroed(FMath::Max(ReportLen, 64));
			bReading = false;
			GStatus.Name = UTF8_TO_TCHAR(SonyPadName(Kind));
			GStatus.Link = ReportLen > 64 ? TEXT("Bluetooth") : TEXT("USB");
			GStatus.Reports = 0;
			UE_LOG(LogDeadIron, Display, TEXT("pad: %s on %s (%04X:%04X), read as an Xbox pad"), *GStatus.Name, *GStatus.Link, At.VendorID, At.ProductID);
			bOpen = true;
		}
		SetupDiDestroyDeviceInfoList(Set);
		return bOpen;
	}

	bool StartRead()
	{
		ResetEvent(Overlap.hEvent);
		if (ReadFile(Device, Buffer.GetData(), Buffer.Num(), nullptr, &Overlap) || GetLastError() == ERROR_IO_PENDING)
		{
			bReading = true;
			return true;
		}
		UE_LOG(LogDeadIron, Log, TEXT("pad: the %s can't be read (%u)"), *GStatus.Name, GetLastError());
		Close();
		return false;
	}

	void Close()
	{
		if (Device == INVALID_HANDLE_VALUE) return;
		CancelIo(Device);
		CloseHandle(Device);
		Device = INVALID_HANDLE_VALUE;
		bReading = false;
		GStatus.Name.Reset();
		GStatus.Link.Reset();
	}

	void Send(const FPadState& S)
	{
		FPlatformUserId User = IPlatformInputDeviceMapper::Get().GetPrimaryPlatformUser();
		FInputDeviceId Id = IPlatformInputDeviceMapper::Get().GetDefaultInputDevice();
		IPlatformInputDeviceMapper::Get().RemapControllerIdToPlatformUserAndDevice(0, User, Id);
		auto Analog = [&](const FName& Key, float Now, float Was) {
			if (Now != Was || Now != 0.f || !bSentAny)
			{
				Handler->OnControllerAnalog(Key, User, Id, Now);
				++GStatus.Events;
			}
		};
		Analog(FGamepadKeyNames::LeftAnalogX, S.LX, Sent.LX);
		Analog(FGamepadKeyNames::LeftAnalogY, S.LY, Sent.LY);
		Analog(FGamepadKeyNames::RightAnalogX, S.RX, Sent.RX);
		Analog(FGamepadKeyNames::RightAnalogY, S.RY, Sent.RY);
		Analog(FGamepadKeyNames::LeftTriggerAnalog, S.LT, Sent.LT);
		Analog(FGamepadKeyNames::RightTriggerAnalog, S.RT, Sent.RT);
		auto Button = [&](const FName& Key, bool bNow, bool bWas) {
			if (bNow == bWas) return;
			if (bNow) Handler->OnControllerButtonPressed(Key, User, Id, false);
			else Handler->OnControllerButtonReleased(Key, User, Id, false);
			++GStatus.Events;
		};
		auto Bit = [&](uint32 B, const FName& Key) { Button(Key, (S.Buttons & B) != 0, (Sent.Buttons & B) != 0); };
		Bit(BitA, FGamepadKeyNames::FaceButtonBottom);
		Bit(BitB, FGamepadKeyNames::FaceButtonRight);
		Bit(BitX, FGamepadKeyNames::FaceButtonLeft);
		Bit(BitY, FGamepadKeyNames::FaceButtonTop);
		Bit(BitLB, FGamepadKeyNames::LeftShoulder);
		Bit(BitRB, FGamepadKeyNames::RightShoulder);
		Bit(BitView, FGamepadKeyNames::SpecialLeft);
		Bit(BitMenu, FGamepadKeyNames::SpecialRight);
		Bit(BitLS, FGamepadKeyNames::LeftThumb);
		Bit(BitRS, FGamepadKeyNames::RightThumb);
		Bit(BitUp, FGamepadKeyNames::DPadUp);
		Bit(BitDown, FGamepadKeyNames::DPadDown);
		Bit(BitLeft, FGamepadKeyNames::DPadLeft);
		Bit(BitRight, FGamepadKeyNames::DPadRight);
		// As XInput does: the triggers as buttons past a light press, the sticks as directions past their dead zone.
		constexpr float Trig = 30.f / 255.f, Stick = 7849.f / 32767.f;
		Button(FGamepadKeyNames::LeftTriggerThreshold, S.LT > Trig, Sent.LT > Trig);
		Button(FGamepadKeyNames::RightTriggerThreshold, S.RT > Trig, Sent.RT > Trig);
		Button(FGamepadKeyNames::LeftStickUp, S.LY > Stick, Sent.LY > Stick);
		Button(FGamepadKeyNames::LeftStickDown, S.LY < -Stick, Sent.LY < -Stick);
		Button(FGamepadKeyNames::LeftStickLeft, S.LX < -Stick, Sent.LX < -Stick);
		Button(FGamepadKeyNames::LeftStickRight, S.LX > Stick, Sent.LX > Stick);
		Button(FGamepadKeyNames::RightStickUp, S.RY > Stick, Sent.RY > Stick);
		Button(FGamepadKeyNames::RightStickDown, S.RY < -Stick, Sent.RY < -Stick);
		Button(FGamepadKeyNames::RightStickLeft, S.RX < -Stick, Sent.RX < -Stick);
		Button(FGamepadKeyNames::RightStickRight, S.RX > Stick, Sent.RX > Stick);
		Sent = S;
		bSentAny = true;
	}
};
#endif
} // namespace DIPlayStationPadDetail

void FDIPlayStationPad::Register()
{
	using namespace DIPlayStationPadDetail;
#if PLATFORM_WINDOWS
	if (GRegistered || !FSlateApplication::IsInitialized()) return;
	TSharedPtr<GenericApplication> App = FSlateApplication::Get().GetPlatformApplication();
	if (!App.IsValid()) return;
	GRegistered = true;
	// (AddExternalInputDevice is FWindowsApplication's, not GenericApplication's, in UE 5.8.)
	static_cast<FWindowsApplication*>(App.Get())->AddExternalInputDevice(MakeShared<FReader>(App->GetMessageHandler()));
	UE_LOG(LogDeadIron, Log, TEXT("pad: looking for a PlayStation pad (DualSense, DualShock 4) alongside Xbox pads"));
#endif
}

FDIPlayStationPad::FStatus FDIPlayStationPad::Status()
{
	return DIPlayStationPadDetail::GStatus;
}
