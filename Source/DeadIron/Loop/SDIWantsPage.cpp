#include "Loop/SDIWantsPage.h"

#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Loop/DIStoresSubsystem.h"
#include "Loop/DIWantsRadio.h"
#include "Radio/DIRadioHands.h"
#include "Shed/DIBoardPages.h"
#include "Shop/DIShopSubsystem.h"
#include "Sim/Contracts/Contracts.h"
#include "Sim/Loop/Scarcity.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
FString WS(const std::string& In) { return UTF8_TO_TCHAR(In.c_str()); }
std::string W8(const FString& In) { return std::string(TCHAR_TO_UTF8(*In)); }
FString WMoney(int32 Pounds) { return WS(DeadIronContracts::Pounds(Pounds)); }
} // namespace

UDIWantsRadio* SDIWantsPage::Radio() const
{
	const UDIRadioHands* H = Hands.Get();
	return H ? UDIWantsRadio::Of(Cast<APlayerController>(H->GetOwner())) : nullptr;
}

void SDIWantsPage::Construct(const FArguments& InArgs)
{
	Hands = InArgs._Hands;
	ChildSlot
	[
		SNew(SVerticalBox)
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 6.f)
		[
			SNew(STextBlock)
			.Text(FText::FromString(TEXT("Other yards call wanting big parts: one off a truck in your stores that is good enough can be sold to them, and their lorry collects it from the yard. Ask around for a part you can't get, and someone will call when they find one.")))
			.Font(DIBoardPages::Font(11)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)
		]
		+ SVerticalBox::Slot().FillHeight(1.f)
		[
			SNew(SScrollBox)
			+ SScrollBox::Slot()[SAssignNew(ListBox, SVerticalBox)]
		]
		+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 6.f, 0.f, 0.f)
		[SAssignNew(Said, STextBlock).Font(DIBoardPages::Font(12, true)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)]
	];
	Rebuild();
}

void SDIWantsPage::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SCompoundWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	const UDIRadioHands* H = Hands.Get();
	const UDIStoresSubsystem* St = H ? UDIStoresSubsystem::Get(H) : nullptr;
	if (St && (St->Serial() != SeenSerial || int32(St->Stores().size()) != SeenStores || St->Day() != SeenDay))
	{
		SeenSerial = St->Serial();
		SeenStores = int32(St->Stores().size());
		SeenDay = St->Day();
		Rebuild();
	}
	if (const UDIWantsRadio* R = Radio())
	{
		const UWorld* W = R->GetWorld();
		const bool bFresh = W && W->GetTimeSeconds() - R->LastSaidAt < 12.0;
		const UDIShopSubsystem* Shop = H ? UDIShopSubsystem::Get(H) : nullptr;
		if (Said.IsValid()) Said->SetText(FText::FromString(bFresh ? R->LastSaid : (Shop ? FString::Printf(TEXT("Purse %s"), *WMoney(Shop->Purse())) : FString())));
	}
}

TSharedRef<SWidget> SDIWantsPage::Heading(const FString& Text)
{
	return SNew(STextBlock).Text(FText::FromString(Text)).Font(DIBoardPages::Font(13, true)).ColorAndOpacity(DIBoardPages::Paper);
}

TSharedRef<SWidget> SDIWantsPage::Row(const FString& Text, const FString& Button, bool bCan, FOnClicked Do)
{
	TSharedRef<SHorizontalBox> Box = SNew(SHorizontalBox)
		+ SHorizontalBox::Slot().FillWidth(1.f).VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Text)).Font(DIBoardPages::Font(12)).ColorAndOpacity(DIBoardPages::Paper).AutoWrapText(true)];
	if (!Button.IsEmpty())
		Box->AddSlot().AutoWidth().Padding(8.f, 0.f, 0.f, 0.f)
		[
			SNew(SButton)
			.IsEnabled(bCan)
			.ButtonColorAndOpacity(DIBoardPages::Paper)
			.ContentPadding(FMargin(10.f, 2.f))
			.OnClicked(Do)
			[SNew(STextBlock).Text(FText::FromString(Button)).Font(DIBoardPages::Font(11, true)).ColorAndOpacity(DIBoardPages::Ink)]
		];
	return Box;
}

