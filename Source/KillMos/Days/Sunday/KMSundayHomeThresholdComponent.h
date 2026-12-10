#pragma once

#include "Components/InstancedStaticMeshComponent.h"
#include "KMSundayHomeThresholdComponent.generated.h"

class AKMStoryEditableProp;
class AKMSundayShop;
class APawn;

UCLASS()
class KILLMOS_API UKMSundayHomeThresholdComponent : public UInstancedStaticMeshComponent
{
    GENERATED_BODY()

public:
    UKMSundayHomeThresholdComponent();
    void Arm(AKMSundayShop& Shop);
    void Observe(const AKMStoryEditableProp& Door, const APawn& Player);
    bool HasEntered() const { return bEntered; }
    bool IsLatched() const { return bLatched; }
    bool HasSteppedBackOutside(const APawn& Player) const;
    FVector PatrolPoint(int32 Index) const;
    void RestoreDoorAfterCapture(AKMStoryEditableProp& Door);

private:
    UFUNCTION() void OnDoorUsed(AKMStoryEditableProp* Door);

    FVector Inward = FVector::ZeroVector;
    FVector DoorCenter = FVector::ZeroVector;
    float DoorHalfWidth = 0.f;
    bool bEntered = false;
    bool bClosingFromInside = false;
    bool bLatched = false;

    double DepthOf(const APawn& Player) const;
};
