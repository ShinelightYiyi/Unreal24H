#include "SAuthoringWorkbench.h"
#include "Misc/MessageDialog.h"
#include "Widgets/Layout/SScrollBox.h"

void SAuthoringWorkbench::RenderLibrary()
{
    const auto* D=C.Data();
    const auto Section=C.LibrarySection;
    Title(0,TEXT("基础配置"));
    const TPair<FName,FString> Groups[]={
        {"Survival",TEXT("生存与读数")},{"Items",TEXT("物资与设备")},{"Investigation",TEXT("调查与举报")},
        {"Actions",TEXT("基础行动")},{"Quiz",TEXT("演播室抢答")},{"Power",TEXT("电力与调压")},{"Shift",TEXT("班次与存档")}
    };
    FString Heading;
    for (const auto& Entry:Groups)
    {
        if (Section==Entry.Key) Heading=Entry.Value;
        Add(0,Button(Entry.Value,[this,Kind=Entry.Key]{
            C.SelectLibrary(Kind);
            bResetScroll=true;
        },Section==Entry.Key));
    }
    Title(0,TEXT("案件与事件"));
    Add(0,Button(TEXT("人物与场景  →"),[this]{CaseTab=ECaseTab::Matrix; Show(EWorkbenchPage::CaseSeeds);}));
    Add(0,Label(TEXT("按种子生成。配置姓名池、要素、间谍条件和公开顺序。"),9));
    Add(0,Button(TEXT("地点关键词与行为  →"),[this]{CaseTab=ECaseTab::Activities; Show(EWorkbenchPage::CaseSeeds);}));
    Add(0,Button(TEXT("预览案件关系  →"),[this]{OpenCase();}));
    Add(0,Button(TEXT("事件与选项  →"),[this]{bRoot=true; Show(EWorkbenchPage::Flow);}));
    Add(0,Button(TEXT("触发条件与变量  →"),[this]{OpenSeedEvent(C.EventId);}));

    if (Section=="Items" || Section=="Actions")
    {
        const bool bItems=Section=="Items";
        const auto Rows=C.LibraryRows();
        Title(1,FString::Printf(TEXT("%s    /    %d"),*Heading,Rows.Num()));
        if (!bItems) Add(1,Label(TEXT("分支行动随选项一起编辑。请前往「事件与选项」选择分支。"),9));
        for (FName Id:Rows)
        {
            const auto* A=bItems ? nullptr : D->Action(Id);
            const auto* Item=bItems ? D->Item(Id) : nullptr;
            const FString Detail=bItems ? (Item->IsPassive() ? TEXT("持有") : TEXT("使用")) :
                (!A->HasValidDuration() ? TEXT("检查耗时") : A->Hours ? TEXT("1 小时") : TEXT("即时"));
            Add(1,Button((bItems ? Item->Label : A->Label)+TEXT("    /    ")+Detail+TEXT("    ·    ")+Id.ToString(),
                [this,Section,Id]{C.SelectLibrary(Section,Id); Columns[2]->SetScrollOffset(0);},Id==C.LibraryRow));
        }
        const FName Id=C.LibraryRow;
        if (Id.IsNone()) return;
        if (bItems)
        {
            Title(1,TEXT("新增物资"));
            Add(1,Label(TEXT("从所选物资复制。新物资的开局和袋中数量均为 0。"),9));
            CopyControls(1,TEXT("复制当前物资"),[this,Id](FName NewId){if (C.CopyContent("Items",Id,NewId)) Columns[2]->SetScrollOffset(0);});
            const auto& Item=*D->Item(Id);
            Title(2,Item.Label+TEXT("  /  ")+Id.ToString());
            Add(2,Label(Item.IsPassive() ? (Item.Restore.IsZero() ?
                TEXT("随身持有时生效。取消两项读数效果即可配置使用后恢复值。") :
                TEXT("持有型设备不能同时恢复资源。请清零恢复值或取消持有效果。")) :
                TEXT("消耗后恢复资源。改成持有型设备前，请先清零恢复值。"),9));
        }
        else
        {
            const auto& A=*D->Action(Id);
            Title(2,A.Label+TEXT("  /  ")+Id.ToString());
            Add(2,Label(!A.HasValidDuration() ? TEXT("耗时与机制冲突，请修正。") :
                A.Hours ? TEXT("固定消耗 1 小时，结算整点消耗。") : TEXT("即时操作，不推进时钟。"),10,true));
            if (C.FixedFreeAction(Id)) Add(2,Label(TEXT("这项操作必须始终可用，没有额外消耗、记忆或信任要求。")));
        }
        RenderForm(2,Section,Id);
        if (bItems) References(2,Section,Id);
        return;
    }

    Title(1,Heading);
    RenderFields(1,UShiftSettings::StaticClass(),[](UShiftSettings& Data)->void*{return &Data;},Section);
    if (Section=="Survival")
    {
        Title(2,TEXT("生存资源    /    满值开局"));
        Add(2,Label(FString::Printf(TEXT("饱食  %.1f    /    每小时 −%.1f\n水分  %.1f    /    每小时 −%.1f"),
            D->Initial.Satiety,D->HourlyCost.Satiety,D->Initial.Water,D->HourlyCost.Water),11,true));
        Add(2,Label(TEXT("食水以半格为单位，开局值同时限制补给后的最高值。即时操作不扣整点消耗。额外损耗可在事件或行动中配置。")));
        Title(2,TEXT("持有即显示    /    点击编辑物资"));
        Add(2,Label(TEXT("未勾选的读数默认隐藏。对应道具进入随身库存后显示，尚未拆袋或领取的物资不生效。")));
        for (FName Id : D->Items->GetRowNames())
        {
            const auto* Item=D->Item(Id);
            if (!Item || !Item->IsPassive()) continue;
            FString Target=Item->bRevealSanity ? TEXT("理智") : TEXT("");
            if (Item->bRevealTrust) Target+=Target.IsEmpty() ? TEXT("政府信任") : TEXT("、政府信任");
            Add(2,Button(Item->Label+TEXT("    →    ")+Target,[this,Id]{
                C.SelectLibrary("Items",Id);
                bResetScroll=true;
            }));
        }
    }
    else if (Section=="Power")
    {
        Title(2,TEXT("配电与案件分别设置"));
        Add(2,Label(TEXT("配电种子只控制电压变化。事件与案件共用的轮次种子在「种子调度」中设置。")));
        Add(2,Label(TEXT("调整额定电压或步长后，请同步检查抢答题面与正确答案。极低理智阈值也会影响事件判定。")));
    }
    else if (Section=="Investigation")
    {
        Title(2,TEXT("风险与奖励"));
        Add(2,Label(TEXT("理智失败概率只影响开启理智风险的选项。极低理智阈值与电压误读共用，在「电力与调压」修改。")));
        Add(2,Label(TEXT("匹配理智奖励只在首次正确关联时发放。举报奖励从物资与设备中选择。")));
    }
    else if (Section=="Quiz")
    {
        Title(2,TEXT("答案与奖品"));
        Add(2,Label(TEXT("第一项的序号为 0。调整答案顺序时请同步检查正确序号。奖品从物资与设备中选择。隔离试跑会跳过抢答。")));
    }
    else
    {
        Title(2,TEXT("兼容性提醒"));
        Add(2,Label(TEXT("修改交班时刻后，请检查固定事件和回访时间。修改规则版本可能导致旧班次无法恢复，请先备份存档。")));
    }
}

