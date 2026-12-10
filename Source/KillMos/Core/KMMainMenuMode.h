#pragma once

#include "GameFramework/GameModeBase.h"
#include "KMMainMenuMode.generated.h"

class ACameraActor;
class UGameViewportClient;
class ULightComponent;
class UMaterialInstanceDynamic;
class SWidget;

UCLASS()
class KILLMOS_API AKMMainMenuMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    AKMMainMenuMode();

protected:
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    void AdvanceLight();
    void StartGame();
    void QuitGame();
    void RefreshBrightness();

    TWeakObjectPtr<UGameViewportClient> Viewport;
    TWeakObjectPtr<ACameraActor> MenuCamera;
    TWeakObjectPtr<ULightComponent> RoomLight;
    TArray<TWeakObjectPtr<UMaterialInstanceDynamic>> WallEyes;
    TSharedPtr<SWidget> Menu;
    FTimerHandle LightTimer;
    FTimerHandle TravelTimer;
    float NormalIntensity=0.f;
    int32 LightStage=0;
};
