#include "SAuthoringWorkbench.h"
#include "AuthoringSnapshot.h"
#include "Widgets/Input/SCheckBox.h"
#include "UObject/UnrealType.h"

namespace
{
    FString Caption(const FProperty* Property)
    {
        static const TMap<FName,FString> Names = {
            {"Label",TEXT("显示名称")},{"Title",TEXT("标题")},{"Message",TEXT("事件正文")},
            {"Hour",TEXT("触发时刻 · 回访填 -1")},{"Priority",TEXT("优先级")},{"Chance",TEXT("概率 %")},
            {"RequireClue",TEXT("需要线索")},{"GrantClue",TEXT("发放线索")},{"bHoldBrief",TEXT("延后例行材料")},
            {"GrantItem",TEXT("发放物资 ×1")},{"TriggerCost",TEXT("触发时额外扣除")},
            {"Action",TEXT("使用行动")},{"Warning",TEXT("选择前提示")},{"bSanityRisk",TEXT("理智风险")},
            {"bNeedsPower",TEXT("需要供电")},{"FailureText",TEXT("失败反馈")},{"Result",TEXT("成功反馈")},
            {"FollowUp",TEXT("回访事件")},{"FollowHour",TEXT("回访时刻")},{"Verb",TEXT("机制 · 只读")},
            {"Hours",TEXT("耗时 · 小时")},{"MinTrust",TEXT("最低信任")},{"Cost",TEXT("额外消耗")},
            {"Memory",TEXT("记忆")},{"Body",TEXT("线索正文")},{"SourceId",TEXT("证据来源 ID")},
            {"bCanPin",TEXT("允许匹配")},{"MatchPersonIds",TEXT("正确归属")},{"Supports",TEXT("印证对象")},
            {"Profile",TEXT("档案")},{"Tags",TEXT("人物标签")},{"bOnFirstCard",TEXT("初始可见")},
            {"bTarget",TEXT("间谍 · 作者可见")},{"VerifyClue",TEXT("核验材料")},{"SearchClue",TEXT("搜查材料")},
            {"LockerClue",TEXT("储物柜材料")},{"Voice",TEXT("声音")},{"Initial",TEXT("初始值")},
            {"InBag",TEXT("袋中数量")},{"Restore",TEXT("使用后恢复")},{"Satiety",TEXT("饱食")},
            {"bRevealSanity",TEXT("持有时显示理智")},{"bRevealTrust",TEXT("持有时显示政府信任")},
            {"bShowSanityByDefault",TEXT("无需道具显示理智")},{"bShowTrustByDefault",TEXT("无需道具显示政府信任")},
            {"Water",TEXT("水分")},{"Sanity",TEXT("理智")},{"Trust",TEXT("政府信任")},
            {"Quiz",TEXT("演播室抢答")},{"Seconds",TEXT("倒计时 · 秒")},{"Prompt",TEXT("题面")},
            {"Answers",TEXT("答案列表")},{"CorrectIndex",TEXT("正确序号 · 从 0 起")},{"Prize",TEXT("奖品")},
            {"EndHour",TEXT("短班交班时刻")},{"Seed",TEXT("默认种子")},{"RulesVersion",TEXT("存档规则版本")},
            {"HourlyCost",TEXT("每小时消耗")},{"DryBelow",TEXT("缺水阈值")},{"RestSanity",TEXT("休息恢复理智")},
            {"Power",TEXT("供电")},{"CriticalSanity",TEXT("极低理智阈值")},{"DarkSanityCost",TEXT("黑暗理智消耗")},
            {"NominalVolts",TEXT("额定电压")},{"StepVolts",TEXT("电压步长")},{"MatchSanity",TEXT("首次匹配理智奖励")},
            {"LowSanity",TEXT("低理智阈值")},{"LowFailPercent",TEXT("低理智失败 %")},{"CriticalFailPercent",TEXT("极低理智失败 %")},
            {"LowTrust",TEXT("低信任阈值")},{"BackupRosterHour",TEXT("补发名单时刻")},{"CorrectTrust",TEXT("正确举报信任变化")},
            {"WrongTrust",TEXT("错误举报信任变化")},{"RewardItem",TEXT("举报奖励")},{"BagClue",TEXT("开袋线索")},
            {"HourlyClues",TEXT("例行材料 · 从 01:00 起")}
        };
        const auto* Name = Names.Find(Property->GetFName());
        return Name ? *Name+TEXT("   /   ")+Property->GetName() : Property->GetName();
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
        if (P->HasAnyPropertyFlags(CPF_Edit) && !P->IsA<FObjectPropertyBase>() && P->GetFName()!="Choices")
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
        if (Key=="GrantItem")
            Add(Column,Label(Type==FDeskChoiceRow::StaticStruct() ?
                TEXT("选项成功结算时入库，失败不发放。") : TEXT("事件触发或回访到达时入库，None 不发放。"),9));
        auto NameList = [this,Key](FName Id,FLookup Path)->FWidget{
            FName Target=AuthoringSnapshot::TargetTable(Key);
            if (Target.IsNone())
                return TextInput(Id.ToString(),[this,Path](FString Value){
                    if (!C.ValidId(Value)) {C.Message(TEXT("请填写有效的来源 ID。"),true);return;}
                    C.Edit([&](UShiftSettings& Data){if(auto* V=Path(Data)) *static_cast<FName*>(V)=FName(*Value);});
                });
            TArray<FName> Keys=C.Table(*C.Data(),Target)->GetRowNames();
            Keys.RemoveAll([this,Target](FName Name){
                if (Target=="Actions") return C.Data()->Action(Name)->Verb!=EDeskVerb::Option;
                if (Target=="Events") return C.Data()->Event(Name)->Hour!=-1;
                return false;
            });
            Keys.Sort(FNameLexicalLess());
            Keys.Insert(NAME_None,0);
            return Pick(Id.ToString(),Keys,[this,Path](FName Name){
                C.Edit([&](UShiftSettings& Data){if (auto* V=Path(Data)) *static_cast<FName*>(V)=Name;});
            });
        };
        if (auto* Array=CastField<FArrayProperty>(P))
        {
            if (!Array->Inner->IsA<FNameProperty>() && !Array->Inner->IsA<FStrProperty>())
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
                FWidget Entry = Array->Inner->IsA<FNameProperty>() ?
                    NameList(*static_cast<FName*>(Ptr),Element) :
                    TextInput(*static_cast<FString*>(Ptr),[this,Element](FString Value){
                        C.Edit([&](UShiftSettings& Data){if (auto* V=Element(Data)) *static_cast<FString*>(V)=Value;});
                    });
                Add(Column,SNew(SHorizontalBox)
                    +SHorizontalBox::Slot().FillWidth(.16f).VAlign(VAlign_Center)
                        [Label(Key=="HourlyClues" ? FString::Printf(TEXT("%02d:00"),I+1) : FString::FromInt(I))]
                    +SHorizontalBox::Slot().FillWidth(.71f)[Entry]
                    +SHorizontalBox::Slot().AutoWidth()[Button(TEXT("移除"),[this,Array,I,Get]{
                        C.Edit([&](UShiftSettings& Data){
                            if (auto* V=Get(Data))
                            {
                                FScriptArrayHelper A(Array,V);
                                if (A.IsValidIndex(I)) A.RemoveValues(I);
                            }
                        });
                    })]);
            }
            Add(Column,Button(TEXT("+  新增一项"),[this,Get,Array]{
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
            else Add(Column,Label(Value));
        }
    }
}
