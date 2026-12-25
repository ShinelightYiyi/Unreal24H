#include "RoomCatalog.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Controller/OfficeController.h"
#include "JsonObjectConverter.h"
#include "Misc/AutomationTest.h"
#include "Misc/PackageName.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FRoomDefaultsTest,"Survivor.Authoring.RoomDefaults",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::ProductFilter)

bool FRoomDefaultsTest::RunTest(const FString&)
{
    FRoomCatalog Map;
    Map.Read();
    for (const auto& Issue : Map.Issues) AddError(Issue);
    if (!Map.Issues.IsEmpty()) return false;
    auto* Rules=LoadObject<UShiftSettings>(nullptr,TEXT("/Game/Survivor/Data/DA_GameSettings.DA_GameSettings"));
    if (!TestNotNull(TEXT("Rules"),Rules)) return false;
    auto* ModeClass=LoadClass<AOfficeMode>(nullptr,TEXT("/Game/Survivor/Blueprints/BP_OfficeMode.BP_OfficeMode_C"));
    if (!TestNotNull(TEXT("Office mode"),ModeClass)) return false;
    const auto* Mode=ModeClass->GetDefaultObject<AOfficeMode>();
    for (const auto& Pair : Map.Cameras)
        AddInfo(FString::Printf(TEXT("ROOM_CAMERA %s %s %s %.1f"),*Pair.Key.ToString(),*Pair.Value.Position.ToString(),
            *Pair.Value.Rotation.ToString(),Pair.Value.FieldOfView));
    for (const auto& Pair : Map.Volumes)
    {
        const auto* Hot=CastChecked<ARoomHotspot>(Pair.Value.Actor.Get());
        AddInfo(FString::Printf(TEXT("ROOM_BINDING %s %s %s => %s %s %s"),*Pair.Key.ToString(),*Pair.Value.Position.ToString(),
            *Hot->FromZone.ToString(),*Hot->TargetZone.ToString(),*URoomProfile::StationName(Hot->Station).ToString(),*Hot->Prompt));
    }
    const FString PackageName=FPackageName::ObjectPathToPackageName(FString(URoomProfile::Path()));
    if (FParse::Param(FCommandLine::Get(),TEXT("CreateRoomDefaults")) && !FPackageName::DoesPackageExist(PackageName))
    {
        // Explicit, create-only migration. Never regenerate an author's existing profile.
        auto* Package=CreatePackage(*PackageName);
        auto* Profile=NewObject<URoomProfile>(Package,TEXT("DA_RoomProfile"),RF_Public|RF_Standalone);
        Profile->EventStations=Mode->EventStations;
        Profile->FadeOut=Mode->CameraStyle.FadeOut;
        Profile->FadeIn=Mode->CameraStyle.FadeIn;
        Profile->BlackHold=Mode->CameraStyle.BlackHold;
        Profile->HourDisplaySeconds=Mode->CameraStyle.HourDisplaySeconds;
        Profile->EventSoundDelay=Mode->CameraStyle.EventSoundDelay;
        for (const auto& Pair : Map.Volumes)
        {
            const auto* Hot=CastChecked<ARoomHotspot>(Pair.Value.Actor.Get());
            auto& H=Profile->Hotspots.AddDefaulted_GetRef();
            H.ActorId=Pair.Key; H.Prompt=Hot->Prompt; H.FromZone=Hot->FromZone;
            H.Station=Hot->Station;
        }
        for (FName Name : URoomProfile::Views())
        {
            auto& View=Profile->Transitions.AddDefaulted_GetRef();
            View.CameraId=Name;
            View.ReturnView=Name=="Desk" ? "Door" : "Desk";
        }
        using S=EDeskStation;
        for (S Station : {S::Clock,S::Terminal,S::Board,S::Phone,S::Printer,S::Supplies,S::Notebook,S::Power,S::Door,S::Rest})
        {
            auto& Panel=Profile->Panels.AddDefaulted_GetRef();
            Panel.Station=Station;
            Panel.Shortcut=Station<=S::Notebook ? int32(Station) : Station==S::Power ? 8 : 0;
            for (auto Verb : URoomProfile::PanelVerbs(Station))
                for (FName Id : Rules->Actions->GetRowNames())
                    if (Rules->Action(Id)->Verb==Verb) Panel.Actions.Add(Id);
        }
        auto& Cut=Profile->Cues.Add("PrinterInspection");
        Cut.Hook=EPresentationHook::StationOpened;
        Cut.MatchId="Printer"; Cut.RequiredEvent="EVT_PRINT_03";
        Cut.bBuiltIn=true; Cut.CameraId="Desk"; Cut.FieldOfView=52.f;
        Cut.HoldSeconds=.32f; Cut.TimeoutSeconds=2.f; Cut.bOncePerRun=true;
        const auto Errors=Profile->Check(*Rules);
        for (const auto& Issue : Errors) AddError(Issue);
        if (!Errors.IsEmpty()) return false;
        FSavePackageArgs Args;
        Args.TopLevelFlags=RF_Public|RF_Standalone;
        const FString File=FPackageName::LongPackageNameToFilename(PackageName,FPackageName::GetAssetPackageExtension());
        if (!TestTrue(TEXT("Create profile in UE"),UPackage::SavePackage(Package,Profile,*File,Args))) return false;
    }
    auto* Actual=URoomProfile::LoadDefault();
    if (!TestNotNull(TEXT("Room asset"),Actual)) return false;
    TestTrue(TEXT("Real map bindings"),Map.Check(*Actual).IsEmpty());
    TestTrue(TEXT("Room configuration"),Actual->Check(*Rules).IsEmpty());
    TestTrue(TEXT("Two physical views, each turns to the other"),
        Map.Cameras.Num()==2 && Actual->Transitions.Num()==2 &&
        Actual->FindView("Desk") && Actual->FindView("Desk")->ReturnView=="Door" &&
        Actual->FindView("Door") && Actual->FindView("Door")->ReturnView=="Desk");
    TestTrue(TEXT("Default room has ten physical interactions"),Actual->Hotspots.Num()==10 && Map.Volumes.Num()==10);
    TestEqual(TEXT("Left half-turn"),FRoomTransition::SignedTurnDegrees(0,180,false),-180.f);
    TestEqual(TEXT("Right half-turn"),FRoomTransition::SignedTurnDegrees(180,0,true),180.f);
    TestEqual(TEXT("Left across the yaw boundary"),FRoomTransition::SignedTurnDegrees(-175,170,false),-15.f);
    TestEqual(TEXT("Right even if the left arc is shorter"),FRoomTransition::SignedTurnDegrees(-175,170,true),345.f);
    TestEqual(TEXT("Matching yaw needs no full spin"),FRoomTransition::SignedTurnDegrees(-180,180,true),0.f);
    const auto Linear=FRoomTurnCurve::Preset(ERoomTurnPreset::Linear);
    const auto Smooth=FRoomTurnCurve::Preset(ERoomTurnPreset::Smooth);
    TestTrue(TEXT("Smoothstep and linear differ at quarter time"),
        FMath::IsNearlyEqual(Smooth.Evaluate(.25f),.15625f,1.e-6f) && FMath::IsNearlyEqual(Linear.Evaluate(.25f),.25f,1.e-6f));
    TestTrue(TEXT("Fast and slow starts bracket the midpoint"),
        FRoomTurnCurve::Preset(ERoomTurnPreset::EaseOut).Evaluate(.5f)>.5f &&
        FRoomTurnCurve::Preset(ERoomTurnPreset::EaseIn).Evaluate(.5f)<.5f);
    FRoomTurnCurve Vertical;
    Vertical.X1=Vertical.X2=0;
    TestTrue(TEXT("Invert time before reading progress, including vertical handles"),
        FMath::IsNearlyEqual(Vertical.Evaluate(.125f),.5f,1.e-6f) && Vertical.Evaluate(-1)==0 && Vertical.Evaluate(2)==1);
    for (const auto& V:Actual->Transitions)
        TestTrue(TEXT("Default unobscured smooth turn into ")+V.CameraId.ToString(),
            V.BlendSeconds==.45f && V.FadeSeconds==0 && V.FadeOpacity==0 && V.HoldSeconds==0 &&
            FMath::IsNearlyEqual(V.Curve.Evaluate(.25f),.15625f,1.e-6f));
    for (const auto& H : Actual->Hotspots)
    {
        const bool bAtDoor=H.Station==EDeskStation::Door || H.Station==EDeskStation::Power;
        TestTrue(TEXT("Panel opens without additional travel: ")+H.ActorId.ToString(),
            H.bEnabled && H.TargetZone.IsNone() && H.FromZone==(bAtDoor ? "Door" : "Desk"));
    }
    auto* Preview=NewObject<URoomProfile>();
    if (!TestTrue(TEXT("Parse the rehearsal document"),
        FJsonObjectConverter::JsonObjectStringToUStruct(Actual->Snapshot(false),Preview,CPF_Edit,CPF_Transient))) return false;
    TestTrue(TEXT("Preview retains bindings, colors, camera settings and clips"),
        Preview->Check(*Rules).IsEmpty() && Actual->Snapshot(false)==Preview->Snapshot(false));
    if (!TestTrue(TEXT("One turn arrow on each view"),Preview->Transitions.Num()==2)) return false;
    auto& ChangedArrow=Preview->Transitions[0].Arrow;
    ChangedArrow.Side=ERoomArrowSide::Left;
    ChangedArrow.HitWidth=7.25f;
    ChangedArrow.CenterY=54.f;
    ChangedArrow.HoverTint=FLinearColor(.1f,.3f,.5f);
    ChangedArrow.HoverSeconds=0.f;
    Preview->Transitions[0].Curve=FRoomTurnCurve::Preset(ERoomTurnPreset::EaseIn);
    Preview->Transitions[0].Curve.Y1=.15f;
    Preview->Transitions[0].BlendSeconds=.73f;
    auto* Restored=NewObject<URoomProfile>();
    const FString Custom=Preview->Snapshot(false);
    TestTrue(TEXT("Custom turn curve, duration and arrow survive rehearsal export"),
        Custom!=Actual->Snapshot(false) &&
        FJsonObjectConverter::JsonObjectStringToUStruct(Custom,Restored,CPF_Edit,CPF_Transient) &&
        Restored->Check(*Rules).IsEmpty() && Restored->Snapshot(false)==Custom);
    auto Bad=[&](const TCHAR* What, TFunctionRef<void(URoomProfile&)> Mutate)
    {
        auto* Profile=DuplicateObject<URoomProfile>(Actual,GetTransientPackage());
        Mutate(*Profile);
        TestFalse(What,Profile->Check(*Rules).IsEmpty());
    };
    Bad(TEXT("A hotspot cannot move the player"),[](auto& P){
        for(auto& H:P.Hotspots) if(H.Station==EDeskStation::Rest) H.TargetZone="Door";});
    Bad(TEXT("Physical panel entrance required"),[](auto& P){
        for(auto& H:P.Hotspots) if(H.Station==EDeskStation::Power) H.bEnabled=false;});
    Bad(TEXT("Shortcut conflict"),[](auto& P){for(auto& Panel:P.Panels) Panel.Shortcut=1;});
    Bad(TEXT("Reject crossed time handles"),[](auto& P){P.Transitions[0].Curve.X1=.9f;});
    Bad(TEXT("Reject reversing progress"),[](auto& P){P.Transitions[1].Curve.Y1=.9f; P.Transitions[1].Curve.Y2=.8f;});
    Bad(TEXT("Reject handles outside the graph"),[](auto& P){P.Transitions[1].Curve.Y2=1.2f;});
    Bad(TEXT("Reject negative turn duration"),[](auto& P){P.Transitions[0].BlendSeconds=-.1f;});
    Bad(TEXT("The arrow cannot point to its own view"),[](auto& P){
        for(auto& V:P.Transitions) if(V.CameraId=="Desk") V.ReturnView="Desk";});
    Bad(TEXT("Arrow cannot have an empty target"),[](auto& P){P.Transitions[0].Arrow.HitWidth=0;});
    Bad(TEXT("Arrow center must stay within the play area"),[](auto& P){P.Transitions[1].Arrow.CenterY=90;});
    Bad(TEXT("A fully transparent arrow is invalid"),[](auto& P){P.Transitions[0].Arrow.Opacity=0;});
    Bad(TEXT("Reject invalid hover colors"),[](auto& P){P.Transitions[1].Arrow.HoverTint.G=2;});
    Bad(TEXT("Reject invalid hover duration"),[](auto& P){P.Transitions[0].Arrow.HoverSeconds=-.1f;});
    Bad(TEXT("A panel is not a camera target"),[](auto& P){
        auto& Cue=P.Cues.Add("Invalid"); Cue.bEnabled=true; Cue.bBuiltIn=true;
        Cue.Hook=EPresentationHook::ZoneEntered; Cue.MatchId="Power";});
    Bad(TEXT("Reject unknown target"),[](auto& P){
        auto& Cue=P.Cues.Add("Invalid"); Cue.bBuiltIn=true; Cue.Hook=EPresentationHook::StationOpened; Cue.MatchId="Missing";});
    Bad(TEXT("No unbounded clips"),[](auto& P){
        auto& Cue=P.Cues.Add("Invalid"); Cue.bBuiltIn=true; Cue.TimeoutSeconds=0;});
    return true;
}
#endif
