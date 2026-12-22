#pragma once

#include "CoreMinimal.h"
#include "ShiftResult.generated.h"

// These are committed gameplay facts, independent of the presentation hooks that may consume them.
UENUM(BlueprintType, meta=(ScriptName="ShiftFactKind"))
enum class EShiftFact : uint8
{
    ActionCommitted, HourAdvanced, DeliveryArrived, ClueReceived, EventTriggered, ShiftEnded, ClueMatched, PowerLost, PowerRestored,
    ChoiceFailed, SuppliesDelivered, SuppliesCollected, ResourceBandEntered, CaseRevealed, PersonRevealed
};

UENUM(BlueprintType)
enum class EDeliveryKind : uint8 { Action, Consultation, Report, FollowUp, Supplement };

UENUM(BlueprintType)
enum class EShiftSaveStatus : uint8 { NotRequested, Saved, Sandbox, Failed };

USTRUCT(BlueprintType)
struct FShiftFact
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) EShiftFact Type = EShiftFact::ActionCommitted;
    // Action, clue, event, supply item, or the originating row of a delivery.
    UPROPERTY(BlueprintReadOnly) FName Id;
    UPROPERTY(BlueprintReadOnly) FName Subject;
    UPROPERTY(BlueprintReadOnly) int32 Hour = 0;
    UPROPERTY(BlueprintReadOnly) int32 SanityGained = 0;
    UPROPERTY(BlueprintReadOnly) int32 DeliveryId = 0;
    UPROPERTY(BlueprintReadOnly) EDeliveryKind DeliveryKind = EDeliveryKind::Action;
};

USTRUCT(BlueprintType)
struct FShiftResult
{
    GENERATED_BODY()
    UPROPERTY(BlueprintReadOnly) bool bAccepted = false;
    UPROPERTY(BlueprintReadOnly) FString Reason;
    UPROPERTY(BlueprintReadOnly) FGuid RunId;
    UPROPERTY(BlueprintReadOnly) int32 CommitNo = 0;
    // (RunId, CommitNo, array index) identifies a fact even when the hour did not change.
    UPROPERTY(BlueprintReadOnly) TArray<FShiftFact> Facts;
    UPROPERTY(BlueprintReadOnly) FString Feedback;
    UPROPERTY(BlueprintReadOnly) int32 NewRecords = 0;
    UPROPERTY(BlueprintReadOnly) EShiftSaveStatus SaveStatus = EShiftSaveStatus::NotRequested;

    FShiftFact& Add(EShiftFact Type, int32 Hour, FName Id = NAME_None, FName Subject = NAME_None)
    {
        auto& Fact = Facts.AddDefaulted_GetRef();
        Fact.Type = Type;
        Fact.Hour = Hour;
        Fact.Id = Id;
        Fact.Subject = Subject;
        return Fact;
    }
};
