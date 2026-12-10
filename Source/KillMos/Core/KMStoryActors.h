#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KMStoryActors.generated.h"

class UStaticMeshComponent;

// Shape used by an interactable prop. Door/Exit swing; Breach shows a repair patch.
UENUM()
enum class EKMStoryProp : uint8 { Breach, Tape, Spray, Bed, Door, Exit, Lamp, Appliance, Comparison, Storage, WindowView, Utility };

UCLASS()
class KILLMOS_API AKMStoryPropActor : public AActor
{
    GENERATED_BODY()
public:
    AKMStoryPropActor();
    virtual void Tick(float Dt) override;
    void Configure(EKMStoryProp InKind);
    void SetBreachProfile(int Index);
    void ShowSeal();
    void ShowUnsealed();
    virtual FVector FocusLocation(const FVector& ViewFrom=FVector::ZeroVector) const;
    // An interaction mounted on a fixture can use the visible fixture as its target.
    virtual const AActor* InteractionSurface() const { return nullptr; }
    // Large authored controls can be used across their query surface, not only at the pivot.
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Interaction") bool bFocusOnHitSurface=false;
    void SetDoorOpen(bool Open, bool Instant=false);
    void UpdateDoorVisual();
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Door",meta=(ClampMin="80",ClampMax="200")) float DoorWidth=120;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Door") float DoorHeight=230;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Door",meta=(ClampMin="80",ClampMax="120")) float DoorOpenAngle=100;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Door") FName DoorCloseCue=TEXT("DoorLatch");
    bool bDoorBlocked = false;
    bool IsClosed() const { return !bDoorOpen && FMath::Abs(DoorAngle)<.1f; }
    bool IsMoving() const { return !FMath::IsNearlyEqual(DoorAngle,bDoorOpen ? DoorOpenAngle:0.f,.1f); }
    int BreachIndex = -1;
    int DoorId = -1;
    bool bDoorOpen = false;
    float DoorAngle = 0;
    EKMStoryProp Kind = EKMStoryProp::Breach;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Visual;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Patch;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Backing;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HandleInside;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HandleOutside;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DoorDetail;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Frays;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> SurfaceDetails;
};
