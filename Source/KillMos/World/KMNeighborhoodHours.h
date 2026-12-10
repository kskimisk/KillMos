#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KMNeighborhoodHours.generated.h"

class ALight;
class UAnimSequence;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;
class USkeletalMeshComponent;

USTRUCT()
struct FKMNeighborhoodHoursRule
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) bool bStartsLate = false;
    UPROPERTY(EditAnywhere) FName EveningFact;
    UPROPERTY(EditAnywhere) FName LateFact;
    UPROPERTY(EditAnywhere) FName ClockMinutesFact;
    UPROPERTY(EditAnywhere) FName HumanNightFact;
};

USTRUCT()
struct FKMNeighborhoodWalk
{
    GENERATED_BODY()
    UPROPERTY(EditAnywhere) TObjectPtr<AActor> Group;
    UPROPERTY(EditAnywhere) FName Visual;
    UPROPERTY(EditAnywhere) TArray<FVector> Stops;
    UPROPERTY(EditAnywhere) TObjectPtr<UAnimSequence> WalkAnimation;
    UPROPERTY(EditAnywhere) float Speed = 114.f;
};

UCLASS()
class KILLMOS_API AKMNeighborhoodHours : public AActor
{
    GENERATED_BODY()
public:
    AKMNeighborhoodHours();
    UPROPERTY(EditAnywhere) TMap<FName, FKMNeighborhoodHoursRule> Rules;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> Residents;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> EveningScenery;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<ALight>> StreetLamps;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> DayShopPower;
    UPROPERTY(EditInstanceOnly) TArray<FKMNeighborhoodWalk> Walks;
    // Glow of the 'KM.FakeInterior' shop-window picture cards while shops are open / closed.
    UPROPERTY(EditAnywhere) float FakeInteriorDayGlow = 12.f;
    UPROPERTY(EditAnywhere) float FakeInteriorNightGlow = .2f;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual void Tick(float DeltaSeconds) override;
    void SetSundayShopLighting(bool bPursuit);
private:
    struct FWalkingPerson
    {
        TWeakObjectPtr<USkeletalMeshComponent> Visual;
        int32 NextStop = 1;
        int32 Direction = 1;
    };

    struct FGlassCrowd
    {
        TWeakObjectPtr<UMaterialInstanceDynamic> Material;
        FVector2D Centre = FVector2D::ZeroVector;
        FVector2D Outward = FVector2D::ZeroVector;
        float Width = 0.f;
        float GroupSpacing = 0.f;
        float Offset = 0.f;
        int32 GroupCount = 0;
        float Rush[8] = {};
        float ReleaseDelay[8] = {};
    };

    FKMNeighborhoodHoursRule Rule;
    TArray<FWalkingPerson> WalkingPeople;
    TArray<FGlassCrowd> GlassCrowds;
    bool bGlassCrowdsActive = false;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> HiddenHumanParts;
    TMap<TWeakObjectPtr<UPrimitiveComponent>, ECollisionResponse> IgnoredHumanCapsules;
    FTimerHandle UpdateTimer;
    int32 PreviousState = INDEX_NONE;
    TOptional<bool> SundayShopPursuit;
    void UpdateStreet();
    void UpdateShopPower(bool bDay);
    void UpdateGlassCrowds(float DeltaSeconds);
    void SetHumanNight(bool bNight);
};

UCLASS()
class KILLMOS_API AKMSundayArrivalCut : public AActor
{
    GENERATED_BODY()
public:
    AKMSundayArrivalCut();
    UPROPERTY(EditInstanceOnly) FVector Arrival;
    UPROPERTY(EditInstanceOnly) float ArrivalYaw = 180.f;
    virtual void Tick(float DeltaSeconds) override;
private:
    float FadeRemaining = 0.f;
};
