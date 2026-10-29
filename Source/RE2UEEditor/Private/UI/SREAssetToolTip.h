#pragma once
#include "Widgets/SToolTip.h"
class SREAssetBrowser;
class SDocumentationToolTip;

class SREAssetToolTip : public SToolTip
{
public:
    SLATE_BEGIN_ARGS(SREAssetToolTip) {}
        SLATE_ARGUMENT(TWeakPtr<SREAssetBrowser>, Browser)
        SLATE_ARGUMENT(FString, Key)
    SLATE_END_ARGS()
    void Construct(const FArguments& Args);
    virtual void OnOpening() override;
    virtual void OnClosed() override;
    virtual bool IsEmpty() const override;
    virtual bool IsInteractive() const override;
private:
    TWeakPtr<SREAssetBrowser> Browser;
    FString Key;
    TSharedPtr<SDocumentationToolTip> Content;
};
