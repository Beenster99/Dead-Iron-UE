#include "UI/DIHUD.h"

#include "UI/DIPrompts.h"

#include "Game/DIPlayerController.h"
#include "Net/DISession.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"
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
	UFont* Small = GEngine ? GEngine->GetSmallFont() : nullptr;
	const FLinearColor FpsColour = Fps >= 60.0 ? FLinearColor(0.4f, 1.f, 0.4f) : FLinearColor(1.f, 0.65f, 0.2f);
	DrawText(FString::Printf(TEXT("%.0f fps  (worst %.1f ms)"), Fps, ShownWorst), FpsColour, 12.f, 10.f, Small, 1.f);

	// The dot.
	const float Cx = Canvas->ClipX * 0.5f, Cy = Canvas->ClipY * 0.5f;
	DrawRect(FLinearColor(1.f, 1.f, 1.f, 0.7f), Cx - 2.f, Cy - 2.f, 4.f, 4.f);

	// Every hint and prompt, in one band just above the hot bar (UI/DIPrompts.h); not over a menu.
	if (PC && PC->IsMenuUp()) FDIPrompts::Draw(nullptr);
	else FDIPrompts::Draw(Canvas);

	// Where the help is (Help/SDIHelpScreen.h), small in the bottom right corner.
	if (!(PC && PC->IsMenuUp()))
	{
		const FString HelpHint = TEXT("F1  help");
		float HW = 0.f, HH = 0.f;
		GetTextSize(HelpHint, HW, HH, Small, 1.f);
		DrawText(HelpHint, FLinearColor(1.f, 1.f, 1.f, 0.45f), Canvas->ClipX - HW - 12.f, Canvas->ClipY - HH - 10.f, Small, 1.f);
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
