#include "VehicleUpgrades/SDITruckSheets.h"

#include "EngineUtils.h"
#include "Engine/World.h"
#include "Game/DIKeys.h"
#include "Game/DIPlayerController.h"
#include "Shed/DIBoardPages.h"
#include "Sim/VehicleUpgrades/BuildSheet.h"
#include "Styling/CoreStyle.h"
#include "Vehicle/DITruck.h"
#include "VehicleUpgrades/DIVehicleUpgradeSubsystem.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace DITruckSheetsDetail
{
FString SheetStr(const std::string& S) { return UTF8_TO_TCHAR(S.c_str()); }

// Every truck's sheet as rows: (text, 0 a truck's name, 1 her heading, 2 an upgrade, 3 what it does).
TArray<TPair<FString, int32>> Rows(UWorld* W)
{
	TArray<TPair<FString, int32>> Out;
	UDIVehicleUpgradeSubsystem* Up = W ? UDIVehicleUpgradeSubsystem::Get(W) : nullptr;
	TArray<ADITruck*> Trucks;
	if (W && Up)
		for (TActorIterator<ADITruck> It(W); It; ++It)
			if (IsValid(*It)) Trucks.Add(*It);
	Trucks.Sort([](const ADITruck& A, const ADITruck& B) { return A.KindTitle() == B.KindTitle() ? A.GetName() < B.GetName() : A.KindTitle() < B.KindTitle(); });
	if (Trucks.IsEmpty()) Out.Emplace(TEXT("No trucks yet: order one from the noticeboard in the shed."), 1);
	TMap<FString, int32> Seen;
	for (const ADITruck* T : Trucks)
	{
		const FString Kind = T->KindTitle();
		const int32 N = ++Seen.FindOrAdd(Kind);
		Out.Emplace(N > 1 ? FString::Printf(TEXT("%s %d"), *Kind, N) : Kind, 0);
		const DeadIronVehicleUpgrades::Sheet Sh = Up->SheetOf(T);
		Out.Emplace(SheetStr(Sh.Heading()), 1);
		for (const DeadIronVehicleUpgrades::SheetLine& L : Sh.Lines)
		{
			Out.Emplace(FString::Printf(TEXT("%s  (%s, %.0f kg)"), *SheetStr(L.Label), *SheetStr(L.State), L.Kg), 2);
			FString Does;
			for (const std::string& D : L.Does) Does += (Does.IsEmpty() ? TEXT("") : TEXT("; ")) + SheetStr(D);
			if (!Does.IsEmpty()) Out.Emplace(Does, 3);
		}
	}
	return Out;
}
} // namespace DITruckSheetsDetail
using namespace DITruckSheetsDetail;

void SDITruckSheets::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	const FString Keys = FDIKeys::Text(EDIKey::Trucks);
	ChildSlot
	.HAlign(HAlign_Center)
	.VAlign(VAlign_Center)
	[
		SNew(SBox)
		.WidthOverride(760.f)
		.MaxDesiredHeight(640.f)
		[
			SNew(SBorder)
			.BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
			.BorderBackgroundColor(FLinearColor(0.93f, 0.91f, 0.85f))
			.Padding(FMargin(22.f, 16.f))
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
				[
					SNew(STextBlock).Text(FText::FromString(TEXT("YOUR TRUCKS"))).Font(DIBoardPages::Font(18, true)).ColorAndOpacity(DIBoardPages::Ink)
				]
				+ SVerticalBox::Slot().FillHeight(1.f)
				[
					SNew(SScrollBox) + SScrollBox::Slot()[SAssignNew(List, SVerticalBox)]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 10.f, 0.f, 0.f)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text(FText::FromString(FString::Printf(TEXT("%s, B or Esc to shut"), *Keys)))
						.Font(DIBoardPages::Font(11)).ColorAndOpacity(DIBoardPages::Faint)
					]
					+ SHorizontalBox::Slot().AutoWidth()
					[
						SNew(SButton).ContentPadding(FMargin(10.f, 3.f)).OnClicked(this, &SDITruckSheets::Close)
						[SNew(STextBlock).Text(FText::FromString(TEXT("Close"))).Font(DIBoardPages::Font(12, true))]
					]
				]
			]
		]
	];
	Rebuild();
}

TArray<FString> SDITruckSheets::Lines() const
{
	TArray<FString> Out;
	const ADIPlayerController* PC = Owner.Get();
	for (const TPair<FString, int32>& R : Rows(PC ? PC->GetWorld() : nullptr)) Out.Add(R.Key);
	return Out;
}

void SDITruckSheets::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Wear changes slowly and trucks come and go: looked at again each second, drawn again on a change.
	if (InCurrentTime - BuiltAt > 1.0)
	{
		BuiltAt = InCurrentTime;
		Rebuild();
	}
}

void SDITruckSheets::Rebuild()
{
	if (!List.IsValid()) return;
	const ADIPlayerController* PC = Owner.Get();
	const TArray<TPair<FString, int32>> R = Rows(PC ? PC->GetWorld() : nullptr);
	FString Now;
	for (const TPair<FString, int32>& Row : R) Now += Row.Key + TEXT("\n");
	if (Now == Shown) return;
	Shown = Now;
	List->ClearChildren();
	for (const TPair<FString, int32>& Row : R)
	{
		const int32 K = Row.Value;
		List->AddSlot().AutoHeight().Padding(K == 3 ? 18.f : 0.f, K == 0 ? 12.f : K == 2 ? 5.f : 1.f, 0.f, 0.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(K == 0 ? Row.Key.ToUpper() : Row.Key))
			.Font(DIBoardPages::Font(K == 0 ? 15 : K == 3 ? 11 : 12, K == 0 || K == 2))
			.ColorAndOpacity(K == 1 || K == 3 ? DIBoardPages::Faint : DIBoardPages::Ink)
			.AutoWrapText(true)
		];
	}
}

FReply SDITruckSheets::Close()
{
	if (ADIPlayerController* PC = Owner.Get()) PC->ClosePanel();
	return FReply::Handled();
}

FReply SDITruckSheets::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey K = InKeyEvent.GetKey();
	if (K == EKeys::Gamepad_FaceButton_Right || K == EKeys::Gamepad_Special_Left || FDIKeys::Any(EDIKey::Trucks, [&K](const FKey& T) { return T == K; })) return Close();
	return SCompoundWidget::OnKeyDown(MyGeometry, InKeyEvent);
}
