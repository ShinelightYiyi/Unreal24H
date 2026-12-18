#pragma once

#include "Controller/OfficeController.h"

#if WITH_DEV_AUTOMATION_TESTS
namespace OfficePlay
{
bool FindStationClick(AOfficeController* P, EDeskStation Station, FVector2D& Fraction, FName Zone = NAME_None);
bool Click(AOfficeController* P, FVector2D Fraction, TOptional<FVector2D> DragTo = {});
void Shot(const TCHAR* Label);
}
#endif
