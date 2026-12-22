#include "SAuthoringWorkbench.h"
#include "AuthoringSnapshot.h"
#include "Widgets/Input/SCheckBox.h"
#include "UObject/EnumProperty.h"
#include "UObject/UnrealType.h"

namespace
{
    FString Caption(const FProperty* Property)
    {
        if (Property->GetOwnerStruct()==FCaseGate::StaticStruct() && Property->GetFName()=="Hour")
            return TEXT("最早公开整点  0–23    /    Hour");
        if (Property->GetOwnerStruct()==FCaseActivity::StaticStruct() && Property->GetFName()=="Action")
            return TEXT("行为描述    /    Action");
        static const TMap<FName,FString> Names = {
            {"People",TEXT("场景人数")},{"Spies",TEXT("间谍人数")},{"TraitCount",TEXT("每人要素数")},
            {"LeadInterval",TEXT("情报间隔 · 小时，0 同时发")},{"RandomCount",TEXT("随机抽取特征数")},{"Gate",TEXT("公开条件")},{"Slot",TEXT("人物序号 · 从 1 起")},
            {"Appearances",TEXT("另设人物公开条件")},{"RequireSolved",TEXT("需先查获该场景全部间谍")},
            {"Group",TEXT("互斥类别 ID")},{"Limit",TEXT("每场景人数上限 · 0 不限")},
            {"Requires",TEXT("同时需要的要素")},{"Excludes",TEXT("不能共存的要素")},
            {"Label",TEXT("显示名称")},{"Title",TEXT("标题")},{"Message",TEXT("事件正文")},
            {"Hour",TEXT("触发时刻 · 回访填 -1")},{"Priority",TEXT("优先级")},{"Chance",TEXT("概率 %")},
            {"RequireClue",TEXT("需要线索")},{"LeadScene",TEXT("提前发一条情报 · 地点")},
            {"Place",TEXT("内部地点")},{"Keyword",TEXT("地点关键词")},{"Trait",TEXT("关联人物要素")},
            {"LeadCount",TEXT("情报总数")},{"SuspectPercent",TEXT("疑似概率 %")},{"FalsePercent",TEXT("疑似误报概率 %")},
            {"GrantItem",TEXT("发放物资 ×1")},{"TriggerCost",TEXT("触发时额外扣除")},
            {"Action",TEXT("使用行动")},{"Warning",TEXT("选择前提示")},{"bSanityRisk",TEXT("理智风险")},
            {"bNeedsPower",TEXT("需要供电")},{"FailureText",TEXT("失败反馈")},{"Result",TEXT("成功反馈")},
            {"FollowUp",TEXT("回访事件")},{"FollowHour",TEXT("回访时刻")},
            {"Hours",TEXT("耗时 · 小时")},{"MinTrust",TEXT("最低信任")},{"Cost",TEXT("额外消耗")},
            {"Memory",TEXT("记忆")},{"Initial",TEXT("初始值")},
            {"InBag",TEXT("袋中数量")},{"Restore",TEXT("使用后恢复")},{"Satiety",TEXT("饱食")},
            {"bRevealSanity",TEXT("持有时显示理智")},{"bRevealTrust",TEXT("持有时显示政府信任")},
            {"bShowSanityByDefault",TEXT("无需道具显示理智")},{"bShowTrustByDefault",TEXT("无需道具显示政府信任")},
            {"Water",TEXT("水分")},{"Sanity",TEXT("理智")},{"Trust",TEXT("政府信任")},
            {"Quiz",TEXT("演播室抢答")},{"Seconds",TEXT("倒计时 · 秒")},{"Prompt",TEXT("题面")},
            {"Answers",TEXT("答案列表")},{"CorrectIndex",TEXT("正确序号 · 从 0 起")},{"Prize",TEXT("奖品")},
            {"EndHour",TEXT("短班交班时刻")},{"Seed",TEXT("配电种子")},{"RulesVersion",TEXT("存档规则版本")},
            {"HourlyCost",TEXT("每小时消耗")},{"DryBelow",TEXT("缺水阈值")},{"RestSanity",TEXT("休息恢复理智")},
            {"Power",TEXT("供电")},{"CriticalSanity",TEXT("极低理智阈值")},{"DarkSanityCost",TEXT("黑暗理智消耗")},
            {"NominalVolts",TEXT("额定电压")},{"StepVolts",TEXT("电压步长")},{"MatchSanity",TEXT("首次匹配理智奖励")},
            {"LowSanity",TEXT("低理智阈值")},{"LowFailPercent",TEXT("低理智失败 %")},{"CriticalFailPercent",TEXT("极低理智失败 %")},
            {"LowTrust",TEXT("低信任阈值")},{"CorrectTrust",TEXT("正确举报信任变化")},
            {"WrongTrust",TEXT("错误举报信任变化")},{"RewardItem",TEXT("举报奖励")},
            {"Plan",TEXT("触发关系")},{"Thread",TEXT("所属任务线")},{"Threads",TEXT("任务线列表")},
            {"RequireEvent",TEXT("前置事件")},{"RequireChoice",TEXT("指定前置成功选项")},
            {"ExcludeEvents",TEXT("本轮排除事件")},{"StoryVariables",TEXT("自定义变量")},
            {"Conditions",TEXT("前置数据条件")},{"bAnyCondition",TEXT("满足任意条件即可")},
            {"Changes",TEXT("修改变量")},{"Source",TEXT("判断对象")},{"Key",TEXT("对象 ID")},
            {"Compare",TEXT("比较")},{"Value",TEXT("数值或内容")},{"Op",TEXT("操作")},
            {"Choices",TEXT("枚举可选值")},{"Min",TEXT("最小值")},{"Max",TEXT("最大值")},{"Type",TEXT("变量类型")}
        };
        const auto* Name = Names.Find(Property->GetFName());
        return Name ? *Name+TEXT("   /   ")+Property->GetName() : Property->GetName();
    }

