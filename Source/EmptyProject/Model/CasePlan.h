#pragma once

#include "CoreMinimal.h"
#include "Model/StoryVariables.h"
#include "CasePlan.generated.h"

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FCaseTrait
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Id;
    UPROPERTY(EditAnywhere) FName Group;
    UPROPERTY(EditAnywhere) FString Label;
    UPROPERTY(EditAnywhere) TArray<FName> Requires;
    UPROPERTY(EditAnywhere) TArray<FName> Excludes;
    // A positive cap applies separately to each scene. Zero means unrestricted.
    UPROPERTY(EditAnywhere,meta=(ClampMin=0)) int32 Limit = 0;
};

// Gates govern disclosure only. The whole cast exists before the first player action.
USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FCaseGate
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,meta=(ClampMin=0,ClampMax=23)) int32 Hour = 0;
    UPROPERTY(EditAnywhere) FName RequireClue;
    UPROPERTY(EditAnywhere) FName RequireEvent;
    UPROPERTY(EditAnywhere) FName RequireSolved;
    UPROPERTY(EditAnywhere) TArray<FStoryCondition> Conditions;
    UPROPERTY(EditAnywhere) bool bAnyCondition = false;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FCaseAppearance
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere,meta=(ClampMin=1)) int32 Slot = 1;
    UPROPERTY(EditAnywhere) FCaseGate Gate;
};

// A location keyword can have several actions. The actor must possess the named trait.
USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FCaseActivity
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Id;
    UPROPERTY(EditAnywhere) FString Place;
    UPROPERTY(EditAnywhere) FString Keyword;
    UPROPERTY(EditAnywhere) FString Action;
    UPROPERTY(EditAnywhere) FName Trait;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FCaseSceneRule
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) FName Id;
    UPROPERTY(EditAnywhere) FString Label;
    UPROPERTY(EditAnywhere,meta=(ClampMin=1,ClampMax=12)) int32 People = 4;
    UPROPERTY(EditAnywhere,meta=(ClampMin=1,ClampMax=12)) int32 Spies = 1;
    UPROPERTY(EditAnywhere,meta=(ClampMin=1,ClampMax=12)) int32 TraitCount = 3;
    UPROPERTY(EditAnywhere,meta=(ClampMin=0,ClampMax=12)) int32 RandomCount = 1;
    UPROPERTY(EditAnywhere,meta=(ClampMin=0,ClampMax=23)) int32 LeadInterval = 1;
    UPROPERTY(EditAnywhere,meta=(ClampMin=1,ClampMax=24)) int32 LeadCount = 8;
    UPROPERTY(EditAnywhere,meta=(ClampMin=0,ClampMax=100)) int32 SuspectPercent = 50;
    UPROPERTY(EditAnywhere,meta=(ClampMin=0,ClampMax=100)) int32 FalsePercent = 35;
    UPROPERTY(EditAnywhere) TArray<FCaseActivity> Activities;
    UPROPERTY(EditAnywhere) TArray<FName> Allowed;
    UPROPERTY(EditAnywhere) TArray<FName> Fixed;
    UPROPERTY(EditAnywhere) TArray<FName> Pool;
    UPROPERTY(EditAnywhere) FCaseGate Gate;
    UPROPERTY(EditAnywhere) TArray<FCaseAppearance> Appearances;
};

USTRUCT(BlueprintType)
struct EMPTYPROJECT_API FCaseRules
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) TArray<FString> Names;
    UPROPERTY(EditAnywhere) TArray<FCaseTrait> Traits;
    UPROPERTY(EditAnywhere) TArray<FCaseSceneRule> Scenes;
};

// Immutable truth. Only the model and the authoring preview see these records.
USTRUCT()
struct EMPTYPROJECT_API FCasePerson
{
    GENERATED_BODY()
    UPROPERTY() FName Id;
    UPROPERTY() FString Label;
    UPROPERTY() TArray<FName> Traits;
    UPROPERTY() bool bSpy = false;
};

// Incident time belongs to the case, independent of when the player receives the report.
USTRUCT()
struct EMPTYPROJECT_API FCaseLead
{
    GENERATED_BODY()
    UPROPERTY() FName Activity;
    UPROPERTY() FName Trait;
    UPROPERTY() FName Person;
    UPROPERTY() int32 Minute = 0;
    UPROPERTY() bool bSuspected = false;
    UPROPERTY() bool bReportedSpy = false;
    UPROPERTY() bool bTrue = true;
};

USTRUCT()
struct EMPTYPROJECT_API FCaseScene
{
    GENERATED_BODY()
    UPROPERTY() FName Id;
    UPROPERTY() FString Label;
    UPROPERTY() TArray<FName> Signature;
    UPROPERTY() TArray<FCasePerson> People;
    UPROPERTY() TArray<FCaseLead> Leads;
};

USTRUCT()
struct EMPTYPROJECT_API FCasePlan
{
    GENERATED_BODY()
    UPROPERTY() TArray<FCaseScene> Scenes;

    static FName PersonId(FName Scene,int32 Slot);
    static bool Build(const FCaseRules& Rules,int32 Seed,FCasePlan& Out,TArray<FString>& Errors);
    bool Compatible(const FCaseRules& Rules,int32 Seed) const;
};
