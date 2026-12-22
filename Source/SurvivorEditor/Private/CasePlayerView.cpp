#include "SAuthoringWorkbench.h"
#include "Widgets/Layout/SScrollBox.h"

void SAuthoringWorkbench::RenderPlayerCase()
{
    // Use only data disclosed by the selected frame. Do not render the graph,
    // validation, author log, selected route or future appointments here.
    const auto& Frames=C.Playback.Frames;
    const int32 Index=C.Case.Frame;
    if (!Frames.IsValidIndex(Index)) return;
    const auto& Frame=Frames[Index];
    const auto& D=*C.Data();
    auto Select=[this](int32 I){
        C.Case.Frame=I;
        Columns[1]->SetScrollOffset(0);
        Columns[2]->SetScrollOffset(0);
    };
    Title(0,TEXT("玩家所见   /   只读"));
    Add(0,Label(TEXT("逐时查看已知信息。切换时刻不会推进游戏时间。"),9));
    for (int32 I=0;I<Frames.Num();++I)
    {
        Add(0,Button(FString::Printf(TEXT("%02d:00"),Frames[I].Hour),[Select,I]{Select(I);},I==Index));
    }
    Title(1,FString::Printf(TEXT("%02d:00    /    已获得 %d 份材料%s"),Frame.Hour,Frame.Evidence.Num(),
        Frame.bEnded ? TEXT("    ·    本轮结束") : TEXT("")));
    FString Readings=FString::Printf(TEXT("饱食 %.1f / %.1f    水分 %.1f / %.1f"),
        Frame.Satiety,D.Initial.Satiety,Frame.Water,D.Initial.Water);
    if (Frame.Sanity.IsSet()) Readings.Appendf(TEXT("    理智 %d"),Frame.Sanity.GetValue());
    if (Frame.Trust.IsSet()) Readings.Appendf(TEXT("    政府信任 %d"),Frame.Trust.GetValue());
    Add(1,Label(Readings,11));
    Add(1,SNew(SHorizontalBox)
        +SHorizontalBox::Slot().Padding(1)[Button(TEXT("← 上一小时"),[Select,Index]{Select(Index-1);},false,Index>0)]
        +SHorizontalBox::Slot().Padding(1)[Button(TEXT("下一小时 →"),[Select,Index]{Select(Index+1);},false,Frames.IsValidIndex(Index+1))]);
    auto IsNew=[&](FName Id,bool bEvent){
        if (!Index) return true;
        const auto& Prev=Frames[Index-1];
        return !(bEvent ? Prev.Events : Prev.Evidence).Contains(Id);
    };
    for (const FString& Brief:Frame.Cases) Add(1,Label(Brief,10,true));
    Title(1,TEXT("已发生的事件"));
    if (Frame.Events.IsEmpty()) Add(1,Label(TEXT("尚无事件记录。")));
    for (FName Id : Frame.Events)
    {
        if (const auto* E=D.Event(Id))
        {
            Add(1,Label((IsNew(Id,true)?TEXT("本小时   ·   "):TEXT(""))+E->Title,11,true));
            Add(1,Label(E->Message));
        }
    }
    Title(1,TEXT("已知线索"));
    for (int32 I=Frame.Evidence.Num()-1;I>=0;--I)
    {
        const auto Id=Frame.Evidence[I];
        if (const auto* Paper=Frame.CaseEvidence.Find(Id))
        {
            const auto* Previous=Index>0 ? Frames[Index-1].CaseEvidence.Find(Id) : nullptr;
            const bool bChecked=Previous && Previous->bNeedsVerification && !Paper->bNeedsVerification;
            const FString Prefix=bChecked ? TEXT("核验回执   ·   ") : IsNew(Id,false) ? TEXT("本小时   ·   ") : TEXT("");
            Add(1,Label(Prefix+Paper->Label,11,true));
            Add(1,Label(Paper->Body));
        }
    }
    Title(2,FString::Printf(TEXT("已知嫌疑人   /   %d"),Frame.People.Num()));
    for (FName Id : Frame.People)
    {
        if (const auto* Person=Frame.CasePeople.Find(Id))
        {
            Title(2,Person->Label);
            Add(2,Label(FString::Join(Person->Tags,TEXT("    /    ")),10,true));
            Add(2,Label(Person->Profile));
        }
    }
}
