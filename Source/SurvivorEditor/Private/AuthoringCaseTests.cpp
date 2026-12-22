#include "AuthoringCase.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "AuthoringDraft.h"
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAuthoringCaseGraphTest,"Survivor.Authoring.CaseGraph",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FAuthoringCaseGraphTest::RunTest(const FString&)
{
    using namespace AuthoringCase;
    auto* Assets = LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    FAuthoringDraft Draft;
    FString Error;
    if (!TestTrue(TEXT("Detached demo tables"),Draft.Load(Assets,Error))) return false;
    auto& D = *Draft.Get();
    AuthoringCase::FGraph G = Build(D);
    auto Has = [&](AuthoringCase::FEdge Expected)
    {
        return G.Edges.ContainsByPredicate([&](const AuthoringCase::FEdge& E)
        {
            return E.Kind==Expected.Kind && E.Clue==Expected.Clue && E.Person==Expected.Person &&
                E.Event==Expected.Event && E.Option==Expected.Option && E.Hour==Expected.Hour;
        });
    };
    auto Mentions = [](const TArray<FString>& Lines, const FString& Id)
    {
        return Lines.ContainsByPredicate([&](const FString& Text){ return Text.Contains(Id); });
    };
    TestTrue(TEXT("Shared source is advisory"),G.Errors.IsEmpty() && Mentions(G.Warnings,TEXT("K7")) &&
        G.SourceGroups.FindRef("K7").Contains("Ticket") && G.SourceGroups.FindRef("K7").Contains("Log17"));
    TestTrue(TEXT("Bag and hourly slots including the held briefing"),
        Has({EKind::Bag,"Ticket"}) && Has({EKind::Hourly,"Boots",{},{},{},3}));
    TestTrue(TEXT("Investigations are not automatically matching clues"),
        Has({EKind::Verify,"Log17","Elena"}) && Has({EKind::Search,"Ink","Elena"}) &&
        Has({EKind::Locker,"Glass","Miller"}) && !Has({EKind::Match,"Glass","Miller"}));
    TestTrue(TEXT("Match and support are independent"),
        Has({EKind::Match,"Roster","Aaron"}) && !Has({EKind::Support,"Roster","Aaron"}) &&
        Has({EKind::Match,"Third","Elena"}) && Has({EKind::Support,"Third","Elena"}));
    TestTrue(TEXT("Event prerequisite, trigger and choice completion are separate"),
        Has({EKind::Require,"Ticket",{},"Voice",{},1}) && Has({EKind::Grant,"Jam",{},"EVT_PRINT_03",{},3}) &&
        Has({EKind::Choice,"Third",{},"EVT_PRINT_03","TakeSheet",4}));

    auto* Printer = D.Events->FindRow<FDeskEventRow>("EVT_PRINT_03",TEXT("Test"));
    auto* Union = D.Events->FindRow<FDeskEventRow>("Union",TEXT("Test"));
    auto* Voice = D.Events->FindRow<FDeskEventRow>("Voice",TEXT("Test"));
    auto* Take = D.Options->FindRow<FDeskChoiceRow>("TakeSheet",TEXT("Test"));
    if (!Printer || !Union || !Voice || !Take || !D.Clue("Third")) return false;
    const FName NewId("CaseGraph_Copy");
    D.Clues->AddRow(NewId,*D.Clue("Third"));
    G = Build(D);
    TestTrue(TEXT("Unconnected draft is a warning only"),G.Errors.IsEmpty() && Mentions(G.Warnings,NewId.ToString()));
    Printer->RequireClue=NewId;
    TestTrue(TEXT("Required orphan blocks applying"),Mentions(Build(D).Errors,TEXT("EVT_PRINT_03")));
    Printer->RequireClue="Boots";
    TestFalse(TEXT("An hourly clue is too late for its own event draw"),Build(D).Errors.IsEmpty());
    Printer->RequireClue=NewId;
    Voice->GrantClue=NewId;
    G = Build(D);
    TestTrue(TEXT("Chance route is possible, not guaranteed"),G.Errors.IsEmpty() &&
        Mentions(G.Warnings,NewId.ToString()+TEXT("  仅见随机")));
    Voice->Chance=0;
    TestFalse(TEXT("Disabled route cannot supply required material"),Build(D).Errors.IsEmpty());

    Printer->RequireClue=NAME_None;
    Voice->Chance=100;
    Voice->Hour=5;
    Voice->RequireClue=NewId;
    Voice->GrantClue=NAME_None;
    Union->GrantClue=NewId;
    Take->FollowHour=5;
    G=Build(D);
    TestTrue(TEXT("Callbacks arrive before the next draw at their appointed hour"),G.Errors.IsEmpty() &&
        Has({EKind::Callback,NewId,{},"Union","TakeSheet",5}));
    Take->FollowHour=6;
    TestFalse(TEXT("Later callback misses the prerequisite"),Build(D).Errors.IsEmpty());
    Voice->Hour=INDEX_NONE;
    Voice->Plan.Periods={1};
    TestFalse(TEXT("A window closing at five misses a six o'clock callback"),Build(D).Errors.IsEmpty());
    Voice->Plan.Periods.Add(2);
    G=Build(D);
    TestTrue(TEXT("A later eligible period is considered without claiming a fixed trigger hour"),
        G.Errors.IsEmpty() && Has({EKind::Require,NewId,{},"Voice",{},INDEX_NONE}));
    Voice->Plan.Periods.Reset();
    Voice->Hour=5;
    Take->FollowHour=5;
    Printer->Choices.Remove("TakeSheet");
    TestFalse(TEXT("Detached option cannot start a callback"),Build(D).Errors.IsEmpty());
    Printer->Choices.Add("TakeSheet");

    auto* Copy = D.Clues->FindRow<FCaseClueRow>(NewId,TEXT("Test"));
    if (!Copy) return false;
    Copy->Supports.Add("Aaron");
    G=Build(D);
    TestTrue(TEXT("Unsupported pin remains visible for repair"),G.Errors.IsEmpty() &&
        Mentions(G.Warnings,NewId.ToString()+TEXT(" → Aaron")));
    Copy->MatchPersonIds.Add("Elena");
    Copy->Supports.Add("Elena");
    G=Build(D);
    TestTrue(TEXT("Each duplicate relation is rejected"),Mentions(G.Errors,TEXT("归属重复")) &&
        Mentions(G.Errors,TEXT("印证重复")));
    Copy->MatchPersonIds.Add("MissingPerson");
    Printer->Choices.Add("MissingOption");
    Take->Action=NAME_None;
    G=Build(D);
    TestTrue(TEXT("Broken references do not create dangling nodes"),
        !Has({EKind::Match,NewId,"MissingPerson"}) && Has({EKind::Match,NewId,"Elena"}));
    D.Options=nullptr;
    TestFalse(TEXT("Missing table is handled safely"),Build(D).Errors.IsEmpty());
    TestTrue(TEXT("Original tables untouched"),!Assets->Clue(NewId) && Assets->Choice("TakeSheet") &&
        Assets->Choice("TakeSheet")->Action=="TakeSheet");
    return true;
}
#endif
