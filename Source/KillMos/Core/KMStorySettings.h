#pragma once
#include "CoreMinimal.h"
#include "GameFramework/SaveGame.h"
#include "InputCoreTypes.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "KMStorySettings.generated.h"

class UAudioComponent;
class UCameraComponent;
class UPlayerInput;
class USoundClass;
class USoundMix;
class SWidget;

enum class EKMStoryControl : uint8 { Forward, Backward, Left, Right, Sprint, Interact, Count };

UCLASS()
class KILLMOS_API UKMStoryPreferences : public USaveGame
{
    GENERATED_BODY()
public:
    UPROPERTY() int32 Version=1;
    UPROPERTY() float Master=1.f;
    UPROPERTY() float Effects=1.f;
    UPROPERTY() float Ambience=1.f;
    UPROPERTY() float Sensitivity=1.f;
    // Horizontal field of view in degrees; wider reduces 3D motion sickness.
    UPROPERTY() float FieldOfView=90.f;
    UPROPERTY() float Brightness=1.f;
    UPROPERTY() TMap<FName,FKey> KeyOverrides;
    void Sanitize();
};

// Story-only preferences: no changes to the preserved drone's audio or input.
UCLASS()
class KILLMOS_API UKMStorySettingsSubsystem : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    virtual void Initialize(FSubsystemCollectionBase& Collection) override;
    virtual void Deinitialize() override;
    static UKMStorySettingsSubsystem* Get(const UObject* Context);
    void LoadPreferences(const FString& Slot);
    bool SavePreferences();
    void SetValue(int Index,float Value);
    float GetValue(int Index) const;
    void ResetPreferences();
    void AttachAudio(UAudioComponent* Audio,bool Ambience=false);
    void ApplyAudio();
    FKey GetControlKey(EKMStoryControl Control) const;
    static FKey DefaultControlKey(EKMStoryControl Control);
    bool SetControlKey(EKMStoryControl Control, const FKey& Key);
    void ResetControlKeys();
    void ApplyControlKeys(UPlayerInput& Input) const;
    FString DescribeControls(FString Hint) const;
    void ApplyBrightness(UCameraComponent& Camera) const;
    bool HasSaveError() const { return bSaveError; }
    bool IsDirty() const { return bDirty; }
private:
    UPROPERTY() TObjectPtr<UKMStoryPreferences> Preferences;
    UPROPERTY() TObjectPtr<USoundClass> EffectsClass;
    UPROPERTY() TObjectPtr<USoundClass> AmbienceClass;
    UPROPERTY() TObjectPtr<USoundMix> Mix;
    FString SaveSlot=TEXT("KillMosStory_SettingsV1");
    bool bMixPushed=false,bDirty=false,bSaveError=false;
};

TSharedRef<SWidget> MakeStorySettingsMenu(UKMStorySettingsSubsystem* Settings,FSimpleDelegate Resume,FSimpleDelegate Restore,FSimpleDelegate Quit,bool CanRestore);
