#include "SAuthoringWorkbench.h"
#include "Model/EventPlan.h"
#include "Widgets/Layout/SScrollBox.h"

SAuthoringWorkbench::FWidget SAuthoringWorkbench::SeedInput()
{
    auto Field=TextInput(FString::FromInt(C.Seed),[this](FString Text){
        Text.TrimStartAndEndInline();
        int32 Seed=0;
        if (LexTryParseString(Seed,*Text) && FString::FromInt(Seed)==Text)
        {
            C.Seed=Seed;
            SeedHour=INDEX_NONE;
            C.ResetTrace();
        }
        else C.Message(TEXT("预览种子需为 32 位整数。"),true);
    });
    Field->SetTag("PreviewSeed");
    return Field;
}

void SAuthoringWorkbench::OpenSeedEvent(FName Id,FName Option)
{
    // Inspecting the current event must not change the branch, memory or existing playback.
    if (C.EventId!=Id || (!Option.IsNone() && C.OptionId!=Option))
        C.SelectEvent(Id,Option);
    SeedTab=Option.IsNone() ? ESeedTab::Event : ESeedTab::Option;
    SeedHour=INDEX_NONE;
    Columns[2]->SetScrollOffset(0);
    if (C.Page!=EWorkbenchPage::Seeds) Show(EWorkbenchPage::Seeds);
}

void SAuthoringWorkbench::SeedControls()
{
    const auto& Rules=C.Data()->EventRules;
    Title(0,TEXT("预览种子    /    事件与案件共用"));
    Add(0,SeedInput());
    Add(0,SNew(SHorizontalBox)
        +SHorizontalBox::Slot()[Button(TEXT("换一个种子"),[this]{C.Seed=int32(FGuid::NewGuid().A & MAX_int32); SeedHour=INDEX_NONE; C.ResetTrace();})]
        +SHorizontalBox::Slot()[Button(TEXT("恢复默认"),[this]{C.Seed=C.Data()->EventRules.FixedSeed; C.ResetTrace(); SeedHour=INDEX_NONE;})]);
    if (C.Page==EWorkbenchPage::Case) return;
    Title(0,TEXT("正式新局"));
    Add(0,Label(FString::Printf(TEXT("已配置的固定种子   %d"),Rules.FixedSeed)));
    Add(0,Button(TEXT("每局随机"),[this]{C.Edit([](auto& Data){Data.EventRules.bRandomSeed=true;});},Rules.bRandomSeed));
    Add(0,Button(TEXT("固定使用预览种子"),[this]{
        C.Edit([this](auto& Data){Data.EventRules.FixedSeed=C.Seed; Data.EventRules.bRandomSeed=false;});
    },!Rules.bRandomSeed && Rules.FixedSeed==C.Seed));
}

