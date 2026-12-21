#include "UI/DIHUD.h"
#include "Compass/DIHandCompass.h"
#include "Race/DIRaceSubsystem.h"
#include "Wreck/DIBeacon.h"

#include "UI/DIPrompts.h"

#include "Bike/DIBike.h"

#include "Game/DIKeys.h"
#include "Game/DIPlayerController.h"
#include "Kit/DIKitComponent.h"
#include "Ping/DIPing.h"
#include "Vehicle/DITruckLamps.h"
#include "Look/DILookDescriber.h"
#include "Workshop/DIWorkshopHands.h"
#include "MapBaker/DIMapTransfer.h"
#include "Net/DISession.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "UI/Front/DIStyle.h"
#include "Camera/PlayerCameraManager.h"
#include "Engine/World.h"
#include "GameFramework/Character.h"
#include "HAL/PlatformTime.h"
#include "Misc/App.h"

void ADIHUD::DrawHUD()
{
	Super::DrawHUD();
	if (!Canvas) return;
	const ADIPlayerController* PC = Cast<ADIPlayerController>(GetOwningPlayerController());
	if (PC && PC->IsTitleUp())
	{
		FDIPrompts::Draw(nullptr);   // (forgotten under the title)
		return;
	}

	// Frame time, smoothed, and the worst frame of the last two seconds.
	const double Ms = FApp::GetDeltaTime() * 1000.0;
	SmoothedMs += (Ms - SmoothedMs) * 0.05;
	const double Now = FPlatformTime::Seconds();
	Worst = FMath::Max(Worst, Ms);
	if (Now >= WorstResetAt)
	{
		ShownWorst = Worst;
		Worst = 0.0;
		WorstResetAt = Now + 2.0;
	}
	const double Fps = SmoothedMs > 0.0 ? 1000.0 / SmoothedMs : 0.0;
	UFont* Small = FDIStyle::Font(EDIFace::Label);   // (the period type, UI/Front/DIStyle)
	const FLinearColor FpsColour = Fps >= 60.0 ? FLinearColor(0.4f, 1.f, 0.4f) : FLinearColor(1.f, 0.65f, 0.2f);
	DrawText(FString::Printf(TEXT("%.0f fps  (worst %.1f ms)"), Fps, ShownWorst), FpsColour, 12.f, 10.f, Small, 1.f);

	// The dot. (A part held up to work on with a gun out: a ring where the jet goes, which the mouse moves
	// over the part, the view staying on it: Workshop/DIWorkshopHands' work cursor.)
	float Cx = Canvas->ClipX * 0.5f, Cy = Canvas->ClipY * 0.5f;
	const UDIWorkshopHands* AimHands = PC && PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<UDIWorkshopHands>() : nullptr;
	FVector CursorAt;
	if (AimHands && AimHands->CursorPoint(CursorAt))
	{
		const FVector S = Project(CursorAt);
		if (S.Z > 0.f)
		{
			Cx = FMath::Clamp(float(S.X), 0.f, Canvas->ClipX);
			Cy = FMath::Clamp(float(S.Y), 0.f, Canvas->ClipY);
		}
		// (Round the spot the jet takes off where it meets the work, the ring that size on screen: 0.13.0, the
		// person, "the aiming circle reticle does not match where the blaster hits the metal".)
		float R = FMath::Max(7.f, Canvas->ClipY * 0.009f);
		FVector SpotAt;
		float SpotCm = 0.f;
		if (AimHands->CursorSpot(SpotAt, SpotCm) && PC->PlayerCameraManager)
		{
			const FVector Side = FRotationMatrix(PC->PlayerCameraManager->GetCameraRotation()).GetUnitAxis(EAxis::Y);
			const FVector A = Project(SpotAt), B = Project(SpotAt + Side * SpotCm);
			if (A.Z > 0.f && B.Z > 0.f) R = FMath::Clamp(float(FVector2D(B.X - A.X, B.Y - A.Y).Size()), 7.f, Canvas->ClipY * 0.25f);
		}
		const FLinearColor Ring(1.f, 1.f, 1.f, 0.8f);
		for (int32 I = 0; I < 48; ++I)
		{
			const float A0 = I * UE_TWO_PI / 48.f, A1 = (I + 1) * UE_TWO_PI / 48.f;
			DrawLine(Cx + R * FMath::Cos(A0), Cy + R * FMath::Sin(A0), Cx + R * FMath::Cos(A1), Cy + R * FMath::Sin(A1), Ring, 1.5f);
		}
		DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.9f), Cx - 1.f, Cy - 1.f, 2.f, 2.f);
	}
	else DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.7f), Cx - 2.f, Cy - 2.f, 4.f, 4.f);

	// Pings (Ping/DIPing.h): everyone's marks, and the compass in hand (Docs/Compass.md), not over a menu.
	if (PC && !PC->IsMenuUp())
	{
		ADIPing::DrawAll(Canvas, PC, Small);
		UDITruckLamps::DrawBeacons(Canvas, PC, Small);   // (trucks whose amber beacons turn, from far off)
		const UDIKitComponent* Kit = UDIKitComponent::Of(PC->GetPawn());
		if (Kit && Kit->InHand() == FName(TEXT("compass"))) DrawCompass(PC, Small);
		// [Bikes M6] Beacons and route notes; the wrecks' bearings beside a compass in hand or held up.
		const UDIHandCompass* HC = PC->GetPawn() ? PC->GetPawn()->FindComponentByClass<UDIHandCompass>() : nullptr;
		ADIBeacon::DrawAll(Canvas, PC, Small, (Kit && Kit->InHand() == FName(TEXT("compass"))) || (HC && HC->IsShown()));
		if (const ADIBike* Bike = Cast<ADIBike>(PC->GetPawn())) DrawBike(Bike, Small);
		// [Bikes M7] The race: countdown, clock, next point, the ghost, results.
		UDIRaceSubsystem::DrawRace(Canvas, PC, Small, FDIStyle::Font(EDIFace::Stencil));
	}

	// Every hint and prompt, in one band just above the hot bar (UI/DIPrompts.h); not over a menu. Its keys
	// are the seat's while the player drives (a pawn that isn't the walker is a truck).
	FDIPrompts::SetDriving(PC && PC->GetPawn() && !PC->GetPawn()->IsA(ACharacter::StaticClass()));
	// Anything in hand (a tool, a thing carried): the box then shows only what it does (Sim/Prompts/PromptPick).
	{
		const APawn* Me = PC ? PC->GetPawn() : nullptr;
		const UDIKitComponent* Kit = UDIKitComponent::Of(Me);
		const UDIWorkshopHands* Hands = Me ? Me->FindComponentByClass<UDIWorkshopHands>() : nullptr;
		FDIPrompts::SetHolding((Kit && !Kit->HandsEmpty()) || (Hands && Hands->Carrying()));
	}
	if (PC && PC->IsMenuUp()) FDIPrompts::Draw(nullptr);
	else
	{
		// What is looked at, named at the pointer (Look/DILookDescriber; the person, 1 Dec 2026: "The mouse
		// over should have text (at the pointer location) to describe the thing you are looking at").
		FDILookDescriber::Say(PC);
		FDIPrompts::DrawHover(Canvas, Cx, Cy);
		FDIPrompts::Draw(Canvas);
	}

	// Where the help is (Help/SDIHelpScreen.h), small in the bottom right corner.
	if (!(PC && PC->IsMenuUp()))
	{
		// (Its key or button for the device in use, drawn as the prompts' are.)
		const FString HelpHint = FDIPrompts::Key(EDIKey::Help) + TEXT("  help");
		const float HScale = FMath::Max(1.f, FDIPrompts::ScaleFor(Canvas->ClipY) * 0.85f);
		float HW = 0.f, HH = 0.f;
		GetTextSize(TEXT("Ag"), HW, HH, Small, HScale);
		HW = FDIPrompts::DrawLine(Canvas, Small, HelpHint, 0.f, 0.f, FLinearColor::White, HScale, false);
		FDIPrompts::DrawLine(Canvas, Small, HelpHint, Canvas->ClipX - HW - 12.f, Canvas->ClipY - HH - 10.f, FLinearColor(1.f, 1.f, 1.f, 0.7f), HScale);
	}

	// Joining a map the host made: fetching it (MapBaker/DIMapTransfer.h), big in the middle.
	const FString Fetch = UDIMapTransfer::StatusLine();
	if (!Fetch.IsEmpty())
	{
		float W = 0.f, H = 0.f;
		GetTextSize(Fetch, W, H, Small, 1.5f);
		DrawText(Fetch, FLinearColor::White, (Canvas->ClipX - W) * 0.5f, Canvas->ClipY * 0.4f, Small, 1.5f);
	}

	// Hosting: how friends join, for the first minute (after that, in the Esc menu).
	const UDISession* S = UDISession::Get(this);
	if (!S || !S->IsHosting() || (PC && PC->IsMenuUp())) return;
	if (HostingSince < 0.0) HostingSince = Now;
	if (Now - HostingSince > 60.0) return;
	float Y = 10.f;
	for (const FString& Line : S->JoinInstructions())
	{
		float W = 0.f, H = 0.f;
		GetTextSize(Line, W, H, Small, 1.f);
		DrawText(Line, FLinearColor::White, Canvas->ClipX - W - 12.f, Y, Small, 1.f);
		Y += H + 4.f;
	}
}

