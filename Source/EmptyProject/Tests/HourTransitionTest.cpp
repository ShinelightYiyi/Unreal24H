#include "View/OfficeCamera.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FHourTransitionTest, "Survivor.Presentation.HourTransition",
    EAutomationTestFlags::ClientContext | EAutomationTestFlags::ProductFilter)

bool FHourTransitionTest::RunTest(const FString&)
{
    FOfficeCameraStyle Style;
    FHourTransition Clock(Style,2,true);
    TestTrue(TEXT("Start on the previous view"),Clock.Hour==2 && Clock.IsActive() &&
        Clock.BlackOpacity()==0 && Clock.TimeOpacity()==0);
    TestFalse(TEXT("Fade to black silently"),Clock.Advance(.2f));
    TestTrue(TEXT("Black frame before the new time"),Clock.BlackOpacity()==1 && Clock.TimeOpacity()==0);
    TestFalse(TEXT("The time precedes the event cue"),Clock.Advance(.45f));
    TestTrue(TEXT("Time alone on fully opaque black"),Clock.BlackOpacity()==1 && Clock.TimeOpacity()==1);
    TestTrue(TEXT("Crossing the sound offset fires once"),Clock.Advance(.2f));
    TestFalse(TEXT("No repeat during the reveal"),Clock.Advance(.6f));
    TestTrue(TEXT("Fade the time out with the curtain"),Clock.BlackOpacity()>0 && Clock.BlackOpacity()<1 &&
        Clock.TimeOpacity()==Clock.BlackOpacity());
    TestFalse(TEXT("A long frame finishes once"),Clock.Advance(3.f));
    TestTrue(TEXT("Clear the overlay"),!Clock.IsActive() && Clock.BlackOpacity()==0 &&
        Clock.TimeOpacity()==0 && !Clock.Advance(1.f));

    FHourTransition Quiet(Style,24,false);
    TestTrue(TEXT("A quiet last hour is still shown"),!Quiet.Advance(1.f) && Quiet.Hour==24 &&
        Quiet.TimeOpacity()==1 && !Quiet.bSoundTriggered);
    TestFalse(TEXT("A quiet hour never emits a late cue"),Quiet.Advance(2.f));

    Style.FadeOut = Style.BlackHold = Style.FadeIn = 0.f;
    Style.HourDisplaySeconds = .25f;
    Style.EventSoundDelay = .1f;
    FHourTransition Cut(Style,3,true);
    TestTrue(TEXT("Zero fades cut directly to black"),Cut.BlackOpacity()==1 && Cut.TimeOpacity()==0);
    TestTrue(TEXT("Custom delay and display length"),!Cut.Advance(.06f) && Cut.TimeOpacity()>0 &&
        Cut.Advance(.06f) && Cut.TimeOpacity()==1 && !Cut.Advance(.14f) && !Cut.IsActive());
    return true;
}
#endif
