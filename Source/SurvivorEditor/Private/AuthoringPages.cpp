#include "SAuthoringWorkbench.h"
#include "Misc/MessageDialog.h"
#include "Widgets/Layout/SScrollBox.h"

void SAuthoringWorkbench::RenderLibrary()
{
    Title(0,TEXT("玩法数据"));
    const TPair<FName,FString> Kinds[]={
        {"Settings",TEXT("全局配置与抢答")},{"Items",TEXT("物资")},{"Characters",TEXT("人物")},
        {"Clues",TEXT("线索")},{"Actions",TEXT("行动")},{"Options",TEXT("选项")},{"Events",TEXT("事件")}
    };
    for (const auto& Entry : Kinds)
    {
        Add(0,Button(Entry.Value+TEXT("   /   ")+Entry.Key.ToString(),[this,Kind=Entry.Key]{
            C.SelectTable(Kind);
            bResetScroll=true;
        },C.TableId==Entry.Key));
    }
    Add(0,Button(TEXT("打开正式资产  ↗"),[this]{OpenAsset(C.TableId);}));
    Add(0,Button(TEXT("种子调度与变量  →"),[this]{
        if (C.TableId=="Events") OpenSeedEvent(C.RowId);
        else {SeedTab=ESeedTab::Variable; Show(EWorkbenchPage::Seeds);}
    }));
    Add(0,Label(TEXT("仅供作者查看，含人物身份和证据归属。正式资产独立于草稿，避免同时编辑。")));
    const auto* D=C.Data();
    const UDataTable* Table=C.Table(*D,C.TableId);
    if (!Table)
    {
        Title(1,TEXT("DA_GameSettings"));
        RenderForm(1,"Settings",NAME_None);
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
                C.SelectTable("Items",Id);
                bResetScroll=true;
            }));
        }
        Add(2,Label(TEXT("物资可通过开局、纸袋、抢答、举报或事件与选项的 GrantItem 发放。在「演绎」选择「资源进入区间」可绑定间接反馈。")));
        Title(2,TEXT("配置说明"));
        Add(2,Label(TEXT("每一项即时写入草稿。多行文字按 Shift + Enter 换行，按 Enter 或移开焦点确认。")));
        Add(2,Label(TEXT("修改时长前检查整点事件与回访。移除例行材料会让后续时刻前移，保留空位请选 None。")));
        Add(2,Label(TEXT("更改电压规则后请同步题面、答案与正确序号。试跑跳过抢答。")));
        Add(2,Label(TEXT("修改存档规则版本可能导致旧班次无法恢复。请单独备份存档并用新班次测试。")));
        return;
    }
    auto Rows=Table->GetRowNames();
    Rows.Sort(FNameLexicalLess());
    Title(1,FString::Printf(TEXT("%s    /    %d"),*C.TableId.ToString(),Rows.Num()));
    for (FName Id : Rows)
    {
        FString Text=Id.ToString();
        if (C.TableId=="Options")
        {
            if (auto* A=D->Action(D->Choice(Id)->Action)) Text+=TEXT("    ")+A->Label;
        }
        else
        {
            const FName Key=C.TableId=="Events" ? "Title" : "Label";
            const auto* P=FindFProperty<FStrProperty>(Table->GetRowStruct(),Key);
            if (P) Text+=TEXT("    ")+P->GetPropertyValue_InContainer(Table->FindRowUnchecked(Id));
        }
        Add(1,Button(Text,[this,Id]{C.SelectTable(C.TableId,Id); Columns[2]->SetScrollOffset(0);},Id==C.RowId));
    }
    if (C.RowId.IsNone()) return;
    if (C.TableId=="Events" || C.TableId=="Clues" || C.TableId=="Characters")
        Add(0,Button(TEXT("查看案件关系  →"),[this]{OpenCase(C.TableId,C.RowId);}));
    if (C.TableId=="Items" || C.TableId=="Characters" || C.TableId=="Clues")
        CopyControls(0,TEXT("复制所选内容"),[this](FName Id){C.CopyContent(Id);});
    if (C.TableId=="Events")
        Add(0,Button(TEXT("编辑分支关系"),[this]{C.SelectEvent(C.RowId); bRoot=true; Show(EWorkbenchPage::Flow);}));
    Title(2,C.RowId.ToString());
    if (C.TableId=="Items")
        Add(2,Label(TEXT("勾选任意持有效果后，该物资不能主动使用。请将恢复值全部设为 0。初始值和袋中数量填整数。")));
    RenderForm(2,C.TableId,C.RowId);
    References(2,C.TableId,C.RowId);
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
    Add(1,Label(TEXT("从 00:00 开始，跳过抢答，自动开袋和补给。断电路线在目标时刻前不调压。受阻时自动走免费出口。")));
    Title(2,TEXT("执行记录    /    作者真值"));
    Add(2,Label(TEXT("括号标记玩家能否看到该读数。用「逐时查看玩家所见」检查实际披露内容。"),9));
    Add(2,Label(C.Trace.IsEmpty() ? TEXT("选择事件与分支，点击运行草稿。结果仅保存在当前工作台。") : C.Trace));
}

void SAuthoringWorkbench::RenderReview()
{
    const auto Errors=C.Problems();
    const auto Diff=C.Draft.Diff();
    Title(0,TEXT("正式资产"));
    Add(0,Label(TEXT("DA_GameSettings、六张表与 DA_RoomProfile。只保存有差异的资产。应用前请结束 PIE，关闭原资产的编辑窗口。")));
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
    if (Diff.IsEmpty()) Add(1,Label(TEXT("与加载时一致。可先点击顶部「练习 · 改到 05:00」。")));
    for (const auto& Line : Diff) Add(1,Label(Line,11));
    Title(2,FString::Printf(TEXT("配置问题   /   %d"),Errors.Num()));
    if (Errors.IsEmpty()) Add(2,Label(TEXT("规则校验通过。保存前请试跑受影响的路线，确认时刻、资源与奖励。")));
    for (const auto& Line : Errors) Add(2,Label(Line,11));
    const auto Graph=AuthoringCase::Build(*C.Data());
    Title(2,FString::Printf(TEXT("案件提醒   /   %d"),Graph.Warnings.Num()));
    for (const auto& Line : Graph.Warnings) Add(2,Label(Line));
    Add(2,Button(TEXT("返回案件关系"),[this]{C.Case.bPlayer=false;Show(EWorkbenchPage::Case);}));
    Add(2,Button(TEXT("前往隔离试跑"),[this]{Show(EWorkbenchPage::Simulate);}));
}
