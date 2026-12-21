#include "AuthoringDraft.h"
#include "AuthoringCase.h"

#include "DataTableEditorUtils.h"
#include "Editor.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/PackageName.h"
#include "UObject/Linker.h"
#include "UObject/LinkerInstancingContext.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "UObject/UnrealType.h"

namespace SurvivorAuthoring
{
struct FTableBinding
{
    const TCHAR* Label;
    TObjectPtr<UDataTable> UShiftSettings::* Table;
    UScriptStruct* (*RowType)();
};

static const FTableBinding Tables[] = {
    { TEXT("物资"), &UShiftSettings::Items, &FSupplyRow::StaticStruct },
    { TEXT("行动"), &UShiftSettings::Actions, &FDeskActionRow::StaticStruct },
    { TEXT("人物"), &UShiftSettings::Characters, &FPersonRow::StaticStruct },
    { TEXT("线索"), &UShiftSettings::Clues, &FCaseClueRow::StaticStruct },
    { TEXT("事件"), &UShiftSettings::Events, &FDeskEventRow::StaticStruct },
    { TEXT("选项"), &UShiftSettings::Options, &FDeskChoiceRow::StaticStruct }
};

template<class T>
T* Detached(T* Asset)
{
    const FName Name = MakeUniqueObjectName(GetTransientPackage(), Asset->GetClass());
    T* Copy = DuplicateObject<T>(Asset, GetTransientPackage(), Name);
    Copy->ClearFlags(RF_Public | RF_Standalone | RF_Transactional);
    Copy->SetFlags(RF_Transient);
    return Copy;
}

static TStrongObjectPtr<UShiftSettings> CloneRules(UShiftSettings* Source)
{
    TStrongObjectPtr<UShiftSettings> Copy(Detached(Source));
    for (const FTableBinding& Binding : Tables)
        Copy.Get()->*Binding.Table = Detached((Source->*Binding.Table).Get());
    return Copy;
}

static bool EditableValue(const UStruct* Type, const FProperty* Property)
{
    // Preserve the fixed table bindings. Room fields include soft asset references.
    return Property->HasAnyPropertyFlags(CPF_Edit) &&
        (Type != UShiftSettings::StaticClass() || !Property->IsA<FObjectPropertyBase>());
}

static FString ValueText(const FProperty* Property, const void* Value)
{
    FString Text;
    Property->ExportTextItem_Direct(Text, Value, nullptr, nullptr, PPF_None);
    return Text;
}

// Report only the changed subfield of a transition, hotspot or cue. Showing an
// entire reflected map for each slider edit makes the save review unreadable.
static void DescribeRoomChange(const FProperty* P, const void* A, const void* B, const FString& Path, TArray<FString>& Lines)
{
    if (!A || !B)
    {
        Lines.Add(FString(A ? TEXT("删除 ") : TEXT("新增 ")) + Path + TEXT("  ") + ValueText(P, A ? A : B));
        return;
    }
    if (P->Identical(A,B)) return;
    const int32 Start = Lines.Num();
    if (const auto* Array = CastField<FArrayProperty>(P))
    {
        FScriptArrayHelper Old(Array,A), New(Array,B);
        for (int32 I = 0; I < FMath::Max(Old.Num(),New.Num()); ++I)
            DescribeRoomChange(Array->Inner, Old.IsValidIndex(I) ? Old.GetRawPtr(I) : nullptr,
                New.IsValidIndex(I) ? New.GetRawPtr(I) : nullptr, Path + FString::Printf(TEXT("[%d]"),I), Lines);
    }
    else if (const auto* Map = CastField<FMapProperty>(P))
    {
        FScriptMapHelper Old(Map,A), New(Map,B);
        for (auto It = Old.CreateIterator(); It; ++It)
        {
            const auto* Key = Old.GetKeyPtr(It);
            DescribeRoomChange(Map->ValueProp, Old.GetValuePtr(It), New.FindValueFromHash(Key),
                Path + TEXT("/") + ValueText(Map->KeyProp,Key), Lines);
        }
        for (auto It = New.CreateIterator(); It; ++It)
        {
            const auto* Key = New.GetKeyPtr(It);
            if (!Old.FindValueFromHash(Key))
                DescribeRoomChange(Map->ValueProp, nullptr, New.GetValuePtr(It),
                    Path + TEXT("/") + ValueText(Map->KeyProp,Key), Lines);
        }
    }
    else if (const auto* Struct = CastField<FStructProperty>(P))
    {
        for (TFieldIterator<FProperty> It(Struct->Struct); It; ++It)
            DescribeRoomChange(*It, It->ContainerPtrToValuePtr<void>(A), It->ContainerPtrToValuePtr<void>(B),
                Path + TEXT(".") + It->GetName(), Lines);
    }
    if (Lines.Num()==Start)
        Lines.Add(Path + TEXT("  ") + ValueText(P,A) + TEXT(" → ") + ValueText(P,B));
}

static bool FieldsDiffer(const UStruct* Type, const void* Before, const void* After, const FString& Path, TArray<FString>* Lines)
{
    bool bChanged = false;
    for (TFieldIterator<FProperty> It(Type, EFieldIterationFlags::None); It; ++It)
    {
        if (Type->IsA<UClass>() && !EditableValue(Type,*It)) continue;
        if (It->Identical_InContainer(Before, After)) continue;
        if (!Lines) return true;
        const FString Field = Path + TEXT(".") + It->GetName();
        const void* A = It->ContainerPtrToValuePtr<void>(Before);
        const void* B = It->ContainerPtrToValuePtr<void>(After);
        if (Type == URoomProfile::StaticClass()) DescribeRoomChange(*It,A,B,Field,*Lines);
        else Lines->Add(Field + TEXT("  ") + ValueText(*It,A) + TEXT(" → ") + ValueText(*It,B));
        bChanged = true;
    }
    return bChanged;
}

static bool TableDiffers(const UDataTable* Before, const UDataTable* After, const TCHAR* Label, TArray<FString>* Lines)
{
    if (!After || !Before || After->GetRowStruct() != Before->GetRowStruct())
    {
        if (Lines) Lines->Add(FString(Label) + TEXT(" 表绑定或行结构不一致"));
        return true;
    }
    bool bChanged = false;
    for (const auto& Row : Before->GetRowMap())
    {
        const uint8* Data = After->GetRowMap().FindRef(Row.Key);
        const FString Path = Lines ? FString(Label) + TEXT("/") + Row.Key.ToString() : FString();
        if (!Data)
        {
            if (!Lines) return true;
            Lines->Add(TEXT("删除 ") + Path);
            bChanged = true;
        }
        else if (FieldsDiffer(Before->GetRowStruct(), Row.Value, Data, Path, Lines))
        {
            if (!Lines) return true;
            bChanged = true;
        }
    }
    for (const auto& Row : After->GetRowMap())
    {
        if (Before->GetRowMap().Contains(Row.Key)) continue;
        if (!Lines) return true;
        Lines->Add(FString::Printf(TEXT("新增 %s/%s"), Label, *Row.Key.ToString()));
        bChanged = true;
    }
    if (!bChanged && Before->GetRowNames() != After->GetRowNames())
    {
        if (Lines) Lines->Add(FString(Label) + TEXT(" 调整行顺序"));
        return true;
    }
    return bChanged;
}

static bool AssetDiffers(const UObject* A, const UObject* B)
{
    if (auto* Table = Cast<UDataTable>(A))
        return TableDiffers(Table, CastChecked<UDataTable>(B), TEXT(""), nullptr);
    const auto* Type = A->IsA<URoomProfile>() ? URoomProfile::StaticClass() : UShiftSettings::StaticClass();
    return FieldsDiffer(Type,A,B,FString(),nullptr);
}

static FString FileFor(const UObject* Asset)
{
    FString Filename;
    FPackageName::TryConvertLongPackageNameToFilename(Asset->GetPackage()->GetName(), Filename, FPackageName::GetAssetPackageExtension());
    return Filename;
}

// Inspect a fresh package under /Temp (Saved) without unloading or replacing a live editor object.
static bool MatchesDisk(UObject* Asset, const FString& File)
{
    const FString Temporary = TEXT("/Temp/SurvivorAuthoring/Read_") + FGuid::NewGuid().ToString();
    const FString Copy = FPackageName::LongPackageNameToFilename(Temporary, FPackageName::GetAssetPackageExtension());
    IFileManager& Files = IFileManager::Get();
    if (Files.Copy(*Copy, *File) != COPY_OK) return false;
    FLinkerInstancingContext Context;
    Context.AddPackageMapping(Asset->GetPackage()->GetFName(), FName(*Temporary));
    UPackage* Package = LoadPackage(nullptr, *Temporary, LOAD_ForDiff | LOAD_DisableCompileOnLoad, nullptr, &Context);
    UObject* Readback = Package ? FindObject<UObject>(Package, *Asset->GetName()) : nullptr;
    bool bMatches = false;
    if (Readback && Readback->GetClass() == Asset->GetClass())
    {
        bMatches = !AssetDiffers(Asset,Readback);
        if (auto* Settings = Cast<UShiftSettings>(Asset))
        {
            auto* Persisted = CastChecked<UShiftSettings>(Readback);
            for (const FTableBinding& Binding : Tables)
                bMatches &= Settings->*Binding.Table == Persisted->*Binding.Table;
        }
        Readback->ClearFlags(RF_Standalone);
    }
    if (Package) ResetLoaders(Package);
    Files.Delete(*Copy);
    return bMatches;
}

static void Update(UObject* Target, const UObject* From)
{
    if (auto* Table = Cast<UDataTable>(Target))
    {
        const auto* Input = CastChecked<UDataTable>(From);
        using EChange = FDataTableEditorUtils::EDataTableChangeInfo;
        const bool bSameRows = Table->GetRowNames() == Input->GetRowNames();
        const EChange Change = bSameRows ? EChange::RowData : EChange::RowList;
        FDataTableEditorUtils::BroadcastPreChange(Table, Change);
        if (bSameRows)
        {
            Table->Modify();
            for (const auto& Row : Table->GetRowMap())
            {
                const uint8* Incoming = Input->GetRowMap().FindChecked(Row.Key);
                if (FieldsDiffer(Table->GetRowStruct(), Row.Value, Incoming, FString(), nullptr))
                    Table->GetRowStruct()->CopyScriptStruct(Row.Value, Incoming);
            }
        }
        else
        {
            Table->CreateTableFromOtherTable(Input);
        }
        FDataTableEditorUtils::BroadcastPostChange(Table, Change);
        return;
    }
    Target->Modify();
    Target->PreEditChange(static_cast<FProperty*>(nullptr));
    const auto* Type = Target->IsA<URoomProfile>() ? URoomProfile::StaticClass() : UShiftSettings::StaticClass();
    for (TFieldIterator<FProperty> It(Type, EFieldIterationFlags::None); It; ++It)
        if (EditableValue(Type,*It) && !It->Identical_InContainer(Target, From)) It->CopyCompleteValue_InContainer(Target, From);
    Target->PostEditChange();
}
}