void SDIWantsPage::Rebuild()
{
	if (!ListBox.IsValid()) return;
	ListBox->ClearChildren();
	const UDIRadioHands* H = Hands.Get();
	const UDIStoresSubsystem* St = H ? UDIStoresSubsystem::Get(H) : nullptr;
	const UDIShopSubsystem* Shop = H ? UDIShopSubsystem::Get(H) : nullptr;
	if (!St) return;
	const DeadIronLoop::WantsTuning& T = UDIStoresSubsystem::WantsTune();
	const int32 Today = St->Day();
	const int32 Purse = Shop ? Shop->Purse() : 0;

	// Other yards' wants, each with Sell when the stores hold one off a truck that fills it.
	ListBox->AddSlot().AutoHeight().Padding(0.f, 2.f)[Heading(TEXT("Yards wanting parts"))];
	if (St->Wants().empty())
		ListBox->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Nobody is asking just now."))).Font(DIBoardPages::Font(11)).ColorAndOpacity(DIBoardPages::Faint)];
	for (const DeadIronLoop::YardWant& Y : St->Wants())
	{
		bool bHave = false;
		for (const DeadIronLoop::StoredPart& P : St->Stores()) bHave = bHave || (!P.Tag.From.empty() && DeadIronLoop::Fills(Y, P.Tag.Kind, P.Tag.Place, P.G));
		const FString Left = FString::Printf(TEXT("%s (%d day%s left)"), *WS(Y.Words()), Y.Until - Today, Y.Until - Today == 1 ? TEXT("") : TEXT("s"));
		ListBox->AddSlot().AutoHeight().Padding(0.f, 1.f)[Row(Left, bHave ? FString::Printf(TEXT("Sell %s"), *WMoney(Y.Pay)) : FString(TEXT("None to sell")), bHave, FOnClicked::CreateSP(this, &SDIWantsPage::OnSell, Y.Id))];
	}

	// What the team is listening out for.
	ListBox->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 2.f)[Heading(TEXT("Listening out for"))];
	if (St->Asks().empty())
		ListBox->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("Nothing yet: ask around below."))).Font(DIBoardPages::Font(11)).ColorAndOpacity(DIBoardPages::Faint)];
	for (const DeadIronLoop::Ask& A : St->Asks())
	{
		FString Text;
		bool bBuy = false;
		if (A.bBought) Text = FString::Printf(TEXT("Bought: the used %s %s, on the parts van."), *WS(A.KindTitle), *WS(A.Label).ToLower());
		else if (A.Held(Today, T))
		{
			Text = WS(A.FoundWords(T));
			bBuy = true;
		}
		else if (Today < A.FoundDay) Text = FString::Printf(TEXT("A %s %s: asked around, nobody has one yet."), *WS(A.KindTitle), *WS(A.Label).ToLower());
		else Text = FString::Printf(TEXT("A %s %s: they didn't hold it. Ask again."), *WS(A.KindTitle), *WS(A.Label).ToLower());
		ListBox->AddSlot().AutoHeight().Padding(0.f, 1.f)[Row(Text, bBuy ? FString::Printf(TEXT("Buy %s"), *WMoney(A.Price)) : FString(), bBuy && A.Price <= Purse, FOnClicked::CreateSP(this, &SDIWantsPage::OnBuy, A.Id))];
	}

	// Ask around: a kind of the team's, then its big parts (wanted ones first).
	ListBox->AddSlot().AutoHeight().Padding(0.f, 8.f, 0.f, 2.f)[Heading(TEXT("Ask around for a part"))];
	const std::vector<DeadIronLoop::WantablePart> Parts = St->Askable();
	TSharedRef<SWrapBox> Kinds = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(4.f, 4.f));
	TArray<FString> Seen;
	for (const DeadIronLoop::WantablePart& P : Parts)
	{
		if (Seen.Contains(WS(P.Kind))) continue;
		Seen.Add(WS(P.Kind));
		if (Kind.IsEmpty()) Kind = WS(P.Kind);
		const bool bOn = Kind == WS(P.Kind);
		Kinds->AddSlot()
		[
			SNew(SButton)
			.ButtonColorAndOpacity(bOn ? DIBoardPages::Ink : DIBoardPages::Paper)
			.ContentPadding(FMargin(8.f, 3.f))
			.OnClicked(FOnClicked::CreateSP(this, &SDIWantsPage::OnKind, WS(P.Kind)))
			[SNew(STextBlock).Text(FText::FromString(WS(P.KindTitle))).Font(DIBoardPages::Font(11, bOn)).ColorAndOpacity(bOn ? DIBoardPages::Paper : DIBoardPages::Ink)]
		];
	}
	if (Seen.Num() == 0)
	{
		ListBox->AddSlot().AutoHeight()[SNew(STextBlock).Text(FText::FromString(TEXT("You need a truck of your own first."))).Font(DIBoardPages::Font(11)).ColorAndOpacity(DIBoardPages::Faint)];
		return;
	}
	ListBox->AddSlot().AutoHeight()[Kinds];
	std::vector<const DeadIronLoop::WantablePart*> Mine;
	for (const DeadIronLoop::WantablePart& P : Parts)
		if (WS(P.Kind) == Kind) Mine.push_back(&P);
	std::stable_sort(Mine.begin(), Mine.end(), [&](const DeadIronLoop::WantablePart* A, const DeadIronLoop::WantablePart* B) {
		return DeadIronLoop::WantedBy(St->Fleet(), A->Kind, A->Place).size() > DeadIronLoop::WantedBy(St->Fleet(), B->Kind, B->Place).size();
	});
	for (const DeadIronLoop::WantablePart* P : Mine)
	{
		bool bAsked = false;
		for (const DeadIronLoop::Ask& A : St->Asks()) bAsked = bAsked || (!A.bBought && A.Kind == P->Kind && A.Place == P->Place);
		const std::vector<std::string> By = DeadIronLoop::WantedBy(St->Fleet(), P->Kind, P->Place);
		FString Text = WS(P->Label);
		if (!By.empty()) Text += TEXT(", wanted by ") + WS(DeadIronLoop::WantedWords(By));
		const DeadIronLoop::Held Hd = DeadIronLoop::HeldOf(St->Stores(), P->Kind, P->Place);
		if (Hd.Count > 0) Text += FString::Printf(TEXT(", %d in stores"), Hd.Count);
		ListBox->AddSlot().AutoHeight().Padding(0.f, 1.f)[Row(Text, bAsked ? FString(TEXT("Asked")) : FString(TEXT("Ask around")), !bAsked, FOnClicked::CreateSP(this, &SDIWantsPage::OnAsk, WS(P->Kind), WS(P->Place)))];
	}
}

FReply SDIWantsPage::OnSell(int32 Id)
{
	if (UDIWantsRadio* R = Radio()) R->SellToWant(Id);
	return FReply::Handled();
}

FReply SDIWantsPage::OnBuy(int32 Id)
{
	if (UDIWantsRadio* R = Radio()) R->BuyFound(Id);
	return FReply::Handled();
}

FReply SDIWantsPage::OnAsk(FString InKind, FString Place)
{
	if (UDIWantsRadio* R = Radio()) R->Ask(InKind, Place);
	return FReply::Handled();
}

FReply SDIWantsPage::OnKind(FString InKind)
{
	Kind = InKind;
	Rebuild();
	return FReply::Handled();
}
