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

static TStrongObjectPtr<UShiftSettings> Clone(UShiftSettings* Source)
{
    TStrongObjectPtr<UShiftSettings> Copy(Detached(Source));
    for (const FTableBinding& Binding : Tables)
        Copy.Get()->*Binding.Table = Detached((Source->*Binding.Table).Get());
    return Copy;
}

static bool IsSetting(const FProperty* Property)
{
    // DA table references always point at the existing assets, never at the draft.
    return Property->HasAnyPropertyFlags(CPF_Edit) && !Property->IsA<FObjectPropertyBase>();
}

static FString ValueText(const FProperty* Property, const void* Data)
{
    FString Text;
    Property->ExportTextItem_Direct(Text, Property->ContainerPtrToValuePtr<void>(Data), nullptr, nullptr, PPF_None);
    return Text;
}

static bool FieldsDiffer(const UStruct* Type, const void* Before, const void* After, const FString& Path, TArray<FString>* Lines)
{
    bool bChanged = false;
    for (TFieldIterator<FProperty> It(Type, EFieldIterationFlags::None); It; ++It)
    {
        if (Type == UShiftSettings::StaticClass() && !IsSetting(*It)) continue;
        if (It->Identical_InContainer(Before, After)) continue;
        if (!Lines) return true;
        Lines->Add(FString::Printf(TEXT("%s.%s  %s → %s"), *Path, *It->GetName(),
            *ValueText(*It, Before), *ValueText(*It, After)));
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

static bool Differs(const UShiftSettings* A, const UShiftSettings* B, TArray<FString>* Lines = nullptr)
{
    bool bChanged = FieldsDiffer(UShiftSettings::StaticClass(), A, B, TEXT("配置"), Lines);
    for (const FTableBinding& Binding : Tables)
        bChanged |= TableDiffers(A->*Binding.Table, B->*Binding.Table, Binding.Label, Lines);
    return bChanged;
}

static FString FileFor(const UObject* Asset)
{
    FString Filename;
    FPackageName::TryConvertLongPackageNameToFilename(Asset->GetPackage()->GetName(), Filename, FPackageName::GetAssetPackageExtension());
    return Filename;
}

static TArray<UObject*> Assets(UShiftSettings* Settings)
{
    TArray<UObject*> Result { Settings };
    for (const FTableBinding& Binding : Tables) Result.Add((Settings->*Binding.Table).Get());
    return Result;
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
        if (auto* Settings = Cast<UShiftSettings>(Asset))
        {
            auto* Persisted = CastChecked<UShiftSettings>(Readback);
            bMatches = !FieldsDiffer(UShiftSettings::StaticClass(), Settings, Persisted, FString(), nullptr);
            for (const FTableBinding& Binding : Tables)
                bMatches &= Settings->*Binding.Table == Persisted->*Binding.Table;
        }
        else
        {
            bMatches = !TableDiffers(CastChecked<UDataTable>(Asset), CastChecked<UDataTable>(Readback), TEXT(""), nullptr);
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
    for (TFieldIterator<FProperty> It(UShiftSettings::StaticClass(), EFieldIterationFlags::None); It; ++It)
        if (IsSetting(*It) && !It->Identical_InContainer(Target, From)) It->CopyCompleteValue_InContainer(Target, From);
    Target->PostEditChange();
}
}

using namespace SurvivorAuthoring;

bool FAuthoringDraft::Load(UShiftSettings* Source, FString& Error)
{
    Error.Reset();
    if (bApplying || !IsValid(Source))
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
    Original.Reset(Source);
    Baseline = Clone(Source);
    Current = Clone(Source);
    Past.Reset();
    Future.Reset();
    SourceFiles.Reset();
    for (UObject* Asset : Assets(Source))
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
    FRevision Next = Clone(Get());
    const TArray<UObject*> Bindings = Assets(Next.Get());
    Change(*Next.Get());
    if (Assets(Next.Get()) != Bindings) return false;
    for (const FTableBinding& Binding : Tables)
        if ((Next.Get()->*Binding.Table)->GetRowStruct() != Binding.RowType()) return false;
    if (!Differs(Get(), Next.Get())) return false;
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
    return Get() && Differs(Baseline.Get(), Get());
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
    return Errors;
}

TArray<FString> FAuthoringDraft::Diff() const
{
    TArray<FString> Lines;
    if (Get()) Differs(Baseline.Get(), Get(), &Lines);
    return Lines;
}

bool FAuthoringDraft::Apply(FString& Error)
{
    Error.Reset();
    if (bApplying || !IsValid(Original.Get()) || (GEditor && GEditor->PlayWorld))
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
    if (Differs(Baseline.Get(), Original.Get()))
    {
        Error = TEXT("正式配置已被其他操作修改。请先处理外部更改，再重新加载。");
        return false;
    }

    IFileManager& Files = IFileManager::Get();
    const TArray<UObject*> Live = Assets(Original.Get());
    const TArray<UObject*> Before = Assets(Baseline.Get());
    const TArray<UObject*> After = Assets(Get());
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
        const bool bChanged = Index == 0
            ? FieldsDiffer(UShiftSettings::StaticClass(), Before[Index], After[Index], FString(), nullptr)
            : TableDiffers(CastChecked<UDataTable>(Before[Index]), CastChecked<UDataTable>(After[Index]), TEXT(""), nullptr);
        if (!bChanged) continue;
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
    if (Differs(Get(), Original.Get()))
    {
        Error = TEXT("保存后的内容与草稿不一致，已中止。");
        return Rollback();
    }
    Cleanup();
    SourceFiles.Append(MoveTemp(NewFiles));
    Baseline = Clone(Original.Get());
    return true;
}