using namespace SurvivorAuthoring;

FAuthoringDraft::FRevision FAuthoringDraft::FRevision::Clone() const
{
    FRevision Copy;
    Copy.Rules = CloneRules(Rules.Get());
    if (Profile.IsValid()) Copy.Profile.Reset(Detached(Profile.Get()));
    return Copy;
}

TArray<UObject*> FAuthoringDraft::FRevision::Assets() const
{
    TArray<UObject*> Result { Rules.Get() };
    if (Profile.IsValid()) Result.Add(Profile.Get());
    for (const FTableBinding& Binding : Tables) Result.Add((Rules.Get()->*Binding.Table).Get());
    return Result;
}

bool FAuthoringDraft::FRevision::Differs(const FRevision& Other, TArray<FString>* Lines) const
{
    bool bChanged = false;
    const auto* A = Rules.Get();
    const auto* B = Other.Rules.Get();
    if (A != B)
    {
        bChanged = FieldsDiffer(UShiftSettings::StaticClass(), A, B, TEXT("配置"), Lines);
        for (const FTableBinding& Binding : Tables)
            bChanged |= TableDiffers(A->*Binding.Table, B->*Binding.Table, Binding.Label, Lines);
    }
    if (Profile.Get() != Other.Profile.Get())
    {
        if (!Profile.IsValid() || !Other.Profile.IsValid()) return true;
        bChanged |= FieldsDiffer(URoomProfile::StaticClass(),Profile.Get(),Other.Profile.Get(),TEXT("房间"),Lines);
    }
    return bChanged;
}

