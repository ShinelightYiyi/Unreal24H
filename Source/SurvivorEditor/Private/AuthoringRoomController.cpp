#include "AuthoringController.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/FileHelper.h"

void FAuthoringController::SelectHotspot(FName Id)
{
    if (const auto* Binding=Draft.Room()->FindHotspot(Id))
    {
        HotspotId=Id;
        if (Binding->TargetZone.IsNone()) RoomPanel=Binding->Station;
    }
}

bool FAuthoringController::EditRoom(TFunctionRef<void(URoomProfile&)> Change)
{
    if (!Draft.EditRoom(Change)) return false;
    Changed();
    return true;
}

bool FAuthoringController::PreviewRoom(bool bSingleCue)
{
    const auto* Room=Draft.Room();
    auto Errors=Problems();
    if (!Errors.IsEmpty()) {Message(Errors[0],true); return false;}
    if (!Room->Check(*Original).IsEmpty())
    {
        Message(TEXT("排练读取已保存的玩法。请先应用新行动或新事件，再使用引用它们的房间草稿。"),true);
        return false;
    }
    FName Camera=ViewId;
    if (Page==EWorkbenchPage::Space)
        if (const auto* Spot=Room->FindHotspot(HotspotId))
            Camera=Spot->FromZone=="Hall" ? (Spot->TargetZone=="Desk" ? "HallDesk" :
                Spot->TargetZone=="Sofa" ? "HallSofa" : "Hall") : Spot->FromZone;
    if (bSingleCue)
    {
        const auto* Cue=Room->Cues.Find(CueId);
        if (!Cue || !ValidId(CueId.ToString()) || (!Cue->bBuiltIn && Cue->Clip.IsNull()))
        {
            Message(TEXT("请检查演绎 ID 和片段绑定。"),true);
            return false;
        }
        if (Cue->bBuiltIn && !Cue->CameraId.IsNone()) Camera=Cue->CameraId;
    }
    if (!URoomProfile::Views().Contains(Camera)) {Message(TEXT("机位不存在。"),true);return false;}
    const FGuid Token=FGuid::NewGuid();
    const FString File=URoomProfile::PreviewFile(Token);
    const FString Body=Room->Snapshot(false);
    IFileManager::Get().MakeDirectory(*FPaths::GetPath(File),true);
    if (Body.IsEmpty() || !FFileHelper::SaveStringToFile(Body,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        Message(TEXT("房间排练文件写入失败。"),true); return false;
    }
    const FString Log=FPaths::ConvertRelativePathToFull(FPaths::ProjectLogDir()/FPaths::GetBaseFilename(File)+TEXT(".log"));
    FString Args=FString::Printf(TEXT("\"%s\" /Game/Survivor/Maps/L_RoomBlockout -game -windowed -ResX=1440 -ResY=810 ")
        TEXT("-NoLiveCoding -NoP4 -NoSplash -RoomPreview=%s -RoomCamera=%s -abslog=\"%s\" ")
        TEXT("-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False"),
        *FPaths::ConvertRelativePathToFull(FPaths::GetProjectFilePath()),*Token.ToString(EGuidFormats::Digits),*Camera.ToString(),*Log);
    if (bSingleCue) Args+=TEXT(" -RoomCue=")+CueId.ToString();
    FProcHandle Handle=FPlatformProcess::CreateProc(FPlatformProcess::ExecutablePath(),*Args,true,false,false,nullptr,0,nullptr,nullptr);
    if (!Handle.IsValid())
    {
        IFileManager::Get().Delete(*File);
        Message(TEXT("排练窗口启动失败。"),true); return false;
    }
    FPlatformProcess::CloseProc(Handle);
    Message(TEXT("正在独立窗口排练房间草稿，玩法使用已保存版本。关闭窗口即结束，正式存档隔离。"));
    return true;
}