    FString StoryLabel(const FString& Id)
    {
        static const TMap<FString,FString> Labels={
            {TEXT("Boolean"),TEXT("布尔")},{TEXT("Integer"),TEXT("整数")},{TEXT("Decimal"),TEXT("小数")},
            {TEXT("Enum"),TEXT("枚举")},{TEXT("Text"),TEXT("文本")},{TEXT("Variable"),TEXT("事件变量")},
            {TEXT("Satiety"),TEXT("饱食")},{TEXT("Water"),TEXT("水分")},{TEXT("Sanity"),TEXT("理智")},
            {TEXT("Trust"),TEXT("政府信任")},{TEXT("Stock"),TEXT("库存数量")},{TEXT("Clue"),TEXT("已获线索")},
            {TEXT("Power"),TEXT("正常供电")},{TEXT("Equal"),TEXT("等于")},{TEXT("NotEqual"),TEXT("不等于")},
            {TEXT("Less"),TEXT("小于")},{TEXT("LessEqual"),TEXT("小于等于")},{TEXT("Greater"),TEXT("大于")},
            {TEXT("GreaterEqual"),TEXT("大于等于")},{TEXT("Set"),TEXT("设为")},{TEXT("Add"),TEXT("增加")},{TEXT("Subtract"),TEXT("减少")}
        };
        if (const auto* Label=Labels.Find(Id)) return *Label+TEXT("  /  ")+Id;
        return Id;
    }

}

void SAuthoringWorkbench::RenderForm(int32 Column,FName Table,FName Row)
{
    if (Table=="Settings")
    {
        RenderFields(Column,UShiftSettings::StaticClass(),[](UShiftSettings& Data)->void*{return &Data;});
        return;
    }
    const auto* DT = C.Table(*C.Data(),Table);
    if (!DT || !DT->GetRowMap().Contains(Row)) return;
    RenderFields(Column,DT->GetRowStruct(),[Table,Row](UShiftSettings& Data)->void*{
        return FAuthoringController::Table(Data,Table)->FindRowUnchecked(Row);
    });
}

