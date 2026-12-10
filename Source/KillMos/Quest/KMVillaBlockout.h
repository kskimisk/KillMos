#pragma once
#include "CoreMinimal.h"
#include "KMStoryMode.h"
#include "KMStoryEditableProp.h"
#include "GameFramework/HUD.h"
#include "KMVillaBlockout.generated.h"


UCLASS(Blueprintable)
class KILLMOS_API AKMVillaBlockoutDoor : public AKMStoryEditableProp
{
 GENERATED_BODY()
public:
 AKMVillaBlockoutDoor();
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bSliding=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float SlideDistance=85;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<UMaterialInterface> BlockoutMaterial;
 UPROPERTY(VisibleAnywhere) TObjectPtr<class UStaticMeshComponent> SlidingGrip;
 virtual void OnConstruction(const FTransform& Transform) override;
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
 virtual FVector FocusLocation(const FVector& ViewFrom=FVector::ZeroVector) const override;
 UFUNCTION(BlueprintCallable) void RefreshBlockout() { RefreshAppearance(); Appearance(); }
private:
 void Appearance();
};

