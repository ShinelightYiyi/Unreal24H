#include "AuthoringController.h"

FCaseSlice FAuthoringController::CaseSlice(const AuthoringCase::FGraph& Graph,int32 SceneIndex) const
{
    FCaseSlice Slice;
    if (!Graph.Errors.IsEmpty() || !Graph.Plan.Scenes.IsValidIndex(SceneIndex)) return Slice;
    const auto& Scene=Graph.Plan.Scenes[SceneIndex];
    const auto& Keys=Graph.Files.Leads.FindChecked(Scene.Id);
    if (Keys.IsEmpty()) return Slice;
    Slice.Selected=FMath::Max(0,Keys.IndexOfByKey(Case.Clue));
    Slice.First=(Slice.Selected/FCaseSlice::PageSize)*FCaseSlice::PageSize;
    Slice.End=FMath::Min(Slice.First+FCaseSlice::PageSize,Keys.Num());
    for (int32 I=Slice.First;I<Slice.End;++I) Slice.Activities.AddUnique(Scene.Leads[I].Activity);
    if (!Case.Person.IsNone())
        for (int32 I=0;I<Keys.Num();++I)
            if (Graph.Files.Clues.FindChecked(Keys[I]).MatchPersonIds.Contains(Case.Person)) Slice.Related.Add(I);
    return Slice;
}