bool FAuthoringDraft::Load(UShiftSettings* Source, FString& Error, URoomProfile* Profile)
{
    Error.Reset();
    if (bApplying || !IsValid(Source) || (Profile && !IsValid(Profile)))
    {
        Error = TEXT("无法加载配置，请检查配置资产。");
        return false;
    }
    for (const FTableBinding& Binding : Tables)
    {
        const UDataTable* Table = Source->*Binding.Table;
        if (!IsValid(Table) || Table->GetRowStruct() != Binding.RowType() || Table->GetRowMap().Contains(NAME_None))
        {
            Error = FString(Binding.Label) + TEXT(" 表未绑定、行结构不匹配或行 ID 为空。");
            return false;
        }
    }
    Original.Rules.Reset(Source);
    Original.Profile.Reset(Profile);
    Baseline = Original.Clone();
    Current = Original.Clone();
    Past.Reset();
    Future.Reset();
    SourceFiles.Reset();
    for (UObject* Asset : Original.Assets())
    {
        const FString File = FileFor(Asset);
        if (!File.IsEmpty() && IFileManager::Get().FileExists(*File))
            FFileHelper::LoadFileToArray(SourceFiles.Add(Asset->GetPathName()), *File);
    }
    return true;
}

bool FAuthoringDraft::Edit(TFunctionRef<void(UShiftSettings&)> Change)
{
    if (!Get() || bApplying) return false;
    FRevision Next = Current;
    Next.Rules = CloneRules(Get());
    const TArray<UObject*> Bindings = Next.Assets();
    Change(*Next.Rules.Get());
    if (Next.Assets() != Bindings) return false;
    for (const FTableBinding& Binding : Tables)
        if ((Next.Rules.Get()->*Binding.Table)->GetRowStruct() != Binding.RowType()) return false;
    return Commit(MoveTemp(Next));
}

