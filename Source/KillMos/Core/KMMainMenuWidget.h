#pragma once

#include "CoreMinimal.h"

class SWidget;
class UKMStorySettingsSubsystem;

TSharedRef<SWidget> MakeKMMainMenu(
    UKMStorySettingsSubsystem* Settings,
    FSimpleDelegate Start, FSimpleDelegate Quit, FSimpleDelegate BrightnessChanged);
