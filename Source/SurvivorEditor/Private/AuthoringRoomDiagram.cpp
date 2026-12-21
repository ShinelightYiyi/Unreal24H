#include "SAuthoringWorkbench.h"
#include "Editor.h"
#include "Widgets/Layout/SConstraintCanvas.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"

namespace
{
// Orthographic guide in room coordinates. The five button groups are hit targets,
// not replacement click bounds. Only the level defines actual 3D intersections.
class SRoomGuide : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SRoomGuide) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&,const FRoomEntry* Entry,float FOV)
    {
        if (Entry) {Origin=Entry->Position; Yaw=Entry->Rotation.Yaw; Angle=FOV;}
    }

    FVector2D ComputeDesiredSize(float) const override {return {340,280};}
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        const FVector2D Size=G.GetLocalSize();
        auto Line=[&](FVector2D A,FVector2D B,FLinearColor Col,float Thickness=1.f){
            FSlateDrawElement::MakeLines(Out,Layer,G.ToPaintGeometry(),{FVector2f(A*Size),FVector2f(B*Size)},
                ESlateDrawEffect::None,Col,true,Thickness);
        };
        const FLinearColor Grid(.027f,.066f,.084f),Wall(.1f,.27f,.33f),Accent(1.f,.66f,.2f);
        for (int32 I=0;I<=24;++I) Line({I/24.,0},{I/24.,1},Grid);
        for (int32 I=0;I<=12;++I) Line({0,I/12.},{1,I/12.},Grid);
        auto Box=[&](double X,double Y,double W,double H){
            Line({X,Y},{X+W,Y},Wall); Line({X,Y},{X,Y+H},Wall);
            Line({X+W,Y},{X+W,Y+H},Wall); Line({X,Y+H},{X+W,Y+H},Wall);
        };
        Box(.012,.018,.976,.964);
        Box(.032,.05,.446,.338);
        Box(.726,.33,.23,.345);
        Box(.051,.767,.32,.19);
        Box(.574,.767,.32,.19);
        if (Origin.IsSet())
        {
            const auto P=Origin.GetValue();
            const FVector2D O(.5+P.Y/800.,.5-P.X/620.);
            if (Angle>0)
            {
                auto Point=[&](float Offset){
                    const double R=FMath::DegreesToRadians(Yaw+Offset);
                    return O+FVector2D(FMath::Sin(R)*.24,-FMath::Cos(R)*.31);
                };
                const float Half=Angle*.5f;
                Line(O,Point(-Half),Accent); Line(O,Point(Half),Accent);
                for(int32 I=0;I<18;++I) Line(Point(-Half+Angle*I/18),Point(-Half+Angle*(I+1)/18),Accent);
                Line(O,Point(0),Accent,2);
            }
            Line(O-FVector2D(.014,0),O+FVector2D(.014,0),Accent,3);
            Line(O-FVector2D(0,.03),O+FVector2D(0,.03),Accent,3);
        }
        return Layer;
    }
private:
    TOptional<FVector> Origin;
    double Yaw=0;
    float Angle=0;
};
}

void SAuthoringWorkbench::RoomDiagram(int32 Column,bool bCamera)
{
    const auto* Profile=C.Draft.Room();
    const auto* Selected=bCamera ? C.RoomMap.Cameras.Find(C.ViewId) : C.RoomMap.Volumes.Find(C.HotspotId);
    const auto* View=Profile->FindView(C.ViewId);
    const float Angle=bCamera && Selected ? (View && View->FieldOfView>0 ? View->FieldOfView : Selected->FieldOfView) : 0;
    auto Canvas=SNew(SConstraintCanvas);
    Canvas->AddSlot().Anchors(FAnchors(0,0,1,1)).Offset(FMargin(0))[SNew(SRoomGuide,Selected,Angle)];
    auto Group=[&](FName Zone,const TCHAR* Text,float X,float Y,float W,float H){
        auto Slots=SNew(SVerticalBox);
        Canvas->AddSlot().Anchors(FAnchors(X,Y,X+W,Y+H)).Offset(FMargin(0))[Slots];
        if (bCamera)
        {
            Slots->AddSlot().AutoHeight()[Button(Text,[this,Zone]{C.ViewId=Zone;},C.ViewId==Zone)];
            return;
        }
        auto Row=SNew(SHorizontalBox);
        int32 Count=0;
        for (const auto& Spot : Profile->Hotspots)
        {
            if (Spot.FromZone!=Zone) continue;
            if (Count%3==0 || Zone=="Sofa")
            {
                Row=SNew(SHorizontalBox);
                Slots->AddSlot().AutoHeight()[Row];
            }
            FString Name=Spot.Prompt;
            int32 Slash;
            if (Name.FindChar('/',Slash)) Name.LeftInline(Slash);
            Name.TrimStartAndEndInline();
            if (Name.Len()>6) Name=Name.Left(5)+TEXT("…");
            if (Zone=="Hall")
            {
                FString Index=Spot.ActorId.ToString();
                if (Index.RemoveFromStart(TEXT("RoomHotspot_"))) Name=TEXT("#")+Index+TEXT("  ")+Name;
            }
            if (!Spot.bEnabled) Name=TEXT("× ")+Name;
            Row->AddSlot().Padding(1)[Button(Name,[this,Id=Spot.ActorId]{C.SelectHotspot(Id);},C.HotspotId==Spot.ActorId)];
            ++Count;
        }
    };
    Group("Desk",TEXT("工作桌"),.04f,.081f,bCamera?.17f:.43f,.30f);
    Group("Door",TEXT("门口"),.07f,.80f,.267f,.16f);
    Group("Power",TEXT("配电箱"),.59f,.80f,.28f,.16f);
    Group("Sofa",TEXT("休息区"),.736f,.385f,.208f,.27f);
    if (bCamera)
    {
        Group("HallDesk",TEXT("中央 · 工作桌"),.49f,.17f,.195f,.15f);
        Group("HallSofa",TEXT("中央 · 沙发"),.49f,.425f,.195f,.15f);
        Group("Hall",TEXT("中央 · 门口"),.30f,.6f,.195f,.15f);
    }
    else Group("Hall",TEXT("中央"),.11f,.425f,.593f,.315f);
    Add(Column,SNew(SBox).HeightOverride(280)
        [SNew(SBorder).Padding(4).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(.009f,.024f,.036f))[Canvas]]);
}

void SAuthoringWorkbench::LocateRoom(int32 Column,const FRoomEntry& Entry)
{
    const auto P=Entry.Position;
    auto Actor=Entry.Actor;
    const bool bOpen=Actor.IsValid() && GEditor && Actor->GetWorld()==GEditor->GetEditorWorldContext().World();
    Add(Column,SNew(SHorizontalBox)
        +SHorizontalBox::Slot().VAlign(VAlign_Center)[Label(FString::Printf(TEXT("%s    /    X %.0f    Y %.0f    Z %.0f  cm"),
            *Entry.ActorId.ToString(),P.X,P.Y,P.Z),9)]
        +SHorizontalBox::Slot().AutoWidth()[Button(bOpen ? TEXT("定位关卡物件") : TEXT("打开白盒后可定位"),[Actor]{
            if (!GEditor || GEditor->PlayWorld || !Actor.IsValid() || Actor->GetWorld()!=GEditor->GetEditorWorldContext().World()) return;
            GEditor->SelectNone(false,true);
            GEditor->SelectActor(Actor.Get(),true,true);
            GEditor->MoveViewportCamerasToActor(*Actor.Get(),true);
        },false,bOpen)]);
}