bool FAuthoringDraft::EditRoom(TFunctionRef<void(URoomProfile&)> Change)
{
    if (!Room() || bApplying) return false;
    FRevision Next = Current;
    Next.Profile.Reset(Detached(Room()));
    Change(*Next.Profile.Get());
    return Commit(MoveTemp(Next));
}

bool FAuthoringDraft::Commit(FRevision&& Next)
{
    if (!Current.Differs(Next)) return false;
    if (Past.Num() >= 48) Past.RemoveAt(0);
    Past.Add(MoveTemp(Current));
    Current = MoveTemp(Next);
    Future.Reset();
    return true;
}

bool FAuthoringDraft::Undo()
{
    if (!CanUndo() || bApplying) return false;
    Future.Add(MoveTemp(Current));
    Current = Past.Pop();
    return true;
}

bool FAuthoringDraft::Redo()
{
    if (!CanRedo() || bApplying) return false;
    Past.Add(MoveTemp(Current));
    Current = Future.Pop();
    return true;
}

bool FAuthoringDraft::IsDirty() const
{
    return Get() && Baseline.Differs(Current);
}

TArray<FString> FAuthoringDraft::Validate() const
{
    if (!Get()) return { TEXT("请先加载配置。") };
    for (const FTableBinding& Binding : Tables)
    {
        const UDataTable* Table = Get()->*Binding.Table;
        if (!Table || Table->GetRowMap().Contains(NAME_None))
            return { FString(Binding.Label) + TEXT(" 表缺失或行 ID 为空。") };
    }
    auto Errors=Get()->CheckRules();
    Errors.Append(AuthoringCase::Build(*Get()).Errors);
    if (Room()) Errors.Append(Room()->Check(*Get()));
    return Errors;
}

TArray<FString> FAuthoringDraft::Diff() const
{
    TArray<FString> Lines;
    if (Get()) Baseline.Differs(Current, &Lines);
    return Lines;
}

