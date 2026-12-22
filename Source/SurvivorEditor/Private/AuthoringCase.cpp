#include "AuthoringCase.h"

namespace AuthoringCase
{
FGraph Build(const UShiftSettings& Data,int32 Seed)
{
    FGraph Graph;
    const auto& Rules=Data.CaseRules;
    if (!FCasePlan::Build(Rules,Seed,Graph.Plan,Graph.Errors)) return Graph;
    Graph.Files.Build(Graph.Plan,Rules);

    // Intersect the model's matching sets for actual spy observations.
    // This assumes every lead is available and verified, not that the player
    // will reach every unlock or have enough time to verify it.
    for (int32 I=0;I<Graph.Plan.Scenes.Num();++I)
    {
        const auto& Scene=Graph.Plan.Scenes[I];
        const auto& Rule=Rules.Scenes[I];
        const auto& Ids=Graph.Files.Leads.FindChecked(Scene.Id);
        auto& Review=Graph.Reviews.AddDefaulted_GetRef();
        for (const auto& Person:Scene.People) Review.Candidates.Add(Person.Id);
        for (int32 J=0;J<Scene.Leads.Num();++J)
        {
            const auto& Lead=Scene.Leads[J];
            const auto& Paper=Graph.Files.Clues.FindChecked(Ids[J]);
            Review.Pending+=Lead.bSuspected;
            Review.Incorrect+=!Lead.bTrue;
            if (Paper.Supports.IsEmpty()) continue;
            if (Scene.Signature.Contains(Lead.Trait)) Review.Covered.AddUnique(Lead.Trait);
            Review.Candidates.RemoveAll([&](FName Id){return !Paper.MatchPersonIds.Contains(Id);});
        }
        Review.bDistinguishable=Review.Covered.Num()==Scene.Signature.Num() &&
            !Scene.People.ContainsByPredicate([&](const auto& P){return P.bSpy!=Review.Candidates.Contains(P.Id);});
        if (!Review.bDistinguishable)
            Graph.Warnings.Add(Scene.Label+TEXT("  核验后的间谍行为与人物标签无法完整区分间谍。"));
        const int64 Last=int64(Rule.Gate.Hour)+int64(Scene.Leads.Num()-1)*Rule.LeadInterval;
        if (Last>=24)
            Graph.Warnings.Add(Scene.Label+TEXT("  最早公开时也无法在交班前按间隔发完。请检查提前发放或缩短间隔。"));
    }
    return Graph;
}
}
