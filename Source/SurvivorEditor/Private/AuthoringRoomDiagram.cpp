#include "SAuthoringWorkbench.h"
#include "Editor.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SBorder.h"

namespace
{
// Plan view of the 700 x 500 cm blockout. The map owns the 3D click bounds.
class SRoomGuide : public SLeafWidget
{
public:
    SLATE_BEGIN_ARGS(SRoomGuide) {}
    SLATE_END_ARGS()
    void Construct(const FArguments&,const FRoomCatalog& Map,const URoomProfile& Room,FName Camera,FName Selected)
    {
        SetClipping(EWidgetClipping::ClipToBounds);
        if (const auto* Entry=Map.Cameras.Find(Camera))
        {
            const auto* View=Room.FindView(Camera);
            Origin=Point(Entry->Position);
            Yaw=Entry->Rotation.Yaw;
            Angle=View && View->FieldOfView>0 ? View->FieldOfView : Entry->FieldOfView;
        }
        for (const auto& H : Room.Hotspots)
            if (const auto* Entry=Map.Volumes.Find(H.ActorId))
                Markers.Add(FMarker{Point(Entry->Position),H.bEnabled && H.FromZone==Camera,H.ActorId==Selected});
    }

    FVector2D ComputeDesiredSize(float) const override {return {300,248};}
    int32 OnPaint(const FPaintArgs&,const FGeometry& G,const FSlateRect&,FSlateWindowElementList& Out,
        int32 Layer,const FWidgetStyle&,bool) const override
    {
        const FVector2D Size=G.GetLocalSize();
        const double Scale=FMath::Min(Size.X/740.,Size.Y/540.);
        const FVector2D Center=Size*.5;
        auto Line=[&](FVector2D A,FVector2D B,FLinearColor Col,float Thickness=1.f){
            FSlateDrawElement::MakeLines(Out,Layer,G.ToPaintGeometry(),{FVector2f(Center+A*Scale),FVector2f(Center+B*Scale)},
                ESlateDrawEffect::None,Col,true,Thickness);
        };
        const FLinearColor Grid(.027f,.066f,.084f),Wall(.1f,.27f,.33f),Accent(1.f,.66f,.2f);
        for (int32 X=-350;X<=350;X+=50) Line({double(X),-250},{double(X),250},FMath::Abs(X)==350 ? Wall : Grid);
        for (int32 Y=-250;Y<=250;Y+=50) Line({-350,double(Y)},{350,double(Y)},FMath::Abs(Y)==250 ? Wall : Grid);
        if (Origin.IsSet())
        {
            const FVector2D O=Origin.GetValue();
            auto Ray=[&](double Offset,FLinearColor Color){
                const double R=FMath::DegreesToRadians(Yaw+Offset);
                const FVector2D Dir(FMath::Sin(R),-FMath::Cos(R));
                double Distance=1000.;
                if (FMath::Abs(Dir.X)>1.e-5) Distance=FMath::Min(Distance,((Dir.X>0 ? 350. : -350.)-O.X)/Dir.X);
                if (FMath::Abs(Dir.Y)>1.e-5) Distance=FMath::Min(Distance,((Dir.Y>0 ? 250. : -250.)-O.Y)/Dir.Y);
                Line(O,O+Dir*Distance,Color,1.5f);
            };
            Ray(-Angle*.5,Accent); Ray(Angle*.5,Accent); Ray(0,Wall);
            Line(O-FVector2D(12,0),O+FVector2D(12,0),Accent,3);
            Line(O-FVector2D(0,12),O+FVector2D(0,12),Accent,3);
        }
        for (const auto& M : Markers)
        {
            const FLinearColor Color=M.bSelected ? Accent : M.bActive ? FLinearColor(.08f,.87f,.69f) : Wall;
            const double Radius=M.bSelected ? 14 : 8;
            for (int32 X : {-1,1}) for (int32 Y : {-1,1})
                Line(M.Position+FVector2D(X*Radius,0),M.Position+FVector2D(0,Y*Radius),Color,M.bSelected ? 3.f : 2.f);
        }
        return Layer;
    }
private:
    struct FMarker { FVector2D Position; bool bActive; bool bSelected; };
    static FVector2D Point(const FVector& P){return {P.Y,-P.X};}
    TArray<FMarker> Markers;
    TOptional<FVector2D> Origin;
    double Yaw=0;
    float Angle=0;
};
}

void SAuthoringWorkbench::RoomDiagram(int32 Column,bool bCamera)
{
    const auto* Profile=C.Draft.Room();
    const auto* Hot=bCamera ? nullptr : Profile->FindHotspot(C.HotspotId);
    const auto Camera=Hot ? Hot->FromZone : C.ViewId;
    auto Menu=SNew(SVerticalBox);
    for (FName View : URoomProfile::Views())
    {
        const FString Name=FRoomCatalog::ViewLabel(View);
        auto Row=SNew(SHorizontalBox);
        int32 Count=0;
        TArray<FString> PanelLabels;
        if (!bCamera) Menu->AddSlot().AutoHeight().Padding(1,6,1,3)[Label(Name,11,true)];
        for (const auto& Spot : Profile->Hotspots)
        {
            if (Spot.FromZone!=View) continue;
            FString Caption=FRoomCatalog::PanelLabel(Spot.Station);
            if (bCamera)
            {
                if (Spot.bEnabled) PanelLabels.AddUnique(Caption);
                continue;
            }
            if (Count++%2==0)
            {
                Row=SNew(SHorizontalBox);
                Menu->AddSlot().AutoHeight()[Row];
            }
            if (!Spot.bEnabled) Caption=TEXT("× ")+Caption;
            Row->AddSlot().Padding(1)[Button(Caption,[this,Id=Spot.ActorId]{C.SelectHotspot(Id);},C.HotspotId==Spot.ActorId)];
        }
        if (bCamera)
        {
            Menu->AddSlot().AutoHeight().Padding(0,4)[Button(Name,[this,View]{C.ViewId=View;},Camera==View)];
            Menu->AddSlot().AutoHeight().Padding(0,1,0,8)[Label(FString::Join(PanelLabels,TEXT("、")))];
        }
    }
    Menu->AddSlot().AutoHeight().Padding(0,8,0,0)[Label(TEXT("俯视图每格 50 cm。金色为视野边界及选中点，绿色为此视角的热点。"),9)];
    Add(Column,SNew(SBorder).Padding(8).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
        .BorderBackgroundColor(FLinearColor(.009f,.024f,.036f))
        [SNew(SHorizontalBox)
            +SHorizontalBox::Slot().FillWidth(1.23f).Padding(0,0,8,0)
                [SNew(SRoomGuide,C.RoomMap,*Profile,Camera,Hot ? Hot->ActorId : NAME_None)]
            +SHorizontalBox::Slot().VAlign(VAlign_Center)[Menu]]);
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
