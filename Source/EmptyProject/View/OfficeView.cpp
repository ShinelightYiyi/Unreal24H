#include "View/OfficeView.h"
#include "View/ClueBoard.h"
#include "View/PowerPanel.h"
#include "View/RoomProfile.h"
#include "View/RoomTurnArrow.h"
#include "Controller/OfficeController.h"
#include "Brushes/SlateColorBrush.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"

namespace DeskUI
{
using E = EDeskStation;
using V = EDeskVerb;
using Widget = TSharedRef<SWidget>;
using Column = TSharedRef<SVerticalBox>;
const FLinearColor Ink(.009f,.022f,.026f,.975f), Slate(.026f,.055f,.063f), Bone(.93f,.88f,.72f);
const FLinearColor Muted(.46f,.61f,.57f), Amber(1.f,.51f,.14f), Cyan(.32f,.89f,.76f), Rust(1.f,.29f,.19f);
const TCHAR* Places[] = { TEXT("桌面"), TEXT("翻页钟"), TEXT("终端"), TEXT("线索板"), TEXT("电话"),
    TEXT("打印机"), TEXT("补给架"), TEXT("笔记本") };
const TCHAR* StationName(E Station, bool bRoom=false)
{
    if (Station == E::Power) return TEXT("配电箱");
    if (Station == E::Door) return TEXT("门口");
    if (Station == E::Rest) return TEXT("伏案休息");
    if (bRoom && Station == E::Supplies) return TEXT("食物与饮水");
    return Station <= E::Notebook ? Places[int32(Station)] : TEXT("");
}
const TCHAR* Memories[] = { TEXT("首次值班"), TEXT("工人回忆"), TEXT("终端熟练工") };

FString Hour(int32 H) { return FString::Printf(TEXT("%02d:00"),H); }

Widget Text(const FString& S, int32 Size = 16, FLinearColor Color = Bone, bool bBold = false)
{
    return SNew(STextBlock).Text(FText::FromString(S)).AutoWrapText(true)
        .LineHeightPercentage(1.12f).ColorAndOpacity(Color)
        .Font(FCoreStyle::GetDefaultFontStyle(bBold ? "Bold" : "Regular", Size));
}

Widget Tile(Widget Child, FLinearColor Color, FMargin Pad)
{
    static const FSlateColorBrush Brush(FLinearColor::White);
    return SNew(SBorder).BorderImage(&Brush).BorderBackgroundColor(Color).Padding(Pad)[Child];
}

void Row(Column C, Widget W, float Space = 7)
{
    C->AddSlot().AutoHeight().Padding(0,0,0,Space)[W];
}

Widget Button(const FString& S, TFunction<void()> Fn, bool bActive = false, bool bEnabled = true, int32 Size = 16)
{
    static const FButtonStyle Normal = FButtonStyle()
        .SetNormal(FSlateColorBrush(Slate)).SetHovered(FSlateColorBrush(FLinearColor(.065f,.16f,.16f)))
        .SetPressed(FSlateColorBrush(FLinearColor(.09f,.21f,.21f))).SetDisabled(FSlateColorBrush(FLinearColor(.018f,.031f,.032f)));
    static const FButtonStyle Lit = FButtonStyle()
        .SetNormal(FSlateColorBrush(Amber)).SetHovered(FSlateColorBrush(Bone))
        .SetPressed(FSlateColorBrush(Cyan));
    return SNew(SButton).ButtonStyle(bActive && bEnabled ? &Lit : &Normal).IsEnabled(bEnabled)
        .ContentPadding(FMargin(14,9)).IsFocusable(false).Cursor(EMouseCursor::Hand)
        .OnClicked_Lambda([Fn=MoveTemp(Fn)](){ Fn(); return FReply::Handled(); })
        [Text(S,Size,bActive && bEnabled ? Ink : bEnabled ? Bone : Muted,bActive)];
}

// Both the HUD and the confirmation page use the same disclosure flags. Keep
// exact numbers next to the gauge so an empty half-cell remains unambiguous.
Widget Meters(const FOfficeSnapshot& S, const FShiftVitals& M, const FShiftVitals& Full, bool bCompact=false)
{
    auto Strip = SNew(SHorizontalBox);
    auto Reading = [&](const TCHAR* Name, float Value, FLinearColor Color)
    {
        Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,8,0)
            [Text(FString::Printf(TEXT("%s  %g"),Name,Value),bCompact ? 14 : 16,Color,true)];
    };
    auto Gauge = [&](const TCHAR* Name, float Value, float Limit, FLinearColor Color)
    {
        Reading(Name,Value,Color);
        if (!bCompact)
        {
            auto Cells = SNew(SHorizontalBox);
            for (int32 I=0; I<FMath::CeilToInt(Limit); ++I)
            {
                const float Capacity = FMath::Min(1.f,Limit-I);
                const float Fill = FMath::Clamp(Value-I,0.f,Capacity);
                Cells->AddSlot().AutoWidth().Padding(0,0,3,0)
                    [SNew(SBox).HeightOverride(10).WidthOverride(16*Capacity)
                        [SNew(SOverlay)
                            +SOverlay::Slot()[Tile(SNullWidget::NullWidget,FLinearColor(.095f,.15f,.155f),FMargin(0))]
                            +SOverlay::Slot().HAlign(HAlign_Left)
                                [SNew(SBox).WidthOverride(16*Fill)[Tile(SNullWidget::NullWidget,Color,FMargin(0))]]]];
            }
            Strip->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,18,0)[Cells];
        }
    };
    Gauge(TEXT("饱食"),M.Satiety,Full.Satiety,Bone);
    Gauge(TEXT("水分"),M.Water,Full.Water,Cyan);
    if (S.bShowTrust) Reading(TEXT("政府信任"),M.Trust,Amber);
    if (S.bShowSanity) Reading(TEXT("理智"),M.Sanity,Cyan);
    return Strip;
}