bool FAuthoringDraft::Apply(FString& Error)
{
    Error.Reset();
    if (bApplying || !IsValid(Original.Rules.Get()) || (Room() && !IsValid(Original.Profile.Get())) || (GEditor && GEditor->PlayWorld))
    {
        Error = TEXT("请先结束试玩，确认配置已加载且未在保存中。");
        return false;
    }
    TGuardValue<bool> Guard(bApplying, true);
    const TArray<FString> Errors = Validate();
    if (!Errors.IsEmpty())
    {
        Error = FString::Join(Errors, TEXT("\n"));
        return false;
    }
    if (!IsDirty()) return true;
    if (Baseline.Differs(Original))
    {
        Error = TEXT("正式配置已被其他操作修改。请先处理外部更改，再重新加载。");
        return false;
    }

    IFileManager& Files = IFileManager::Get();
    const TArray<UObject*> Live = Original.Assets();
    const TArray<UObject*> Before = Baseline.Assets();
    const TArray<UObject*> After = Current.Assets();
    TArray<int32> Changed;
    auto UnchangedOnDisk = [&](UObject* Asset)
    {
        const auto* Loaded = SourceFiles.Find(Asset->GetPathName());
        TArray<uint8> Bytes;
        return Loaded && !Loaded->IsEmpty() && FFileHelper::LoadFileToArray(Bytes, *FileFor(Asset)) && Bytes == *Loaded;
    };
    for (int32 Index = 0; Index < Live.Num(); ++Index)
    {
        UObject* Asset = Live[Index];
        if (!IsValid(Asset) || Asset->GetPackage()->IsDirty() || !UnchangedOnDisk(Asset))
        {
            Error = FString::Printf(TEXT("%s 存在未保存的更改、文件缺失或磁盘版本已变化。请先确认正式资产并重新加载。"),
                *GetNameSafe(Asset));
            return false;
        }
        if (!AssetDiffers(Before[Index],After[Index])) continue;
        if (Files.IsReadOnly(*FileFor(Asset)) || !MatchesDisk(Asset, FileFor(Asset)))
        {
            Error = Asset->GetName() + TEXT(" 文件只读，或编辑器与磁盘内容不一致。请确认后重试。");
            return false;
        }
        Changed.Add(Index);
    }

    // Keep a byte-for-byte backup for rollback. Only UE serializes the new package.
    const FString BackupDir = FPaths::ProjectSavedDir() / TEXT("SurvivorAuthoring") / FGuid::NewGuid().ToString();
    TMap<int32, FString> Backups;
    auto Cleanup = [&]()
    {
        for (const auto& Entry : Backups) Files.Delete(*Entry.Value);
        Files.DeleteDirectory(*BackupDir, false, false);
    };
    for (const int32 Index : Changed)
    {
        const FString Backup = BackupDir / FString::Printf(TEXT("%d_%s.uasset"), Index, *Live[Index]->GetName());
        if (Files.Copy(*Backup, *FileFor(Live[Index]), false) != COPY_OK)
        {
            Cleanup();
            Error = TEXT("无法备份资产，未应用更改。");
            return false;
        }
        Backups.Add(Index, Backup);
    }

    TArray<int32> Modified;
    TArray<int32> Attempted;
    auto Rollback = [&]()
    {
        bool bKeepBackups = false;
        for (const int32 Index : Modified)
        {
            UObject* Asset = Live[Index];
            Update(Asset, Before[Index]);
            if (Attempted.Contains(Index) && !UnchangedOnDisk(Asset))
                Files.Copy(*FileFor(Asset), *Backups.FindChecked(Index));
            const bool bRestored = UnchangedOnDisk(Asset);
            Asset->GetPackage()->SetDirtyFlag(!bRestored);
            if (!bRestored)
            {
                bKeepBackups = true;
                Error += TEXT("\n请核对资产 ") + Asset->GetName() + TEXT("。备份保留在 ") + Backups.FindChecked(Index);
            }
        }
        if (!bKeepBackups) Cleanup();
        return false;
    };

    FSavePackageArgs Args;
    Args.TopLevelFlags = RF_Public | RF_Standalone;
    Args.SaveFlags = SAVE_NoError;
    TMap<FString, TArray<uint8>> NewFiles;
    for (const int32 Index : Changed)
    {
        UObject* Asset = Live[Index];
        const FString File = FileFor(Asset);
        if (Asset->GetPackage()->IsDirty() || !UnchangedOnDisk(Asset))
        {
            Error = Asset->GetName() + TEXT(" 在应用期间发生外部修改，已中止。");
            return Rollback();
        }
        Modified.Add(Index);
        Update(Asset, After[Index]);
        Attempted.Add(Index);
        if (!UPackage::SavePackage(Asset->GetPackage(), Asset, *File, Args) ||
            !FFileHelper::LoadFileToArray(NewFiles.Add(Asset->GetPathName()), *File) || !MatchesDisk(Asset, File))
        {
            Error = Asset->GetName() + TEXT(" 保存或读回校验失败，已中止。");
            return Rollback();
        }
    }
    if (Current.Differs(Original))
    {
        Error = TEXT("保存后的内容与草稿不一致，已中止。");
        return Rollback();
    }
    Cleanup();
    SourceFiles.Append(MoveTemp(NewFiles));
    Baseline = Original.Clone();
    return true;
}
