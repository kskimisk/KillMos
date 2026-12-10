#pragma once

#include "KMQuestDaily.h"
#include "KMWednesdayMop.generated.h"

// The pad is the portable item's floor contact. The handle stays attached when dropped or stored.
UCLASS()
class KILLMOS_API AKMWednesdayMop : public AKMQuestPortableItem
{
    GENERATED_BODY()
public:
    AKMWednesdayMop();
    virtual void OnConstruction(const FTransform& Transform) override;
    virtual bool UseIndependently(AKMStoryMode* Mode) override;
    virtual void Tick(float DeltaSeconds) override;
protected:
    virtual void BeginPlay() override;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Shaft;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Grip;
    float WipeSeconds=0.f;
    void ShapePad();
};