void SAuthoringWorkbench::RenderSimulation()
{
    RenderEventList();
    Title(1,TEXT("试跑设置   /   ")+C.EventId.ToString());
    const auto* Event=C.Data()->Event(C.EventId);
    if (!Event || Event->IsCallback())
    {
        Add(1,Label(TEXT("回访由原选项预约，请选择来源事件后试跑。")));
        if (Event) References(1,"Events",C.EventId);
        return;
    }
    for (FName Id : Event->Choices)
    {
        const auto* O=C.Data()->Choice(Id);
        const auto* A=O ? C.Data()->Action(O->Action) : nullptr;
        Add(1,Button(Id.ToString()+(A?TEXT("    /    ")+A->Label:FString()),[this,Id]{C.SelectEvent(C.EventId,Id);},C.OptionId==Id));
    }
    Title(1,TEXT("记忆与路线"));
    Add(1,SNew(SHorizontalBox)
        +SHorizontalBox::Slot()[Button(TEXT("无记忆"),[this]{C.Memory=EShiftMemory::None; C.ResetTrace();},C.Memory==EShiftMemory::None)]
        +SHorizontalBox::Slot()[Button(TEXT("工人"),[this]{C.Memory=EShiftMemory::Worker; C.ResetTrace();},C.Memory==EShiftMemory::Worker)]
        +SHorizontalBox::Slot()[Button(TEXT("终端熟练工"),[this]{C.Memory=EShiftMemory::Operator; C.ResetTrace();},C.Memory==EShiftMemory::Operator)]);
    Add(1,Label(TEXT("预览种子 · 事件与案件共用")));
    Add(1,SeedInput());
    Add(1,Button(TEXT("查看本种子的候选顺序  →"),[this]{OpenSeedEvent(C.EventId);}));
    Add(1,Label(TEXT("目标时理智   /   -1 保留自然值，0 至 100 人工覆盖")));
    Add(1,TextInput(FString::FromInt(C.Sanity),[this](FString V){
        int32 Value=0;
        if (LexTryParseString(Value,*V) && FString::FromInt(Value)==V && FMath::IsWithinInclusive(Value,-1,100))
        { C.Sanity=Value; C.ResetTrace(); }
        else C.Message(TEXT("理智需为 -1 或 0 至 100 的整数。"),true);
    }));
    Add(1,SNew(SHorizontalBox)
        +SHorizontalBox::Slot()[Button(C.bFullDay ? TEXT("全天 · 24 小时") : TEXT("短班 · 配置时长"),[this]{C.bFullDay=!C.bFullDay; C.ResetTrace();},C.bFullDay)]
        +SHorizontalBox::Slot()[Button(C.bBlackout ? TEXT("断电路线") : TEXT("自动调压"),[this]{C.bBlackout=!C.bBlackout; C.ResetTrace();},C.bBlackout)]);
    Add(1,Button(TEXT("运行草稿   →"),[this]{C.Simulate(); Columns[2]->SetScrollOffset(0);},true));
    Add(1,Button(TEXT("逐时查看玩家所见"),[this]{if(C.PlayerPreview()) bResetScroll=true;},false,!C.Playback.Frames.IsEmpty()));
    Add(1,Label(TEXT("从 00:00 开始，跳过抢答，自动开袋和补给，等待前有可用咨询名额时自动核验一条疑似情报。断电路线在目标时刻前不调压。受阻时自动走免费出口。")));
    Title(2,TEXT("执行记录    /    作者真值"));
    Add(2,Label(TEXT("括号标记玩家能否看到该读数。用「逐时查看玩家所见」检查实际披露内容。"),9));
    Add(2,Label(C.Trace.IsEmpty() ? TEXT("选择事件与分支，点击运行草稿。结果仅保存在当前工作台。") : C.Trace));
}

