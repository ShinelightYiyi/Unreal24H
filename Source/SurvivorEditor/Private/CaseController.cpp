#include "AuthoringController.h"

void FAuthoringController::ResetTrace()
{
    Trace.Reset();
    Playback.Frames.Reset();
    Case.bPlayer=false;
    Case.Frame=0;
}

bool FAuthoringController::PlayerPreview()
{
    if (Playback.Frames.IsEmpty() && !Simulate()) return false;
    Case.Frame=0;
    Case.bPlayer=true;
    Page=EWorkbenchPage::Case;
    return true;
}

void FAuthoringController::FocusCase(FName Clue,FName Person)
{
    Case.Clue=Clue;
    Case.Person=Person;
    Case.bPlayer=false;
    Page=EWorkbenchPage::Case;
}

int32 FAuthoringController::AddActivity(int32 SceneIndex,int32 SourceIndex)
{
    int32 Added=INDEX_NONE;
    const bool bEdited=Edit([&](UShiftSettings& D){
        if (!D.CaseRules.Scenes.IsValidIndex(SceneIndex)) return;
        auto& Scene=D.CaseRules.Scenes[SceneIndex];
        auto& List=Scene.Activities;
        FCaseActivity Activity;
        if (SourceIndex!=INDEX_NONE)
        {
            if (!List.IsValidIndex(SourceIndex)) return;
            Activity=List[SourceIndex];
        }
        else
        {
            // Offer an uncovered spy keyword first. The author supplies the
            // location and prose; no partial entry may be saved by validation.
            auto Missing=[&](FName Id){
                return !List.ContainsByPredicate([Id](const auto& A){return A.Trait==Id;});
            };
            const FName* Next=Scene.Fixed.FindByPredicate(Missing);
            if (!Next && Scene.RandomCount>0) Next=Scene.Pool.FindByPredicate(Missing);
            if (!Next) Next=Scene.Allowed.FindByPredicate(Missing);
            if (Next) Activity.Trait=*Next;
            else if (Scene.Allowed.Num()) Activity.Trait=Scene.Allowed[0];
        }
        int32 Number=List.Num()+1;
        do Activity.Id=FName(*FString::Printf(TEXT("Activity_%d"),Number++));
        while (List.ContainsByPredicate([&](const auto& A){return A.Id==Activity.Id;}));
        Added=List.Add(MoveTemp(Activity));
    });
    return bEdited ? Added : INDEX_NONE;
}

void FAuthoringController::RemoveActivity(int32 SceneIndex,int32 ActivityIndex)
{
    Edit([=](UShiftSettings& D){
        if (!D.CaseRules.Scenes.IsValidIndex(SceneIndex)) return;
        auto& List=D.CaseRules.Scenes[SceneIndex].Activities;
        if (List.IsValidIndex(ActivityIndex)) List.RemoveAt(ActivityIndex);
    });
}
