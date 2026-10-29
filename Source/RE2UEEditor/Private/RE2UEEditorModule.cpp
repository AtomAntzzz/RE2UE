#include "Modules/ModuleManager.h"
#include "HAL/PlatformProcess.h"
#include "Misc/Paths.h"

class FRE2UEEditorModule : public IModuleInterface
{
    void* FreeImageHandle = nullptr;
public:
    virtual void StartupModule() override
    {
        FreeImageHandle = FPlatformProcess::GetDllHandle(*(FPaths::EngineDir() / TEXT("Binaries/ThirdParty/FreeImage/Win64/FreeImage.dll")));
        checkf(FreeImageHandle, TEXT("RE2UE requires the engine FreeImage library"));
    }
    virtual void ShutdownModule() override
    {
        FPlatformProcess::FreeDllHandle(FreeImageHandle);
    }
};
IMPLEMENT_MODULE(FRE2UEEditorModule, RE2UEEditor)