void SAuthoringWorkbench::RenderReview()
{
    const auto Errors=C.Problems();
    const auto Diff=C.Draft.Diff();
    Title(0,TEXT("正式资产"));
    Add(0,Label(TEXT("DA_GameSettings、四张表与 DA_RoomProfile。只保存有差异的资产。应用前请结束 PIE，关闭原资产的编辑窗口。")));
    Add(0,Button(TEXT("应用并保存…"),[this]{
        if (FMessageDialog::Open(EAppMsgType::YesNo,FText::FromString(
            TEXT("确认将以下草稿写入正式 UE 资产？\n\n")+FString::Join(C.Draft.Diff(),TEXT("\n")).Left(900)))==EAppReturnType::Yes)
            C.Save();
    },true,Errors.IsEmpty()&&!Diff.IsEmpty()));
    Add(0,Button(TEXT("放弃草稿并重读…"),[this]{
        if (!C.Draft.IsDirty() || FMessageDialog::Open(EAppMsgType::YesNo,FText::FromString(
            TEXT("放弃所有草稿修改并从当前 UE 资产重新读取？")))==EAppReturnType::Yes) C.Reload();
    }));
    Title(0,TEXT("作者资料"));
    Add(0,Button(TEXT("导出只读快照"),[this]{C.Export();},false,Errors.IsEmpty()));
    Add(0,Label(TEXT("覆盖 Saved/Authoring/Draft.json。包含案件答案，不用于导入或玩家发布。")));
    Title(1,FString::Printf(TEXT("草稿差异   /   %d"),Diff.Num()));
    if (Diff.IsEmpty()) Add(1,Label(TEXT("与加载时一致。可前往「事件流程」尝试「练习 · 改到 05:00」。")));
    for (const auto& Line : Diff) Add(1,Label(Line,11));
    Title(2,FString::Printf(TEXT("配置问题   /   %d"),Errors.Num()));
    if (Errors.IsEmpty()) Add(2,Label(TEXT("规则校验通过。保存前请试跑受影响的路线，确认时刻、资源与奖励。")));
    for (const auto& Line : Errors) Add(2,Label(Line,11));
    const auto Graph=AuthoringCase::Build(*C.Data(),C.Seed);
    Title(2,FString::Printf(TEXT("案件提醒   /   %d"),Graph.Warnings.Num()));
    for (const auto& Line : Graph.Warnings) Add(2,Label(Line));
    Add(2,Button(TEXT("返回案件关系"),[this]{C.Case.bPlayer=false;Show(EWorkbenchPage::Case);}));
    Add(2,Button(TEXT("前往隔离试跑"),[this]{Show(EWorkbenchPage::Simulate);}));
}