struct FPage
{
    AOfficeController* PC;
    UShiftSession* Session;
    const FOfficeSnapshot& S;
    const UShiftSettings* D;
    Column C = SNew(SVerticalBox);
    E Screen;

    explicit FPage(AOfficeController* Owner)
        : PC(Owner),Session(PC->Session),S(Session->Read()),D(Session->Settings()),Screen(PC->Screen) {}

    FString Cost(const FShiftVitals& Delta, bool bGain=false) const
    {
        FString Detail;
        auto Add = [&](const TCHAR* Name, float Quantity, bool bVisible=true)
        {
            if (!Quantity) return;
            if (bVisible) Detail += FString::Printf(TEXT("   %s %s%g"),Name,bGain ? TEXT("+") : TEXT("-"),Quantity);
            else Detail += FString::Printf(TEXT("   %s%s"),Name,bGain ? TEXT("上升") : TEXT("下降"));
        };
        Add(TEXT("饱食"),Delta.Satiety);
        Add(TEXT("水分"),Delta.Water);
        Add(TEXT("信任"),Delta.Trust,S.bShowTrust);
        Add(TEXT("理智"),Delta.Sanity,S.bShowSanity);
        return Detail;
    }
    void Line(const FString& Str, FLinearColor Clr = Bone, int32 Size = 16) { Row(C,Text(Str,Size,Clr)); }
    void Section(const FString& Str) { Row(C,Text(Str,14,Amber,true),10); }
    void Link(E Station, const FString& Label) { Row(C,Button(Label,[P=PC,Station]{P->OpenStation(Station);})); }
    void Command(FName Key, FName Target = NAME_None, FName Clue = NAME_None, FString Label = {}, bool bLit = false)
    {
        const auto* A = D->Action(Key);
        if (!A) return;
        const auto Q = Session->MakeRequest(Key,Target,Clue);
        auto Offer = Session->PreviewAction(Q);
        if (Label.IsEmpty()) Label = A->Label;
        if (!Offer.Allowed()) Label += TEXT("    /    ") + Offer.Reason;
        else
        {
            Label += Offer.Hours ? FString::Printf(TEXT("      %dh  >  %02d:00"),Offer.Hours,Offer.FinishHour) : FString(TEXT("    ·    即时"));
            Label += Cost(Offer.Cost);
            if (S.bShowSanity && Offer.FailPercent) Label += FString::Printf(TEXT("   失败率 %d%%"),Offer.FailPercent);
        }
        Row(C,Button(Label,[P=PC,Q]{P->Submit(Q);},bLit,Offer.Allowed(),15));
    }
    void EachAction(std::initializer_list<V> LegacyOrder, TFunctionRef<void(FName,V)> Draw)
    {
        if (const auto* Panel = PC->RoomProfile ? PC->RoomProfile->FindPanel(Screen) : nullptr)
        {
            for (FName Id : Panel->Actions)
                if (const auto* Action = D->Action(Id)) Draw(Id,Action->Verb);
            return;
        }
        // The original desk has no profile. Preserve its verb-based ordering.
        const auto Rows = D->Actions->GetRowNames();
        for (V Verb : LegacyOrder)
            for (FName Id : Rows)
                if (D->Action(Id)->Verb == Verb) Draw(Id,Verb);
    }
    void Roster()
    {
        if (!S.CaseScenes.IsEmpty()) Row(C,BuildCaseTabs(PC));
        auto People = SNew(SWrapBox).UseAllottedSize(true).InnerSlotPadding(FVector2D(5,5));
        for (FName Id : PC->CasePeople())
        {
            if (const auto* Entry = Session->Person(Id))
                People->AddSlot()[Button(Entry->Label,[P=PC,Id]{ P->SelectPerson(Id); }, PC->SelectedPerson == Id,true,14)];
        }
        Row(C,People,12);
        if (const auto* P = Session->Person(PC->SelectedPerson))
        {
            if (!P->Tags.IsEmpty()) Line(FString::Join(P->Tags,TEXT("   /   ")),Cyan,14);
            Line(P->Profile,Muted,15);
        }
        else Line(TEXT("暂未收到此案的人物档案。"),Muted,15);
    }
    void CheckLead(FName Action)
    {
        const auto* Card=Session->Clue(PC->SelectedLead);
        if (!Card || !Card->bNeedsVerification) return;
        const auto Leads=PC->UnverifiedLeads();
        const int32 Index=Leads.IndexOfByKey(PC->SelectedLead);
        if (Index==INDEX_NONE) return;
        if (Leads.Num()>1)
        {
            auto Switch=[&](int32 Delta){
                const FName Next=Leads[(Index+Leads.Num()+Delta)%Leads.Num()];
                return Button(Delta<0 ? TEXT("< 上一条") : TEXT("下一条 >"),[P=PC,Next]{P->SelectLead(Next);},false,true,13);
            };
            Row(C,SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth()[Switch(-1)]
                +SHorizontalBox::Slot().FillWidth(1).HAlign(HAlign_Center).VAlign(VAlign_Center)
                    [Text(FString::Printf(TEXT("疑似情报    %d / %d"),Index+1,Leads.Num()),14,Amber,true)]
                +SHorizontalBox::Slot().AutoWidth()[Switch(1)]);
        }
        Line(Card->Label,Amber,15);
        Line(Card->Body,Bone,15);
        Command(Action,NAME_None,PC->SelectedLead,TEXT("核验此条情报"),true);
    }
    void Log(int32 Max)
    {
        for (int32 I=0; I<FMath::Min(Max,S.Journal.Num()); ++I)
            Row(C,Tile(Text(S.Journal[I],15,I == 0 ? Cyan : Bone),Slate,FMargin(12,9)));
    }
    void StudioPage()
    {
        auto* P = PC;
        const auto& Q = D->Quiz;
        Section(TEXT("N E U S T E R    /    T V     1 1        •        LIVE"));
        Row(C,SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1)[Text(TEXT("演播室抢答"),30,Bone,true)]
            +SHorizontalBox::Slot().AutoWidth()[SNew(STextBlock)
                .Font(FCoreStyle::GetDefaultFontStyle("Bold",29)).ColorAndOpacity(Amber)
                .Text_Lambda([P]{
                    const int32 Left = P->QuizSecondsLeft();
                    return FText::FromString(FString::Printf(TEXT("%02d:%02d"),Left/60,Left%60));
                })],14);
        Line(TEXT("11 号，答对可获得 ") + D->Item(Q.Prize)->Label + TEXT(" × 1。"),Cyan);
        auto Prompt = SNew(STextBlock).Text(FText::FromString(Q.Prompt)).WrapTextAt(425)
            .Font(FCoreStyle::GetDefaultFontStyle("Regular",17)).LineHeightPercentage(1.12f).ColorAndOpacity(Bone);
        Row(C,Tile(Prompt,Slate,FMargin(16,14)),14);
        for (int32 I=0; I<Q.Answers.Num(); ++I)
            Row(C,Button(FString::Printf(TEXT("%02d     %s"),I+1,*Q.Answers[I]),[P,I]{P->AnswerQuiz(I);}));
        Row(C,Button(TEXT("跳过，领取基础补给    >"),[P]{P->AnswerQuiz(INDEX_NONE);},false,true,14));
        Line(TEXT("超时保留基础补给    /    右键返回"),Muted,14);
    }
    void StartPage()
    {
        auto* P = PC;
        if (P->bInStudio && D) { StudioPage(); return; }
        Line(TEXT("N E U S T E R    /    T V     1 1"),Amber,14);
        Row(C,Text(TEXT("24 小时"),38,Bone,true),0);
        Line(TEXT("THE LAST SURVIVOR     /     密室试玩"),Muted,15);
        Row(C,Text(TEXT("“11 号，门已经从外面锁上了。”"),20,Cyan),15);
        if (!Session->Issue().IsEmpty()) Line(Session->Issue(),Rust);
        if (!D || !D->CheckRules().IsEmpty()) return;
        Line(TEXT("活到交班，在线索板切换案件，比对材料，打电话举报间谍。整点后记得检查电箱。"),Bone,15);
        if (D->EndHour < 24)
        {
            Row(C,SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,5,0)[Button(
                    FString::Printf(TEXT("%d 小时    /    快玩"),D->EndHour),[P]{P->ChooseDuration(false);},!P->bFullDay,true,15)]
                +SHorizontalBox::Slot().FillWidth(1)[Button(TEXT("24 小时    /    生存"),[P]{P->ChooseDuration(true);},P->bFullDay,true,15)]);
        }
        if (P->bFullDay)
            Line(TEXT("随调查解锁更多案件，留意食水和供电。"),Amber,14);
        else Line(FString::Printf(TEXT("00:00 — %02d:00    /    已值班 %d 次"),
            D->EndHour,Session->History().Completed),Muted,14);
        if (Session->CanResume())
        {
            Row(C,Button(TEXT("继续上次值班"),[P]{P->ContinueShift();},true));
            Line(TEXT("选择下方任一记忆重新开始将覆盖本轮进度。"),Amber,14);
        }
        Row(C,Button(TEXT("01    首次值班      /    未携带记忆"),[P]{P->BeginShift(EShiftMemory::None);},!Session->CanResume()));
        Row(C,Button(TEXT("02    工人回忆      /    识别卡纸背面的压痕"),[P]{P->BeginShift(EShiftMemory::Worker);}));
        Row(C,Button(TEXT("03    终端熟练工   /    调取旧打印队列"),[P]{P->BeginShift(EShiftMemory::Operator);}));
        Line(D->Quiz.Seconds ? TEXT("选择记忆进入限时抢答    /    可跳过") : TEXT("选择记忆开始新一轮"),Muted,13);
    }
    void ConfirmPage()
    {
        auto* P = PC;
        auto Q = P->Pending;
        auto O = Session->PreviewAction(Q);
        const auto* R = D->Action(Q.Action);
        Section(TEXT("CONFIRM    /    确认行动"));
        const auto* Lead = R->Verb==V::Verify ? Session->Clue(Q.Evidence) : nullptr;
        Line(Lead ? FString(TEXT("核验疑似情报")) : R->Label, Bone,26);
        if (Lead)
        {
            Line(Lead->Label,Cyan,20);
            Line(Lead->Body);
        }
        if (const auto* Person = Session->Person(Q.Subject))
        {
            if (const auto* Name = S.CaseLabels.Find(S.CaseById.FindRef(Q.Subject))) Line(*Name,Muted,14);
            Line(Person->Label,Cyan,20);
        }
        Line(Hour(S.Hour) + TEXT("    >    ") + Hour(O.FinishHour) + Cost(O.Cost),Amber,18);
        Line(R->Verb == V::Rest ? TEXT("休息后余量  /  已计入每小时消耗与恢复") : TEXT("预计余量  /  仅计确定消耗"),Muted,14);
        Row(C,Meters(S,O.After,D->Initial,true));
        if (!O.Warning.IsEmpty()) Line(O.Warning,Rust);
        for (auto& T : S.Promises) Line(T,Muted,14);
        Row(C,Button(TEXT("确认执行"),[P]{ P->Confirm(); },true));
        Row(C,Button(TEXT("返回调整"),[P]{ P->Back(); }));
    }
    void Deliveries()
    {
        EachAction({V::OpenBag,V::Collect},[&](FName Act,V Verb)
        {
            if (Verb==V::OpenBag && !S.bBagOpen)
            {
                Line(TEXT("密封的物资袋里还夹着一份案件通报。"));
                Command(Act,NAME_None,NAME_None,{},true);
            }
            if (Verb==V::Collect && !S.DoorStock.IsEmpty())
            {
                Section(TEXT("门外送来的配给"));
                for (FName Key : D->Items->GetRowNames())
                    if (const int32 Count = S.DoorStock.FindRef(Key); Count > 0)
                        Line(FString::Printf(TEXT("%s    × %d"),*D->Item(Key)->Label,Count),Cyan);
                Command(Act,NAME_None,NAME_None,{},true);
            }
        });
        if (S.DoorStock.IsEmpty() && Screen == E::Door && S.bBagOpen)
            Line(TEXT("门缝下空了。暂时没有新配给。"),Muted,15);
    }
    void Inventory(FName Act)
    {
        for (FName Key : D->Items->GetRowNames())
        {
            const auto& Item = *D->Item(Key);
            const int32 Count = S.Stock.FindRef(Key);
            FString Info = FString::Printf(TEXT("%s   × %d    "),*Item.Label,Count);
            if (Item.IsPassive())
            {
                if (Count>0)
                {
                    Info += TEXT("持有生效");
                    if (Item.bRevealSanity) Info += TEXT("   /   理智");
                    if (Item.bRevealTrust) Info += TEXT("   /   政府信任");
                    Line(Info,Cyan,15);
                }
                continue;
            }
            Info += Cost(Item.Restore,true);
            Command(Act,Key,NAME_None,Info);
        }
    }
    void Work()
    {
        const FName Id = PC->SelectedPerson;
        const auto* Person = Session->Person(Id);
        const auto* Event = D->Event(S.ActiveEvent);
        if (Event && Screen == PC->EventStation())
        {
            Section(Event->Title);
            Line(Event->Message);
            const bool bRisk=Event->Choices.ContainsByPredicate([this](FName Key)
            {
                const auto* Choice=D->Choice(Key);
                return Choice && Choice->bSanityRisk;
            });
            if (bRisk && (!S.bShowSanity || S.Vitals.Sanity < D->LowSanity))
            {
                Line(S.bShowSanity ? TEXT("理智偏低。先匹配线索，可以降低失败率。") :
                    TEXT("先整理线索，或许能让你冷静下来。"),Amber,15);
                Link(E::Board,TEXT("去整理线索    /    保留本次事件"));
            }
            for (FName Key : Event->Choices)
            {
                const auto* Opt = D->Choice(Key);
                Command(Opt->Action,Key);
                if (!Opt->Warning.IsEmpty()) Line(Opt->Warning,Muted,14);
            }
            return;
        }
        if (Screen == E::Terminal && S.Power.bBlackout)
        {
            Line(TEXT("无信号     /     OFFLINE"),Rust,23);
            Line(TEXT("终端已断电。三路电压调回安全区后会自动重启。"));
            Link(E::Power,TEXT("前往配电箱    >"));
            Link(E::Board,TEXT("继续比对纸质线索    >"));
            return;
        }
        if (Screen == E::Terminal || Screen == E::Phone) Roster();
        if (Event && !PC->IsRoom()) Link(PC->EventStation(),TEXT("现场待办  /  ") + Event->Title);
        switch (Screen)
        {
        case E::Clock:
            Line(Hour(S.Hour) + TEXT("    /    ") + Hour(S.EndHour),Cyan,25);
            Line(TEXT("每小时") + Cost(D->HourlyCost),Muted);
            if (D->IsDehydrated(S.Vitals.Water)) Line(TEXT("水分偏低，注意补充饮水。"),Rust);
            for (const FString& T : S.Promises) Line(T,Cyan,15);
            if (S.Power.bWarning) Link(E::Power,S.Power.bBlackout ? TEXT("黑暗会消耗理智，去复电    >") : TEXT("下一小时将停电，先调压    >"));
            EachAction({V::Wait},[&](FName Act,V){ Command(Act); });
            Section(TEXT("本班记录    /    LATEST"));
            Log(4);
            break;
        case E::Door:
            Section(TEXT("猫眼    /    门外"));
            Line(TEXT("走廊里看不到人。门从外面锁上了。"));
            Section(TEXT("门缝    /    待收取"));
            Deliveries();
            if (S.bBagOpen)
            {
                Link(E::Board,TEXT("去主桌面查看案件情报   >"));
            }
            break;
        case E::Rest:
            Section(TEXT("趴在桌上休息一小时"));
            Line(S.bShowSanity ? FString::Printf(TEXT("理智 +%d。休息期间照常消耗食水。"),D->RestSanity) :
                FString(TEXT("休息可以缓解压力，期间照常消耗食水。")),Cyan);
            if (S.Power.bBlackout)
                Line(S.bShowSanity ? FString::Printf(TEXT("停电中，黑暗会额外消耗 %d 点理智。"),D->Power.DarkSanityCost) :
                    FString(TEXT("黑暗让人难以安心入睡，建议先恢复供电。")),Rust,15);
            EachAction({V::Rest},[&](FName Act,V){ Command(Act); });
            break;
        case E::Supplies:
            if (!PC->IsRoom()) Deliveries();
            else Section(TEXT("主桌面物资"));
            EachAction({V::UseItem},[&](FName Act,V){ Inventory(Act); });
            if (PC->IsRoom() && (!S.bBagOpen || !S.DoorStock.IsEmpty()))
                Link(E::Door,TEXT("去门口领取物资   >"));
            if (!PC->IsRoom() && S.bBagOpen)
            {
                Link(E::Board,TEXT("去线索板比对材料   >"));
                Link(E::Terminal,TEXT("去终端核验情报   >"));
            }
            break;
        case E::Terminal:
        {
            if (!S.bBagOpen)
            {
                if (PC->IsRoom()) Link(E::Door,TEXT("先去门口拆袋   >"));
                else Link(E::Supplies,TEXT("先去补给架拆袋   >"));
            }
            if (!S.PendingConsult.IsEmpty()) Link(E::Clock,TEXT("去翻页钟等待回信   /   ") + S.PendingConsult);
            const int32 Depth = S.Depth.FindRef(Id);
            bool bResonance = false;
            EachAction({V::Verify,V::Search,V::Hypothesis,V::Listen,V::Deepen,V::Original,V::Consult},
                [&](FName Act,V Verb)
            {
                if (Verb==V::Verify) CheckLead(Act);
                if (!Person) return;
                const bool bInvestigation = Verb==V::Verify || Verb==V::Search || Verb==V::Hypothesis;
                if (!bInvestigation && !bResonance)
                {
                    bResonance = true;
                    Link(E::Board,TEXT("整理证据   >   线索板"));
                    Section(TEXT("RESONANCE    /    监听异常信号"));
                    if (Depth) Line(TEXT("待查  /  ") + Person->Voice,Cyan);
                    if (Depth>=2) Line(Person->Memory,Amber);
                }
                if (bInvestigation || (Verb==V::Listen && !Depth) || (Verb==V::Deepen && Depth==1) ||
                    (Verb==V::Original && Depth>=2) || (Verb==V::Consult && Depth>0))
                    Command(Act,Id);
            });
            break;
        }
        case E::Phone:
        case E::Printer:
            if (Screen == E::Printer)
            {
                Line(TEXT("出纸口安静了。已收到的材料可在线索板或笔记本中查阅。"));
                Link(E::Board,TEXT("查看收到的材料   >"));
                Log(3);
            }
            else if (Person)
            {
                Section(TEXT("指控材料    /    ") + Person->Label);
                for (const auto& Pin : S.Pins)
                    if (const auto* Clue=Session->Clue(Pin.Clue); Pin.Person==Id && Clue)
                    {
                        Line(Clue->Label,Cyan,15);
                        Line(Clue->Body,Muted,14);
                    }
                Link(E::Board,TEXT("返回线索板选择材料"));
                EachAction({V::Report},[&](FName Act,V){ Command(Act,Id); });
                Line(TEXT("本案回执"),Muted,14);
                for (const auto& Pair : S.Reports)
                    if (const auto* Reported=Session->Person(Pair.Key); S.CaseById.FindRef(Pair.Key)==PC->SelectedCase && Reported)
                        Line(Reported->Label + (Pair.Value ? TEXT("    正确") : TEXT("    误报")),Pair.Value ? Cyan : Rust);
            }
            break;
        case E::Notebook:
            for (const FString& T : S.Promises) Line(T,Cyan);
            Log(S.Journal.Num());
            break;
        default: break;
        }
    }
    void DebugPanel()
    {
        auto* P = PC;
        Line(TEXT("修改后自动隔离，不覆盖正常存档。跳时会清空在途行动与待办。"),Amber,14);
        auto Pair = [&](const TCHAR* Title, FName Key, double N, int32 Step, FName Item = NAME_None)
        {
            Row(C,SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Text(FString::Printf(TEXT("%s    %.10g"),Title,N))]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT(" − "),[=]{ P->Debug(Key,-Step,Item); })]
                +SHorizontalBox::Slot().AutoWidth().Padding(5,0)[Button(TEXT(" + "),[=]{ P->Debug(Key,Step,Item); })]);
        };
        Pair(TEXT("小时"),"Hour",S.Hour,1);
        Pair(TEXT("饱食"),"Food",S.Vitals.Satiety,1); Pair(TEXT("水分"),"Water",S.Vitals.Water,1);
        Pair(TEXT("信任"),"Trust",S.Vitals.Trust,10); Pair(TEXT("理智"),"Sanity",S.Vitals.Sanity,10);
        for (const auto& It : S.Stock) Pair(*D->Item(It.Key)->Label,"Item",It.Value,1,It.Key);
        Pair(TEXT("重开本轮种子"),"Seed",Session->RestartSeed(),1);
        Row(C,Button(FString(TEXT("切换记忆    /    ")) + Memories[int32(S.Memory)],[P]{P->Debug("Memory",0);}));
        Row(C,Button(TEXT("按当前种子和记忆重开测试"),[P]{P->RestartTest();}));
        Row(C,Button(TEXT("校验表格引用与时限"),[P]{P->Debug("Check",0);}));
        for (auto Key : D->Events->GetRowNames())
        {
            Line(Key.ToString()+TEXT("    /    ")+Session->EventStatus(Key),Muted,13);
            Row(C,Button(TEXT("触发    /    ")+D->Event(Key)->Title,[P,Key]{P->Debug("Event",0,Key);}));
        }
        Section(TEXT("待处理"));
        for (const auto& T : S.Promises) Line(T);
    }
    Widget Panel()
    {
        auto* P = PC;
        if (PC->bConfirm) ConfirmPage();
        else if (Screen == E::Home) StartPage();
        else
        {
            auto Title = Screen == E::Summary ? TEXT("交班档案") : Screen == E::Pause ? TEXT("暂停值班") :
                Screen == E::Debug ? TEXT("调试台") :
                StationName(Screen,PC->IsRoom());
            Row(C,SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1)[Text(Title,26,Bone,true)]
                +SHorizontalBox::Slot().AutoWidth()[Button(Screen == E::Summary ? TEXT("下一轮") : TEXT("返回  ×"),[P]{P->Back();},false,true,14)],16);
            if (!Session->Issue().IsEmpty()) Line(Session->Issue(),Rust);
            if (Session->HasUnsavedChanges()) Row(C,Button(TEXT("重试保存"),[P]{P->RetrySave();},true));
            if (Screen == E::Summary || Screen == E::Pause || Screen == E::Debug)
                Line(FString::Printf(TEXT("本轮种子    /    %d"),Session->Seed()),Muted,14);
            if (Screen == E::Summary)
            {
                Line(S.bDead ? TEXT("遗体未归") : S.CorrectReports() ? TEXT("举报已确认") : TEXT("交班时仍有疑点"),Amber,24);
                Line(FString::Printf(TEXT("%s    /    正确 %d    误报 %d    材料 %d"),*Hour(S.Hour),
                    S.CorrectReports(),S.Reports.Num()-S.CorrectReports(),S.Evidence.Num()));
                Line(TEXT("重新值班时，记得先核验疑似情报，再对照人物特征。"),Muted,15);
                Log(S.Journal.Num());
            }
            else if (Screen == E::Pause)
            {
                Line(Session->IsSandbox() ? TEXT("调试状态不写入正常存档。") : TEXT("每次行动结算后自动保存。"));
                Row(C,Button(TEXT("继续值班"),[P]{P->Back();},true));
                Row(C,Button(TEXT("返回班次选择"),[P]{P->ReturnHome();}));
                Row(C,Button(TEXT("退出试玩"),[P]{
                    P->RetrySave();
                    if (!P->Session->HasUnsavedChanges()) P->ConsoleCommand(TEXT("quit"));
                }));
            }
            else if (Screen == E::Debug) DebugPanel();
            else Work();
        }
        auto Scroller = SNew(SScrollBox) + SScrollBox::Slot().Padding(4,2,12,0)[C];
        return Tile(Tile(Scroller,Ink,FMargin(26,23,14,20)),Amber,FMargin(3,0,0,0));
    }
    void RoomControls(TSharedRef<SOverlay> Stack)
    {
        if (Screen == E::Pause || Screen == E::Debug || Screen == E::Summary || PC->bConfirm) return;
        const bool bInScene = Screen == E::Desk;
        const bool bAtDesk = PC->ActiveZone == "Desk";
        // The board already has a return-to-event button and its own feedback line.
        if (Screen == E::Board) return;
        const bool bPending = !S.ActiveEvent.IsNone() && Screen != PC->EventStation();
        if (Screen == E::Power && !bPending) return;
        auto Footer = SNew(SHorizontalBox);
        if (Screen != E::Power)
        {
            auto Notes = SNew(SVerticalBox);
            if (bInScene)
                Row(Notes,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",16)).ColorAndOpacity(Amber)
                    .OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                    .Text_Lambda([P=PC]{return FText::FromString(P->SceneHint());}),2);
            const bool bError = !Session->Issue().IsEmpty();
            Row(Notes,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular",15))
                .ColorAndOpacity(bError ? Rust : Bone).OverflowPolicy(ETextOverflowPolicy::Ellipsis)
                .Text(FText::FromString(bError ? Session->Issue() : PC->Feedback)),0);
            auto Scene = SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,24,0)
                    [SNew(STextBlock).Text(FText::FromString(bAtDesk ? TEXT("主桌面") : TEXT("门口")))
                        .Font(FCoreStyle::GetDefaultFontStyle("Bold",17)).ColorAndOpacity(Cyan)]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)[Notes];
            if (!bPending)
            {
                FString Status;
                if (S.Vitals.Satiety <= D->HourlyCost.Satiety * 2) Status = TEXT("饱食不足  /  查看主桌面物资");
                else if (!S.DoorStock.IsEmpty()) Status = TEXT("门口有新配给");
                else if (!S.bBagOpen) Status = TEXT("门口有密封纸袋");
                else if (!S.PendingConsult.IsEmpty()) Status = S.PendingConsult;
                else if (PC->NewRecords) Status = FString::Printf(TEXT("笔记本   +%d"),PC->NewRecords);
                if (!Status.IsEmpty())
                    Scene->AddSlot().AutoWidth().VAlign(VAlign_Center).Padding(18,0,0,0)[Text(Status,14,Amber)];
            }
            const auto Strip = Tile(Scene,Ink,FMargin(20,5));
            Strip->SetVisibility(EVisibility::HitTestInvisible);
            Footer->AddSlot().FillWidth(1)[Strip];
        }
        else Footer->AddSlot().FillWidth(1)[SNullWidget::NullWidget];
        if (bPending)
        {
            const E Station = PC->EventStation();
            Footer->AddSlot().AutoWidth().Padding(8,0,0,0)
                [Button(FString(TEXT("处理待办   /   ")) + StationName(Station,true),[P=PC,Station]{P->OpenStation(Station);},true,true,15)];
        }
        Stack->AddSlot().VAlign(VAlign_Bottom).Padding(32,0,32,24)[SNew(SBox).HeightOverride(66)[Footer]];
    }
    Widget Layout()
    {
        auto Stack = SNew(SOverlay);
        if (Screen != E::Home)
        {
            if (S.Power.bBlackout)
            {
                auto Shade = Tile(SNullWidget::NullWidget,FLinearColor(.001f,.005f,.012f,PC->IsRoom() ? .18f : .55f),FMargin(0));
                Shade->SetVisibility(EVisibility::HitTestInvisible);
                Stack->AddSlot()[Shade];
            }
            const FString H = Hour(S.Hour) + TEXT("  /  ") + Hour(S.EndHour) + TEXT("    ") + FString(Memories[int32(S.Memory)]) +
                (Session->IsSandbox() ? TEXT("    ·    TEST") : TEXT(""));
            auto Header = SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Text(TEXT("11     /     ")+H,19,Amber,true)]
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(32,0,0,0)[Text(
                    S.Power.bBlackout ? TEXT("停电  /  终端离线") : S.Power.bWarning ? TEXT("电压失衡  /  下个整点停电") : TEXT("供电正常"),
                    17,S.Power.bBlackout ? Rust : S.Power.bWarning ? Amber : Cyan,true)]
                +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center).HAlign(HAlign_Right)
                    [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).StretchDirection(EStretchDirection::DownOnly)
                        [Meters(S,S.Vitals,D->Initial)]];
            if (PC->IsRoom())
            {
                if (Screen != E::Summary && Screen != E::Pause && Screen != E::Debug)
                    Header->AddSlot().AutoWidth().Padding(30,0,0,0)
                        [Button(TEXT("暂停   P"),[P=PC]{P->OpenStation(E::Pause);},false,!PC->bConfirm,14)];
                RoomControls(Stack);
            }
            else Header->AddSlot().AutoWidth().Padding(48,0,4,0)[Text(TEXT("P   暂停     F1   调试"),15,Muted)];
            Stack->AddSlot().VAlign(VAlign_Top).Padding(32,24,32,0)
                [Tile(Header,Ink,PC->IsRoom() ? FMargin(20,8,10,8) : FMargin(20,14))];
            if (!PC->IsRoom() && Screen != E::Summary)
            {
                auto Nav = SNew(SHorizontalBox);
                for (int32 I=1; I<=8; ++I)
                {
                    const E Station = I==8 ? E::Power : E(I);
                    FString Title = FString::Printf(TEXT("%02d   %s"),I,StationName(Station));
                    if (Station==PC->EventStation() || (Station==E::Supplies && (!S.bBagOpen || !S.DoorStock.IsEmpty())) ||
                        (Station==E::Power && S.Power.bWarning)) Title += TEXT("  ●");
                    if (Station==E::Notebook && PC->NewRecords) Title += FString::Printf(TEXT("  %d"), PC->NewRecords);
                    Nav->AddSlot().FillWidth(1).Padding(2,0)[Button(Title,[P=PC,Station]{P->OpenStation(Station);},
                        Screen == Station || (Station == E::Power && S.Power.bWarning), !PC->bConfirm,15)];
                }
                Stack->AddSlot().VAlign(VAlign_Bottom).Padding(30,0,30,24)[Tile(Nav,Ink,FMargin(9))];
            }
            if (!PC->IsRoom() && Screen != E::Summary && Screen != E::Debug && Screen != E::Board && Screen != E::Power)
            {
                auto Notice = SNew(SVerticalBox);
                Row(Notice,SNew(STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Bold",15)).ColorAndOpacity(Amber)
                    .Text_Lambda([P=PC]{
                        if (P->Screen != E::Desk) return FText::FromString(TEXT("右键返回桌面    /    数字键切换"));
                        if (!P->HoverZone.IsNone()) return FText::FromString(TEXT("左键切换位置"));
                        if (P->ActiveZone != "Desk" && P->Hover == E::Desk) return FText::FromString(TEXT("左键查看物件    /    右键返回桌面"));
                        if (P->Hover == E::Desk) return FText::FromString(TEXT("左键查看物件    /    移至边缘转头"));
                        return FText::FromString(FString(TEXT("查看    >    ")) + StationName(P->Hover));
                    }));
                Row(Notice,Text(PC->Feedback.Left(112),17,Bone),0);
                if (Screen == E::Desk && !PC->bConfirm)
                {
                    if (S.Vitals.Satiety <= D->HourlyCost.Satiety * 2)
                        Row(Notice,Text(TEXT("饱食即将耗尽，先去 6 补给架吃东西。"),15,Rust),0);
                    else if (S.Power.bBlackout)
                        Row(Notice,Text(S.bShowSanity ?
                            FString::Printf(TEXT("每小时理智 -%d。打开 8 配电箱调压即可复电。"),D->Power.DarkSanityCost) :
                            FString(TEXT("黑暗令人不安。打开 8 配电箱调压即可复电。")),15,Rust),0);
                    else if (!S.ActiveEvent.IsNone())
                        Row(Notice,Text(TEXT("待处理    /    ") + D->Event(S.ActiveEvent)->Title,15,Cyan),0);
                    else if (S.bBagOpen && !S.CorrectReports())
                        Row(Notice,Text(TEXT("2 核验    /    3 比对线索    /    4 举报    /    1 等待回信"),15,Cyan),0);
                }
                if (!S.PendingConsult.IsEmpty()) Row(Notice,Text(S.PendingConsult,15,Cyan),0);
                if (!Session->Issue().IsEmpty()) Row(Notice,Text(Session->Issue(),14,Rust),0);
                Stack->AddSlot().VAlign(VAlign_Bottom).HAlign(HAlign_Left).Padding(32,0,0,100)
                    [SNew(SBox).WidthOverride(720)[Tile(Notice,Ink,FMargin(20,14))]];
            }
        }
        if (!PC->bConfirm && (Screen == E::Board || Screen == E::Power))
        {
            Stack->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
                [Screen == E::Board ? BuildClueBoard(PC) : BuildPowerPanel(PC)];
        }
        else if (Screen != E::Desk || PC->bConfirm)
        {
            const bool Home = Screen == E::Home;
            Stack->AddSlot().HAlign(Home ? HAlign_Left : HAlign_Right).VAlign(VAlign_Center)
                .Padding(Home ? 78 : 30,0,32,0)
                [SNew(SBox).WidthOverride(Home ? 540 : 600).HeightOverride(Home ? (!PC->bInStudio && Session->CanResume() ? 760 : 666) : 672)[Panel()]];
        }
        return Stack;
    }
};
}

