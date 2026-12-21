#pragma once

#include "CoreMinimal.h"
#include "Widgets/SWidget.h"

// Display values and stable IDs only. All changes go back through the authoring controller.
namespace CaseCanvas
{
    enum class ELine : uint8 { Gives, Requires, Match, Support };

    const FLinearColor Blue(.27f,.65f,1.f);
    const FLinearColor Mint(.22f,.89f,.65f);
    const FLinearColor Gold(1.f,.68f,.26f);
    const FLinearColor Rose(1.f,.40f,.38f);

    struct FCard
    {
        FString Title, Detail, Hint;
        FLinearColor Color;
        bool bSelected;
        FName DragId;
        TFunction<void()> Select;
        TFunction<void(FName)> Drop;
    };
    struct FWire
    {
        ELine Line;
        int32 From,To;
        bool bHighlight;
    };
    struct FLayout
    {
        TArray<FCard> Cards[3];
        TArray<FWire> Wires;
    };

    TSharedRef<SWidget> Draw(FLayout Layout);
}
