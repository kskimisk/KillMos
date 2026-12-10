#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KMCommuteAuthoring.h"
#include "KMWednesdayWindowNight.generated.h"

class AKMStoryCharacter;
class ALight;
class UBoxComponent;
class UAudioComponent;
class UInstancedStaticMeshComponent;
class UPointLightComponent;
class UStaticMeshComponent;
class UPostProcessComponent;
class ULightComponent;
class AKMQuestScenePhase;

UENUM(BlueprintType)
enum class EKMWednesdayWindowPhase : uint8
{
    Day, Wait, Approaching, Opening, WalkingHome, Unlocking, Inside, Caught, RetryApproach
};

// Origin sits on the tread at the crossing. The uphill side of the sash is local +Y.
UCLASS()
class KILLMOS_API AKMWednesdayWindowNight : public AActor
{
    GENERATED_BODY()
public:
    AKMWednesdayWindowNight();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMStoryEditableProp> ResidentDoor;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<ALight>> StairLights;
    UPROPERTY(EditInstanceOnly, Category="Lighting", meta=(ClampMin="0",ClampMax="1"))
    float NightLampIntensityScale=.18f;
    UPROPERTY(EditInstanceOnly, Category="Lighting")
    FLinearColor NightLampColor=FLinearColor(.85f,.155f,.10f);
    UPROPERTY(EditInstanceOnly, Category="Lighting")
    float NightExposureBias=0.f;
    UPROPERTY(EditInstanceOnly, Category="Lighting")
    FLinearColor NightGradingTint=FLinearColor(1.f,.83f,.77f);
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) EKMWednesdayWindowPhase Phase=EKMWednesdayWindowPhase::Day;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) FVector ResidentPosition=FVector::ZeroVector;
    UPROPERTY(VisibleAnywhere, BlueprintReadOnly) float OpeningAmount=0;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Frame;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Sash;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> Latch;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> SashCollision;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UPointLightComponent> StairGlow;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> OldPrints;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> LeadingPrint;
    bool CanRattle() const;
    bool Rattle(AKMStoryMode& Mode);
private:
    UPROPERTY() TArray<TObjectPtr<UBoxComponent>> JambCollision;
    UPROPERTY() TObjectPtr<UAudioComponent> DoorKeypad;
    UPROPERTY() TObjectPtr<UPostProcessComponent> StairExposure;
    UPROPERTY() TObjectPtr<UBoxComponent> StairVolume;
    UPROPERTY() TObjectPtr<UMaterialInterface> OrdinarySky;
    UPROPERTY() TObjectPtr<UMaterialInterface> RedSky;
    UPROPERTY() TObjectPtr<AKMQuestScenePhase> BuildingPhase;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SkyShell;
    struct FStairLamp
    {
        TWeakObjectPtr<ULightComponent> Component;
        float Intensity;
        FLinearColor Color;
    };
    TArray<FStairLamp> Lamps;
    int32 LightingState=-1;
    TArray<FVector> Path;
    float Age=0, StampDistance=0, RattleAge=10;
    int32 StepCount=0, NextPoint=1;
    bool bNightLit=false, bCrossing=false, bWasClear=false, bRoomOpened=false;
    bool bThrough=false;
    bool bStartAfterMopReturn=false;
    UPROPERTY() TObjectPtr<class AKMWednesdayNoiseRoom> NoiseRoom;
    FVector PreviousPlayer=FVector::ZeroVector;
    bool RestoreMopReturn(AKMStoryMode& Mode,AKMStoryCharacter& Player,APlayerController& Controller);
    void Change(EKMWednesdayWindowPhase NewPhase);
    void SetNight(AKMStoryMode& Mode,bool bNight);
    void SetBuildingLighting(int32 Desired);
    void StartNight(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void SetOpening(AKMStoryMode& Mode,float Amount);
    void CloseWindow(AKMStoryMode& Mode,float DeltaSeconds);
    void NewResident(AKMStoryMode& Mode);
    void MoveResident(AKMStoryMode& Mode,AKMStoryCharacter& Player,float DeltaSeconds);
    void Stamp(AKMStoryMode& Mode,const FVector& Local,const FVector& Heading);
    bool TouchesPlayer(const FVector& LocalStart,const FVector& LocalEnd,const AKMStoryCharacter& Player) const;
    void Catch(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void Restore(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void CheckPass(AKMStoryMode& Mode,const AKMStoryCharacter& Player);
    void SetRoomDoor(AKMStoryMode& Mode,bool bOpen);
};

UCLASS()
class KILLMOS_API AKMWednesdayWindowHandle : public AKMQuestConversation
{
    GENERATED_BODY()
public:
    AKMWednesdayWindowHandle();
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMWednesdayWindowNight> Scene;
    virtual FString EditablePrompt() const override;
    virtual bool UseIndependently(AKMStoryMode* Mode) override;
    virtual void Tick(float DeltaSeconds) override;
};
