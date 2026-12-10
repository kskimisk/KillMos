#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KMSundayGuestFlow.generated.h"

class AKMSundayShop;
class UInstancedStaticMeshComponent;
class USoundBase;

/**
 * Sunday night: the building's night residents walk out of the shared entrance to shop.
 * Each guest is only footprints and footsteps. It follows Path along the pavement into the
 * store, stops at the self-checkout, and leaves. A guest that walks into the player catches
 * them ("blocked a night guest's way"). Active only while the shop is in its night shopping
 * phase (21:18 until the toothbrush is paid for).
 */
UCLASS()
class KILLMOS_API AKMSundayGuestFlow : public AActor
{
    GENERATED_BODY()

public:
    AKMSundayGuestFlow();
    virtual void Tick(float DeltaSeconds) override;

    UPROPERTY(EditInstanceOnly, Category="Guests") TObjectPtr<AKMSundayShop> Shop;
    /** World points from the shared entrance, along the pavement, through the store door to the checkout and back out. */
    UPROPERTY(EditInstanceOnly, Category="Guests") TArray<FVector> Path;
    /** Path point where each guest stands to pay. */
    UPROPERTY(EditInstanceOnly, Category="Guests") int32 CheckoutPoint = 5;
    UPROPERTY(EditInstanceOnly, Category="Guests", meta=(ClampMin="0", Units="s")) float CheckoutSeconds = 1.8f;
    UPROPERTY(EditInstanceOnly, Category="Guests", meta=(ClampMin="20", Units="cm/s")) float WalkSpeed = 135.f;
    UPROPERTY(EditInstanceOnly, Category="Guests", meta=(ClampMin="20", Units="cm")) float StepLength = 62.f;
    UPROPERTY(EditInstanceOnly, Category="Guests", meta=(ClampMin="1", Units="s")) float SpawnInterval = 10.f;
    UPROPERTY(EditInstanceOnly, Category="Guests", meta=(ClampMin="0", Units="s")) float FirstGuestDelay = 5.f;
    UPROPERTY(EditInstanceOnly, Category="Guests", meta=(ClampMin="1")) int32 MaxGuests = 3;
    /** A guest this close to the player's feet has walked into them. */
    UPROPERTY(EditInstanceOnly, Category="Guests", meta=(ClampMin="10", Units="cm")) float BlockRadius = 50.f;
    /** No catches for this long after the guests start (also after every retry). */
    UPROPERTY(EditInstanceOnly, Category="Guests", meta=(ClampMin="0", Units="s")) float StartGrace = 3.f;
    UPROPERTY(EditInstanceOnly, Category="Guests", meta=(ClampMin="2")) int32 PrintsKept = 16;
    UPROPERTY(EditInstanceOnly, Category="Guests") TObjectPtr<USoundBase> CheckoutSound;

protected:
    virtual void BeginPlay() override;

private:
    struct FGuest
    {
        float Distance = 0.f;
        float PaidAt = -1.f;
        float PauseLeft = 0.f;
        int32 Steps = 0;
    };
    TArray<FGuest> Guests;
    TArray<float> Lengths;
    float SpawnClock = 0.f;
    float ActiveAge = 0.f;
    bool bActive = false;
    bool bDisabled = false;
    bool bHinted = false;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Prints;

    void Activate(bool bOn);
    void BuildLengths();
    FVector PointAt(float Distance, FVector* OutDirection = nullptr) const;
    void LeavePrint(const FVector& At, const FVector& Direction, int32 Step);
};