void SAuthoringWorkbench::RenderSeeds()
{
    SeedControls();
    const auto* D=C.Data();
    const auto& Rules=D->EventRules;
    Title(0,TEXT("随机名额    /    每段 1–5"));
    Add(0,Label(TEXT("时间段                  最少           最多"),9));
    for (int32 I=0;I<4 && Rules.Periods.IsValidIndex(I);++I)
    {
        auto Bounds=[this,I](bool bMin,int32 N){
            return Pick(FString::FromInt(N),{"1","2","3","4","5"},[this,I,bMin](FName Chosen){
                C.Edit([&](UShiftSettings& Data){
                    if (!Data.EventRules.Periods.IsValidIndex(I)) return;
                    auto& Row=Data.EventRules.Periods[I];
                    const int32 Value=FCString::Atoi(*Chosen.ToString());
                    if (bMin) {Row.Min=Value; Row.Max=FMath::Max(Value,Row.Max);}
                    else {Row.Max=Value; Row.Min=FMath::Min(Value,Row.Min);}
                });
            });
        };
        const auto& Row=Rules.Periods[I];
        Add(0,SNew(SHorizontalBox)
            +SHorizontalBox::Slot().VAlign(VAlign_Center)[Label(FString::Printf(TEXT("%02d – %02d"),I*6,I*6+5))]
            +SHorizontalBox::Slot().Padding(2,0)[Bounds(true,Row.Min)]
            +SHorizontalBox::Slot().Padding(2,0)[Bounds(false,Row.Max)]);
    }
    if (Rules.Periods.Num()!=4) Add(0,Button(TEXT("修复为四段"),[this]{
        C.Edit([](auto& Data){Data.EventRules.Periods.SetNum(4);});
    }));
    Title(0,TEXT("任务线    /    入池率"));
    const auto Issues=D->CheckRules();
    if (Issues.IsEmpty())
    {
        const auto Plan=FEventPlan::Build(*D,C.Seed);
        for (const auto& T:Rules.Threads)
        {
            const bool bIn=Plan.Threads.Contains(T.Id);
            Add(0,Button(FString::Printf(TEXT("%s   ·   %d%%   /   %s"),*T.Id.ToString(),T.Chance,bIn?TEXT("入池"):TEXT("未入池")),
                [this]{SeedTab=ESeedTab::Thread; Columns[2]->SetScrollOffset(0);},bIn));
        }
        if (Rules.Threads.IsEmpty()) Add(0,Label(TEXT("可在右栏新增任务线。")));
        Add(0,Label(TEXT("任务线是否入池在开局决定。入池后仍要满足每个事件的条件。")));
        if (!Plan.Hours.IsValidIndex(SeedHour))
        {
            SeedHour=Plan.Hours.IndexOfByPredicate([this](const FEventHour& H){
                return H.Fixed.Contains(C.EventId) || H.Candidates.Contains(C.EventId);
            });
            if (SeedHour==INDEX_NONE) SeedHour=0;
        }
        Title(1,FString::Printf(TEXT("24 小时事件计划     /     %d"),C.Seed));
        Add(1,Label(TEXT("点选整点看候选顺序。00 和 23 禁止随机事件，固定剧情和预约另算。")));
        for (int32 P=0;P<4;++P)
        {
            auto Row=SNew(SHorizontalBox);
            int32 Budget=0;
            for (int32 H=P*6; H<P*6+6 && Plan.Hours.IsValidIndex(H); ++H)
            {
                const auto& Hour=Plan.Hours[H];
                if (Hour.bRandomSlot) ++Budget;
                FString Type=Hour.bRandomSlot ? (Hour.Candidates.IsEmpty()?TEXT("空池"):TEXT("随机")) : TEXT("—");
                if (Hour.Fixed.Num()) Type=TEXT("固定");
                const bool bSelected=H==SeedHour;
                Row->AddSlot().Padding(2,1)[Button(FString::Printf(TEXT("%02d:00\n%s"),H,*Type),[this,H]{SeedHour=H;},bSelected)];
            }
            Add(1,SNew(SHorizontalBox)
                +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,6,0)
                    [Label(FString::Printf(TEXT("第 %d 段\n%d 名额"),P+1,Budget),9,true)]
                +SHorizontalBox::Slot()[Row]);
        }
        Title(1,FString::Printf(TEXT("%02d:00    /    依次检查，最多触发一项"),SeedHour));
        if (Plan.Hours.IsValidIndex(SeedHour))
        {
            const auto& Hour=Plan.Hours[SeedHour];
            auto Candidates=[this,D](const TArray<FName>& Ids,const TCHAR* Kind){
                for (int32 I=0;I<Ids.Num();++I)
                {
                    const FName Id=Ids[I];
                    const auto* E=D->Event(Id);
                    if (!E) continue;
                    Add(1,Button(FString::Printf(TEXT("%s  %d    ·    %s   /   %s"),Kind,I+1,*E->Title,*Id.ToString()),[this,Id]{
                        if (C.EventId!=Id) C.SelectEvent(Id);
                        SeedTab=ESeedTab::Event;
                        Columns[2]->SetScrollOffset(0);
                    },Id==C.EventId));
                }
            };
            Candidates(Hour.Fixed,TEXT("固定"));
            Candidates(Hour.Candidates,TEXT("随机"));
            if (Hour.Fixed.IsEmpty() && Hour.Candidates.IsEmpty())
                Add(1,Label(Hour.bRandomSlot ? TEXT("没有入选的候选事件，这个随机名额留空。") : TEXT("没有安排主事件。")));
        }
        Add(1,Label(TEXT("运行时根据已触发、排除、前置结果及当前数据过滤。查看实际发生的事件，请用「全天试跑」。"),9));
    }
    else
    {
        Title(1,TEXT("草稿尚不能生成计划"));
        for (const auto& Issue:Issues) Add(1,Label(Issue));
    }
    const auto* Event=D->Event(C.EventId);
    if (Event)
    {
        Title(1,TEXT("关联路径    /    ")+C.EventId.ToString());
        auto Link=[this](const FString& Prefix,FName Id,FName Option=NAME_None){
            if (Id.IsNone() || !C.Data()->Event(Id)) return;
            const FString Value=Id.ToString()+(Option.IsNone() ? FString() : TEXT("  /  ")+Option.ToString());
            Add(1,Button(Prefix+TEXT("    ")+Value,[this,Id,Option]{OpenSeedEvent(Id,Option);}));
        };
        Link(TEXT("前置  ←"),Event->Plan.RequireEvent,Event->Plan.RequireChoice);
        for (FName Id:Event->Plan.ExcludeEvents) Link(TEXT("触发时排除  ×"),Id);
        for (FName Id:D->Events->GetRowNames())
        {
            const auto& Child=D->Event(Id)->Plan;
            if (Child.RequireEvent==C.EventId)
                Link((Child.RequireChoice.IsNone()?TEXT("触发后"):Child.RequireChoice.ToString())+FString(TEXT("  →")),Id);
        }
        for (FName Id:Event->Choices)
        {
            const auto* O=D->Choice(Id);
            if (!O) continue;
            Link(FString::Printf(TEXT("%s  →  %02d:00 回访"),*Id.ToString(),O->FollowHour),O->FollowUp);
            for (FName Other:O->ExcludeEvents) Link(Id.ToString()+TEXT(" 成功排除  ×"),Other);
        }
        Add(1,Button(TEXT("编辑正文和选项   →"),[this]{bRoot=SeedTab!=ESeedTab::Option; Show(EWorkbenchPage::Flow);}));
    }
    RenderSeedInspector();
}