void ADIHUD::DrawCompass(const APlayerController* PC, UFont* Font)
{
	// The compass in hand (the person, 3 Dec 2026: "Add a compass to the players tool set"): a card across
	// the top of the view, 120 degrees of it, the way you look in the middle (as the paper map's: the look's
	// yaw + 90, Unreal's -Y north), its number under the lubber line.
	if (!PC || !Canvas) return;
	double B = FMath::Fmod(double(PC->GetControlRotation().Yaw) + 90.0, 360.0);
	if (B < 0.0) B += 360.0;
	const float W = FMath::Min(Canvas->ClipX * 0.5f, 720.f), Mid = Canvas->ClipX * 0.5f, Top = 18.f, Hgt = 34.f;
	const float PerDeg = W / 120.f;
	DrawRect(FLinearColor(0.02f, 0.02f, 0.02f, 0.45f), Mid - W * 0.5f, Top, W, Hgt);
	static const TCHAR* Points[8] = {TEXT("N"), TEXT("NE"), TEXT("E"), TEXT("SE"), TEXT("S"), TEXT("SW"), TEXT("W"), TEXT("NW")};
	const int32 From = int32(FMath::FloorToDouble((B - 60.0) / 5.0)) * 5;
	for (int32 D = From; D <= int32(B + 60.0); D += 5)
	{
		const float X = Mid + float(D - B) * PerDeg;
		if (X < Mid - W * 0.5f || X > Mid + W * 0.5f) continue;
		const int32 Deg = ((D % 360) + 360) % 360;
		const bool bPoint = Deg % 45 == 0, bTen = Deg % 15 == 0;
		const float L = bPoint ? 12.f : bTen ? 8.f : 4.f;
		DrawLine(X, Top + Hgt - L, X, Top + Hgt, FLinearColor(1.f, 1.f, 1.f, 0.85f), bPoint ? 2.f : 1.f);
		if (bPoint)
		{
			const FString T = Points[(Deg / 45) % 8];
			float TW = 0.f, TH = 0.f;
			GetTextSize(T, TW, TH, Font, 1.2f);
			DrawText(T, Deg == 0 ? FLinearColor(1.f, 0.3f, 0.2f) : FLinearColor::White, X - TW * 0.5f, Top + 3.f, Font, 1.2f);
		}
	}
	// The lubber line and the bearing.
	DrawLine(Mid, Top - 4.f, Mid, Top + Hgt + 4.f, FLinearColor(1.f, 0.55f, 0.1f), 2.f);
	const FString N = FString::Printf(TEXT("%03d"), int32(FMath::RoundToDouble(B)) % 360);
	float NW = 0.f, NH = 0.f;
	GetTextSize(N, NW, NH, Font, 1.3f);
	DrawText(N, FLinearColor(1.f, 0.55f, 0.1f), Mid - NW * 0.5f, Top + Hgt + 5.f, Font, 1.3f);
}