TSharedRef<SWidget> UOfficeView::RebuildWidget()
{
    // Keep the turn target at the viewport edge, even when the HUD is letterboxed.
    return SNew(SOverlay).Visibility(EVisibility::SelfHitTestInvisible)
        +SOverlay::Slot()
            [SNew(SScaleBox).Visibility(EVisibility::SelfHitTestInvisible).Stretch(EStretch::ScaleToFit)
                [SAssignNew(Root,SBox).WidthOverride(1600).HeightOverride(900)]]
        +SOverlay::Slot()
            [SAssignNew(TurnLayer,SBox).Visibility(EVisibility::SelfHitTestInvisible)];
}

void UOfficeView::NativeConstruct()
{
    Super::NativeConstruct();
    if (auto* PC = Cast<AOfficeController>(GetOwningPlayer()))
    {
        PC->OnDisplay.AddUniqueDynamic(this,&UOfficeView::Refresh);
    }
    Refresh();
}

void UOfficeView::NativeDestruct()
{
    if (auto* PC = Cast<AOfficeController>(GetOwningPlayer()))
    {
        PC->OnDisplay.RemoveDynamic(this,&UOfficeView::Refresh);
    }
    Super::NativeDestruct();
}

void UOfficeView::Refresh()
{
    auto* PC = Cast<AOfficeController>(GetOwningPlayer());
    if (!Root || !TurnLayer || !PC || !PC->Session) return;
    Root->SetContent(DeskUI::FPage(PC).Layout());
    if (!PC->IsRoomTurnVisible())
    {
        TurnLayer->SetContent(SNullWidget::NullWidget);
        return;
    }
    const FName ViewId=PC->ActiveZone;
    const auto* View=PC->RoomProfile ? PC->RoomProfile->FindView(ViewId) : nullptr;
    const auto Arrow=View ? View->Arrow : FRoomTurnArrow{};
    const int32 Direction=Arrow.IsRight(ViewId) ? 1 : -1;
    TurnLayer->SetContent(MakeRoomTurnArrow(Arrow,ViewId,
        FSimpleDelegate::CreateWeakLambda(PC,[PC,ViewId,Direction]{
            if (PC->ActiveZone==ViewId) PC->TurnRoom(Direction);
        })));
}

void UOfficeView::ReleaseSlateResources(bool bReleaseChildren)
{
    Super::ReleaseSlateResources(bReleaseChildren);
    Root.Reset();
    TurnLayer.Reset();
}