// Resolve the same path in the new draft on commit. Never capture a row address.
void SAuthoringWorkbench::RenderFields(int32 Column,const UStruct* Type,const FLookup& Resolve,FName Group)
{
    TArray<const FProperty*> Fields;
    for (TFieldIterator<FProperty> It(Type,EFieldIterationFlags::None); It; ++It)
    {
        const FProperty* P=*It;
        if (!P->HasAnyPropertyFlags(CPF_Edit) || P->IsA<FObjectPropertyBase>()) continue;
        const auto Key=P->GetFName();
        const bool bSeeds=C.Page==EWorkbenchPage::Seeds;
        if (Type==UShiftSettings::StaticClass() && (bSeeds ? Key!="StoryVariables" : C.SettingsSection(Key)!=Group)) continue;
        if (Type==FSupplyRow::StaticStruct() && Key=="Restore")
        {
            const auto* Item=static_cast<const FSupplyRow*>(Resolve(*C.Draft.Get()));
            if (Item && Item->IsPassive() && Item->Restore.IsZero()) continue;
        }
        if (Type==FDeskActionRow::StaticStruct())
        {
            const auto* Action=static_cast<const FDeskActionRow*>(Resolve(*C.Draft.Get()));
            if (!Action || Key=="Verb") continue;
            if (Key=="Hours" && Action->Verb!=EDeskVerb::Option && Action->HasValidDuration()) continue;
            if (C.Page==EWorkbenchPage::Library && Key!="Label" && Key!="Hours" && C.FixedFreeAction(C.LibraryRow)) continue;
        }
        if (Type==FCaseSceneRule::StaticStruct())
        {
            if (Key=="Allowed" || Key=="Fixed" || Key=="Pool" || Key=="Activities") continue;
            const bool bActivity=Key=="LeadCount" || Key=="LeadInterval" || Key=="SuspectPercent" || Key=="FalsePercent";
            if ((Group=="Activities")!=bActivity) continue;
            if ((Group=="Reveal")!=(Key=="Gate" || Key=="Appearances")) continue;
        }
        if (Type==FEventScheduleRules::StaticStruct() && Key!="Threads") continue;
        if (Type==FDeskEventRow::StaticStruct() || Type==FDeskChoiceRow::StaticStruct())
        {
            if (Key=="Choices") continue;
            const bool bRelated=Key=="Plan" || Key=="ExcludeEvents" || Key=="Conditions" || Key=="Changes" || Key=="bAnyCondition";
            if (bSeeds!=bRelated) continue;
            if (Type==FDeskEventRow::StaticStruct())
            {
                const auto* E=static_cast<const FDeskEventRow*>(Resolve(*C.Draft.Get()));
                if (!E || (Key=="Hour" && E->IsRandom())) continue;
                if (E->IsCallback() && (Key=="Priority" ||
                    (Key=="Chance" && FMath::IsWithinInclusive(E->Chance,0,100)) ||
                    (Key=="RequireClue" && E->RequireClue.IsNone()) ||
                    ((Key=="Conditions" || Key=="bAnyCondition") && E->Conditions.IsEmpty()))) continue;
            }
            else
            {
                const auto* O=static_cast<const FDeskChoiceRow*>(Resolve(*C.Draft.Get()));
                if (!O || (Key=="FailureText" && !O->bSanityRisk) || (Key=="FollowHour" && O->FollowUp.IsNone())) continue;
            }
        }
        if (Type==FEventPlacement::StaticStruct())
        {
            if (Key=="Periods") continue;
            const auto* E=C.Data()->Event(C.EventId);
            if (!E) continue;
            if (Key=="RequireChoice" && E->Plan.RequireEvent.IsNone() && E->Plan.RequireChoice.IsNone()) continue;
            if (E->IsCallback() && ((Key=="Thread" && E->Plan.Thread.IsNone()) ||
                (Key=="RequireEvent" && E->Plan.RequireEvent.IsNone()) ||
                (Key=="RequireChoice" && E->Plan.RequireChoice.IsNone()))) continue;
        }
        if (Type==FStoryVariable::StaticStruct())
        {
            const auto* V=static_cast<const FStoryVariable*>(Resolve(*C.Draft.Get()));
            if (!V || (Key=="Choices" && V->Type!=EStoryType::Enum)) continue;
            if ((Key=="Min" || Key=="Max") && V->Type!=EStoryType::Integer && V->Type!=EStoryType::Decimal) continue;
        }
        if (Type==FStoryCondition::StaticStruct() && Key=="Key")
        {
            const auto* Test=static_cast<const FStoryCondition*>(Resolve(*C.Draft.Get()));
            if (!Test || (Test->Source!=EStorySource::Variable && Test->Source!=EStorySource::Clue &&
                Test->Source!=EStorySource::Stock && Test->Key.IsNone())) continue;
        }
        Fields.Add(P);
    }
    if (Type==UShiftSettings::StaticClass())
    {
        // Keep related fields together regardless of the serialized property order.
        static const TArray<FName> Top={"Initial","HourlyCost","DryBelow","bShowSanityByDefault","bShowTrustByDefault"};
        auto Rank=[](const FProperty& P){
            const int32 Index=Top.IndexOfByKey(P.GetFName());
            return Index==INDEX_NONE ? Top.Num() : Index;
        };
        Fields.StableSort([&](const FProperty& A,const FProperty& B){return Rank(A)<Rank(B);});
    }
    for (const FProperty* P : Fields)
    {
        const FName Key=P->GetFName();
        if (Group=="TriggerCost" && (Key=="Trust" || Key=="Sanity")) continue;
        FLookup Get = [P,Resolve](UShiftSettings& Data)->void*{
            auto* Ptr=Resolve(Data);
            return Ptr ? P->ContainerPtrToValuePtr<void>(Ptr) : nullptr;
        };
        auto* Address=Get(*C.Draft.Get());
        if (!Address) continue;
        if (const auto* Struct=CastField<FStructProperty>(P))
        {
            Title(Column,Key=="Initial" ? TEXT("开局值    /    食水同时为上限") : Caption(P));
            RenderFields(Column,Struct->Struct,Get,Key);
            continue;
        }
        if (auto* Flag=CastField<FBoolProperty>(P))
        {
            if (Key=="bShowSanityByDefault") Title(Column,TEXT("玩家读数    /    未勾选时需要道具"));
            Add(Column,SNew(SCheckBox).IsChecked(Flag->GetPropertyValue(Address)?ECheckBoxState::Checked:ECheckBoxState::Unchecked)
                .OnCheckStateChanged_Lambda([this,Flag,Get](ECheckBoxState State){
                    C.Edit([&](UShiftSettings& Data){if(auto* V=Get(Data)) Flag->SetPropertyValue(V,State==ECheckBoxState::Checked);});
                    bRefresh=true;
                })[Label(Caption(P))]);
            continue;
        }
        if (const auto* Number=CastField<FFloatProperty>(P))
        {
            const float Amount=Number->GetPropertyValue(Address);
            const float Minimum=Group=="Initial" ? .5f : 0.f;
            auto Write=[this,Get,Number](float NewValue){
                C.Edit([&](UShiftSettings& Data){if (auto* Ptr=Get(Data)) Number->SetPropertyValue(Ptr,NewValue);});
            };
            auto Field=TextInput(FString::SanitizeFloat(Amount),[this,Write,Minimum](FString Text){
                Text.TrimStartAndEndInline();
                float Value=0;
                if (!Text.IsNumeric() || !LexTryParseString(Value,*Text) || Value<Minimum || !FShiftVitals::ValidMeter(Value))
                {
                    C.Message(FString::Printf(TEXT("请输入 %.1f 至 5 的数值，按 0.5 递增。已保留原值。"),Minimum),true);
                    return;
                }
                Write(Value);
            });
            Field->SetTag(Group.IsNone() ? Key : FName(*(Group.ToString()+TEXT(".")+Key.ToString())));
            Add(Column,SNew(SHorizontalBox)
                +SHorizontalBox::Slot().FillWidth(1.5f).VAlign(VAlign_Center)[Label(Caption(P),9,true)]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("− 0.5"),[Write,Amount]{Write(Amount-.5f);},false,Amount>Minimum)]
                +SHorizontalBox::Slot().FillWidth(1).Padding(4,0).VAlign(VAlign_Center)[Field]
                +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("+ 0.5"),[Write,Amount]{Write(Amount+.5f);},false,Amount<5)]);
            continue;
        }
        Add(Column,Label(Caption(P),9,true));
        if (Key=="Changes") Add(Column,Label(Type==FDeskEventRow::StaticStruct() ?
            TEXT("事件触发或回访到期时执行。增减使用非负数。") : TEXT("选项成功后执行。增减使用非负数。"),9));
        if (Key=="Conditions") Add(Column,Label(TEXT("默认同时满足全部条件。供电和持有线索使用 true 或 false，库存按数量比较。"),9));
        if (Key=="LeadScene") Add(Column,Label(TEXT("只从已公开地点提前发放下一条未到期情报。未拆袋、未公开或已发完时跳过。"),9));
        if (Key=="GrantItem")
            Add(Column,Label(Type==FDeskChoiceRow::StaticStruct() ?
                TEXT("选项成功结算时入库，失败不发放。") : TEXT("事件触发或回访到达时入库，None 不发放。"),9));
        auto NameList = [this,Key,Type,Resolve](FName Id,FLookup Path)->FWidget{
            FName Target=AuthoringSnapshot::TargetTable(Key);
            TArray<FName> Keys;
            if (Key=="Trait" && Type==FCaseActivity::StaticStruct())
            {
                Target="Traits";
                const auto& Scenes=C.Data()->CaseRules.Scenes;
                if (Scenes.IsValidIndex(SceneIndex)) Keys=Scenes[SceneIndex].Allowed;
            }
            else if (Key=="RequireClue") Keys=C.Data()->CaseClueIds();
            else if (Key=="Requires" || Key=="Excludes")
            {
                for (const auto& Trait:C.Data()->CaseRules.Traits) if (!Trait.Id.IsNone()) Keys.AddUnique(Trait.Id);
            }
            else if (Key=="RequireSolved" || Key=="LeadScene")
            {
                for (const auto& Scene:C.Data()->CaseRules.Scenes) if (!Scene.Id.IsNone()) Keys.AddUnique(Scene.Id);
            }
            else if (Key=="Thread")
            {
                for (const auto& Thread:C.Data()->EventRules.Threads) if (!Thread.Id.IsNone()) Keys.AddUnique(Thread.Id);
            }
            else if (Key=="RequireChoice")
            {
                const auto* E=C.Data()->Event(C.EventId);
                const auto* Required=E ? C.Data()->Event(E->Plan.RequireEvent) : nullptr;
                if (Required) Keys=Required->Choices;
            }
            else if (Key=="Key")
            {
                const auto Source=Type==FStoryCondition::StaticStruct() ?
                    static_cast<const FStoryCondition*>(Resolve(*C.Draft.Get()))->Source : EStorySource::Variable;
                if (Source==EStorySource::Stock) {Target="Items"; Keys=C.Data()->Items->GetRowNames();}
                else if (Source==EStorySource::Clue) {Target="Clues"; Keys=C.Data()->CaseClueIds();}
                else if (Source==EStorySource::Variable)
                    for (const auto& Variable:C.Data()->StoryVariables) if (!Variable.Id.IsNone()) Keys.AddUnique(Variable.Id);
            }
            else if (Key=="RequireEvent" || Key=="ExcludeEvents") Keys=C.Data()->Events->GetRowNames();
            else if (const auto* Table=C.Table(*C.Data(),Target)) Keys=Table->GetRowNames();
            else
                return TextInput(Id.ToString(),[this,Path](FString Value){
                    if (!C.ValidId(C.Page==EWorkbenchPage::Seeds ? Value.Replace(TEXT("."),TEXT("_")) : Value))
                    {C.Message(TEXT("请填写有效 ID。"),true);return;}
                    C.Edit([&](UShiftSettings& Data){if(auto* V=Path(Data)) *static_cast<FName*>(V)=FName(*Value);});
                });
            Keys.RemoveAll([this,Target,Key](FName Name){
                if (Key=="RequireEvent") return C.Page!=EWorkbenchPage::CaseSeeds && Name==C.EventId;
                if (Key=="ExcludeEvents") return Name==C.EventId || C.Data()->Event(Name)->IsCallback();
                if (Key=="RequireChoice" || Key=="Key" || Key=="Thread") return false;
                if (Target=="Actions") return C.Data()->Action(Name)->Verb!=EDeskVerb::Option;
                if (Target=="Events") return !C.Data()->Event(Name)->IsCallback();
                return false;
            });
            Keys.Sort(FNameLexicalLess());
            const bool bRequired=Key=="Action" || Key=="Trait" || Key=="RewardItem" || (Key=="Prize" && C.Data()->Quiz.Seconds>0);
            if (!bRequired) Keys.Insert(NAME_None,0);
            return Pick(ReferenceLabel(Target,Id),Keys,[this,Path,Type,Key,Resolve](FName Name){
                C.Edit([&](UShiftSettings& Data){
                    auto* V=static_cast<FName*>(Path(Data));
                    if (!V) return;
                    *V=Name;
                    if (Type==FEventPlacement::StaticStruct() && Key=="RequireEvent")
                    {
                        auto& Plan=*static_cast<FEventPlacement*>(Resolve(Data));
                        const auto* Parent=Data.Event(Name);
                        if (!Parent || !Parent->Choices.Contains(Plan.RequireChoice)) Plan.RequireChoice=NAME_None;
                    }
                });
            },Target);
        };
        if (auto* Array=CastField<FArrayProperty>(P))
        {
            const auto* Nested=CastField<FStructProperty>(Array->Inner);
            if (!Nested && !Array->Inner->IsA<FNameProperty>() && !Array->Inner->IsA<FStrProperty>())
            {
                Add(Column,Label(TEXT("此列表请在原资产中编辑。")));
                continue;
            }
            FScriptArrayHelper Values(Array,Address);
            for (int32 I=0; I<Values.Num(); ++I)
            {
                FLookup Element = [Array,Get,I](UShiftSettings& Data)->void*{
                    void* V=Get(Data);
                    if (!V) return nullptr;
                    FScriptArrayHelper A(Array,V);
                    return A.IsValidIndex(I) ? A.GetRawPtr(I) : nullptr;
                };
                auto* Ptr=Element(*C.Draft.Get());
                if (!Ptr) continue;
                auto Remove=Button(TEXT("移除"),[this,Array,I,Get]{
                    C.Edit([&](UShiftSettings& Data){
                        if (auto* V=Get(Data))
                        {
                            FScriptArrayHelper A(Array,V);
                            if (A.IsValidIndex(I)) A.RemoveValues(I);
                        }
                    });
                });
                if (Nested)
                {
                    Add(Column,SNew(SHorizontalBox)
                        +SHorizontalBox::Slot().VAlign(VAlign_Center)[Label(Caption(P)+FString::Printf(TEXT("    %d"),I+1),10,true)]
                        +SHorizontalBox::Slot().AutoWidth()[Remove]);
                    RenderFields(Column,Nested->Struct,Element,Key);
                    if (Key=="StoryVariables" || Key=="Threads")
                    {
                        const FName Id=Key=="StoryVariables" ? static_cast<const FStoryVariable*>(Ptr)->Id :
                            static_cast<const FEventThread*>(Ptr)->Id;
                        if (!Id.IsNone())
                            for (const auto& Line:AuthoringSnapshot::References(*C.Data(),Key,Id)) Add(Column,Label(TEXT("被引用    ")+Line,9));
                    }
                    continue;
                }
                FWidget Entry = Array->Inner->IsA<FNameProperty>() ?
                    NameList(*static_cast<FName*>(Ptr),Element) :
                    TextInput(*static_cast<FString*>(Ptr),[this,Element](FString Value){
                        C.Edit([&](UShiftSettings& Data){if (auto* V=Element(Data)) *static_cast<FString*>(V)=Value;});
                    });
                Add(Column,SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().FillWidth(.16f).VAlign(VAlign_Center)
                        [Label(FString::FromInt(I))]
                    +SHorizontalBox::Slot().FillWidth(.71f)[Entry]
                    +SHorizontalBox::Slot().AutoWidth()[Remove]);
            }
            Add(Column,Button(Nested?TEXT("+  ")+Caption(P):TEXT("+  新增一项"),[this,Get,Array]{
                C.Edit([&](UShiftSettings& Data){
                    if (auto* V=Get(Data)) FScriptArrayHelper(Array,V).AddValue();
                });
            }));
        }
        else if (P->IsA<FNameProperty>()) Add(Column,NameList(*static_cast<FName*>(Address),Get));
        else if (P->IsA<FStrProperty>())
            Add(Column,TextInput(*static_cast<FString*>(Address),[this,Get](FString Value){
                C.Edit([&](UShiftSettings& Data){if (auto* V=Get(Data)) *static_cast<FString*>(V)=Value;});
            },true));
        else if (P->IsA<FIntProperty>())
        {
            FWidget Number=TextInput(FString::FromInt(*static_cast<int32*>(Address)),[this,Get,Key](FString Value){
                Value.TrimStartAndEndInline();
                int32 N=0;
                if (!LexTryParseString(N,*Value) || FString::FromInt(N)!=Value)
                {
                    C.Message(Key.ToString()+TEXT("  请输入整数，例如 5，已保留原值。"),true);
                    return;
                }
                C.Edit([&](UShiftSettings& Data){if (auto* V=Get(Data)) *static_cast<int32*>(V)=N;});
            });
            Number->SetTag(Key);
            Add(Column,Number);
        }
        else if (auto* Enum=CastField<FEnumProperty>(P))
        {
            const auto Value=Enum->GetEnum()->GetNameStringByValue(Enum->GetUnderlyingProperty()->GetSignedIntPropertyValue(Address));
            if (Enum->GetEnum()==StaticEnum<EShiftMemory>())
                Add(Column,Pick(Value,{NAME_None,"Worker","Operator"},[this,Get](FName Name){
                    C.Edit([&](UShiftSettings& Data){
                        if (auto* V=Get(Data)) *static_cast<EShiftMemory*>(V)=Name=="Worker" ? EShiftMemory::Worker :
                            Name=="Operator" ? EShiftMemory::Operator : EShiftMemory::None;
                    });
                }));
            else if (C.Page==EWorkbenchPage::Seeds || C.Page==EWorkbenchPage::CaseSeeds)
            {
                const UEnum* Choices=Enum->GetEnum();
                TArray<FName> Options;
                const int32 Count=Choices->NumEnums()-(Choices->ContainsExistingMax()?1:0);
                for (int32 I=0;I<Count;++I) Options.Add(FName(*StoryLabel(Choices->GetNameStringByIndex(I))));
                Add(Column,Pick(StoryLabel(Value),Options,[this,Get,Enum,Choices,Options,Key,Resolve](FName Name){
                    const int32 Index=Options.IndexOfByKey(Name);
                    if (Index==INDEX_NONE) return;
                    const int64 N=Choices->GetValueByIndex(Index);
                    C.Edit([&](UShiftSettings& Data){
                        if (auto* V=Get(Data))
                        {
                            Enum->GetUnderlyingProperty()->SetIntPropertyValue(V,N);
                            if (Key=="Source") static_cast<FStoryCondition*>(Resolve(Data))->Key=NAME_None;
                        }
                    });
                }));
            }
            else Add(Column,Label(Value));
        }
    }
}