void ADIHUD::DrawBike(const ADIBike* Bike, UFont* Font)
{
	// [M3] The bike's gauges, small in the bottom left corner, in both views (the person's 0.20.2 ride: "We need a HUD
	// for both 1st and 3rd person views"): its speed big, the gear beside it, the revs and the fuel as bars, and what
	// matters now (stood up, lights, drowned, low fuel). Sized to the screen as the prompts are.
	const FDIBikeShow& S = Bike->Shown();
	const float K = FMath::Max(1.f, FDIPrompts::ScaleFor(Canvas->ClipY));
	const float W = 210.f * K, Pad = 10.f * K;
	const float X = 16.f * K, Y = Canvas->ClipY - 118.f * K - 16.f * K;
	DrawRect(FLinearColor(0.02f, 0.02f, 0.02f, 0.45f), X, Y, W, 118.f * K);
	const FLinearColor White(1.f, 1.f, 1.f, 0.95f), Dim(1.f, 1.f, 1.f, 0.6f), Amber(1.f, 0.65f, 0.2f), Red(1.f, 0.25f, 0.2f);
	const int32 Mph = FMath::RoundToInt(FMath::Abs(S.Speed) * 2.23694f);
	DrawText(FString::Printf(TEXT("%d"), Mph), White, X + Pad, Y + Pad * 0.6f, Font, 2.6f * K);
	float TW = 0.f, TH = 0.f;
	GetTextSize(FString::Printf(TEXT("%d"), Mph), TW, TH, Font, 2.6f * K);
	DrawText(TEXT("mph"), Dim, X + Pad + TW + 6.f * K, Y + Pad * 0.6f + TH * 0.55f, Font, 1.f * K);
	const FString Gear = S.Gear <= 0 ? TEXT("N") : FString::Printf(TEXT("%d"), int32(S.Gear));
	float GW = 0.f, GH = 0.f;
	GetTextSize(Gear, GW, GH, Font, 2.2f * K);
	DrawText(Gear, White, X + W - Pad - GW, Y + Pad * 0.6f, Font, 2.2f * K);
	// The revs: a bar to the redline, amber past nine tenths of it.
	const float Line = FMath::Max(1000.f, Bike->RedlineRpm());
	const float Revs = S.bEngine ? FMath::Clamp(S.Rpm / Line, 0.f, 1.f) : 0.f;
	const float BarX = X + Pad, BarW = W - 2.f * Pad, RevY = Y + 62.f * K, FuelY = Y + 86.f * K, BarH = 7.f * K;
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.12f), BarX, RevY, BarW, BarH);
	DrawRect(Revs > 0.9f ? Amber : White, BarX, RevY, BarW * Revs, BarH);
	DrawText(TEXT("revs"), Dim, BarX, RevY - 13.f * K, Font, 0.8f * K);
	// The fuel: a bar, amber under a fifth, red under a tenth.
	const float Fuel = FMath::Clamp(S.FuelLitres / FMath::Max(1.f, Bike->TankSize()), 0.f, 1.f);
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.12f), BarX, FuelY, BarW, BarH);
	DrawRect(Fuel < 0.1f ? Red : (Fuel < 0.2f ? Amber : White), BarX, FuelY, BarW * Fuel, BarH);
	DrawText(TEXT("fuel"), Dim, BarX, FuelY - 12.f * K, Font, 0.8f * K);
	// What matters now.
	FString Note;
	FLinearColor NoteColour = Dim;
	if (S.bDrowned) { Note = TEXT("water in the airbox"); NoteColour = Red; }
	else if (!S.bEngine) Note = S.bCranking ? TEXT("starting") : TEXT("engine off");
	else if (Fuel < 0.1f) { Note = TEXT("fuel low"); NoteColour = Amber; }
	else Note = S.bStanding ? TEXT("stood up") : TEXT("seated");
	if (S.bLights) Note += TEXT("  lights");
	DrawText(Note, NoteColour, BarX, FuelY + 12.f * K, Font, 0.85f * K);
}
