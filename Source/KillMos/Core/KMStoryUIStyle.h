#pragma once

#include "Fonts/CompositeFont.h"
#include "Fonts/SlateFontInfo.h"
#include "HAL/FileManager.h"
#include "Misc/Paths.h"

namespace KMStoryUI
{
inline const FLinearColor Surface(.022f,.017f,.015f,1.f);
inline const FLinearColor Ink(.94f,.88f,.79f,1.f);
inline const FLinearColor Muted(.64f,.56f,.48f,1.f);
inline const FLinearColor Accent(.72f,.38f,.24f,1.f);
inline const FLinearColor Rule(.185f,.125f,.096f,1.f);

inline TSharedPtr<const FCompositeFont> LoadTypeface(const TCHAR* Filename)
{
    const FString Path=FPaths::ProjectContentDir()/TEXT("UI/Fonts")/Filename;
    const FString Fallback=FPaths::EngineContentDir()/TEXT("Slate/Fonts/DroidSansFallback.ttf");
    return MakeShared<FCompositeFont>(FName(TEXT("Regular")),
        IFileManager::Get().FileExists(*Path)?Path:Fallback,EFontHinting::Default,EFontLoadingPolicy::LazyLoad);
}

inline FSlateFontInfo Font(int32 Size,bool bHeading=false)
{
    // The Canvas HUD and Slate share these font families and their glyph atlases.
    static const auto Body=LoadTypeface(TEXT("IBMPlexSansKR-Regular.ttf"));
    if(!bHeading)return FSlateFontInfo(Body,Size,TEXT("Regular"));
    static const auto Heading=LoadTypeface(TEXT("GowunBatang-Bold.ttf"));
    return FSlateFontInfo(Heading,Size,TEXT("Regular"));
}
}
