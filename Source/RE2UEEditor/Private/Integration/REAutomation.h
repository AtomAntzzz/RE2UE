#pragma once
#include "CoreMinimal.h"
class IConsoleObject;
class FREAutomation
{
    TArray<IConsoleObject*> Commands;
public:
    void Register();
    void Unregister();
};
