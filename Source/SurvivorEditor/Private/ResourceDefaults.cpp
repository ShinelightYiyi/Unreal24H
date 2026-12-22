#include "AuthoringController.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FResourceDefaultsTest,"Survivor.Authoring.ResourceDefaults",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FResourceDefaultsTest::RunTest(const FString&)
{
    auto* Source=LoadObject<UShiftSettings>(nullptr,FAuthoringController::DefaultPath());
    if (!TestNotNull(TEXT("Game settings"),Source)) return false;
    // Keep the automation read-only. All edits below target a detached draft.
    const auto* Paper=Source->Choice("TakeSheet");
    const auto* Queue=Source->Choice("ReadQueue");
    const auto* Signal=Source->Event("Voice");
    if (!TestTrue(TEXT("Demo resource rows"),Paper && Queue && Signal && Source->Item("Bread") &&
        Source->Event("EVT_PRINT_03") && Source->Item(Paper->GrantItem) && Source->Item(Queue->GrantItem))) return false;
    TestTrue(TEXT("Fresh demo starts full and charges half units"),
        Source->Initial.Satiety==5.f && Source->Initial.Water==5.f &&
        Source->HourlyCost.Satiety==.5f && Source->HourlyCost.Water==.5f);
    TestTrue(TEXT("Independent devices from different branches"),
        !Source->bShowSanityByDefault && !Source->bShowTrustByDefault &&
        Source->Item(Paper->GrantItem)->bRevealSanity && !Source->Item(Paper->GrantItem)->bRevealTrust &&
        Source->Item(Queue->GrantItem)->bRevealTrust && !Source->Item(Queue->GrantItem)->bRevealSanity);
    TestTrue(TEXT("Spilled water costs half a point"),Signal->TriggerCost.Water==.5f);
    for(const auto& Problem : Source->CheckRules()) AddError(Problem);
    if (!TestTrue(TEXT("Current resource data"),Source->RulesVersion>=4 && Source->CheckRules().IsEmpty())) return false;
    FAuthoringDraft Draft;
    FString Error;
    if (!Draft.Load(Source,Error)) {AddError(Error);return false;}
    auto Reject=[&](const TCHAR* Reason,TFunctionRef<void(UShiftSettings&)> Edit){
        TestTrue(Reason,Draft.Edit(Edit) && !Draft.Validate().IsEmpty() && Draft.Undo() && !Draft.IsDirty());
    };
    Reject(TEXT("Meter quarter step"),[](auto& D){D.HourlyCost.Water=.25f;});
    Reject(TEXT("Nonfinite maximum"),[](auto& D){D.Initial.Satiety=std::numeric_limits<float>::quiet_NaN();});
    Reject(TEXT("Invalid event reward"),[](UShiftSettings& D){
        D.Events->FindRow<FDeskEventRow>("EVT_PRINT_03",TEXT("Test"))->GrantItem="MissingResource";});
    Reject(TEXT("A passive item cannot be consumed"),[](UShiftSettings& D){
        auto* Food=D.Items->FindRow<FSupplyRow>("Bread",TEXT("Test"));
        Food->bRevealTrust=true;
        Food->Restore.Satiety=1;
    });
    return true;
}
#endif