void SAuthoringWorkbench::RenderSeedInspector()
{
    auto Tabs=SNew(SHorizontalBox);
    const TCHAR* Names[]={TEXT("事件"),TEXT("选项"),TEXT("任务线"),TEXT("变量")};
    for (int32 I=0;I<UE_ARRAY_COUNT(Names);++I)
    {
        const auto Tab=ESeedTab(I);
        Tabs->AddSlot().Padding(1,0)[Button(Names[I],[this,Tab]{SeedTab=Tab; Columns[2]->SetScrollOffset(0);},SeedTab==Tab)];
    }
    Add(2,Tabs);
    const auto* D=C.Data();
    if (SeedTab==ESeedTab::Thread || SeedTab==ESeedTab::Variable)
    {
        if (SeedTab==ESeedTab::Thread)
        {
            Title(2,TEXT("任务线    /    入池率 0–100%"));
            Add(2,Label(TEXT("同一任务线的所有事件共用一次入池判断。在「事件」中把多行绑定到同一个任务线 ID。")));
            RenderFields(2,FEventScheduleRules::StaticStruct(),[](UShiftSettings& Data)->void*{return &Data.EventRules;});
        }
        else
        {
            Title(2,TEXT("事件变量    /    每局重置"));
            Add(2,Label(TEXT("布尔值填 true 或 false，枚举初始值须出现在可选值中。数值变化在上下限处截断。修改 ID 后请同步更新引用。")));
            RenderForm(2,"Settings",NAME_None);
        }
        return;
    }
    const auto* Event=D->Event(C.EventId);
    Title(2,TEXT("选择事件   /   含未入池事件"));
    auto Keys=D->Events->GetRowNames();
    Keys.Sort(FNameLexicalLess());
    Add(2,Pick(Event?C.EventId.ToString()+TEXT("    ")+Event->Title:TEXT("选择事件"),Keys,[this](FName Id){
        const auto Tab=SeedTab;
        OpenSeedEvent(Id);
        SeedTab=Tab;
    },"Events"));
    if (!Event) return;
    if (SeedTab==ESeedTab::Option)
    {
        if (!Event->Choices.Num()) {Add(2,Label(TEXT("此事件没有选项，请先在事件流程中添加分支。"))); return;}
        Add(2,Pick(ReferenceLabel("Options",C.OptionId),Event->Choices,[this](FName Id){C.SelectEvent(C.EventId,Id);},"Options"));
        Add(2,Label(TEXT("选项成功后执行，失败时跳过。其他事件复用此选项时也会执行相同结果。")));
        RenderForm(2,"Options",C.OptionId);
        return;
    }
    Title(2,TEXT("可触发时间段    /    多选"));
    auto Periods=SNew(SHorizontalBox);
    for (int32 I=1;I<=4;++I)
    {
        Periods->AddSlot().Padding(1,0)[Button(FString::Printf(TEXT("第 %d 段"),I),[this,I,Id=C.EventId]{
            C.Edit([&](UShiftSettings& Data){
                if (auto* Row=Data.Events->FindRow<FDeskEventRow>(Id,TEXT("Period")))
                {
                    auto& List=Row->Plan.Periods;
                    if (!List.Remove(I)) {List.Add(I); List.Sort();}
                }
            });
        },Event->Plan.Periods.Contains(I))];
    }
    Add(2,Periods);
    Add(2,Label(Event->IsRandom() ? TEXT("已选择时段，忽略固定时刻。清空时段恢复固定或回访。") :
        Event->IsCallback()?TEXT("回访由原选项预约。可配置到期时的变量变化与排除。"):
        FString::Printf(TEXT("未选时段，沿用 %02d:00 固定触发。"),Event->Hour),9));
    RenderForm(2,"Events",C.EventId);
}
