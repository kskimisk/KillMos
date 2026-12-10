#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"
#include "KMSharedLayout.generated.h"

// Asset-only presentation, with no archetype or actor reference into a day map.
UCLASS(Blueprintable)
class KILLMOS_API AKMSharedVisual : public AActor
{
 GENERATED_BODY()
public:
 AKMSharedVisual();
 virtual void PostInitializeComponents() override;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TArray<TObjectPtr<class UStaticMeshComponent>> MeshParts;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TArray<TObjectPtr<class ULightComponentBase>> LightParts;
 UFUNCTION(BlueprintCallable,Category="Shared layout|Editor") UStaticMeshComponent* AddMeshPart(class UStaticMesh* Mesh,FTransform WorldPlacement,const TArray<class UMaterialInterface*>& Materials,FName CollisionProfile,bool Visible,bool Shadow);
 UFUNCTION(BlueprintCallable,Category="Shared layout|Editor") ULightComponentBase* AddLightPart(TSubclassOf<ULightComponentBase> LightClass,FTransform WorldPlacement);
 UFUNCTION(BlueprintCallable,Category="Shared layout|Editor") void RegisterParts();
};

// Persistent day actors retain their original identities and quest references.
// Only an ID and relative transform point into the shared architectural level.
UCLASS(ClassGroup=(KillMos),meta=(BlueprintSpawnableComponent))
class KILLMOS_API UKMSharedPlacementComponent : public UActorComponent
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") FName SourceId;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") FTransform LocalPlacement;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") bool bVisualProxy=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") bool bMirrorVisibility=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") bool bMirrorCollision=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") bool bMirrorTransform=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") bool bMirrorMaterials=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") bool bMirrorLight=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") bool bDoorDimensions=false;
 UFUNCTION(BlueprintCallable,Category="Shared layout") static UKMSharedPlacementComponent* BindActor(AActor* Target,FName Id,FTransform Relative);
 void InitializeBinding(AActor* Source,bool bEditor);
 void UpdateBinding(bool bEditor);
 void DisableProxyRendering();
 bool IsResolved() const {return SourceActor.IsValid();}
 const AActor* BoundSource() const { return SourceActor.Get(); }
 AActor* PresentationSource() const {return bVisualProxy && SourceActor.IsValid()?SourceActor.Get():GetOwner();}
private:
 TWeakObjectPtr<AActor> SourceActor;
 FTransform LastSource,LastOwner;
 bool bInitialized=false,bAppliedProxy=false;
 bool bLastHidden=false,bLastCollision=false;
 FTransform SourceTransform() const;
 void ApplyPlacement(bool bEditor);
 void ApplyLeafMaterial();
 UPROPERTY(Transient,DuplicateTransient) TObjectPtr<class UStaticMeshComponent> MountedLeafVisual;
};

UCLASS(Blueprintable)
class KILLMOS_API AKMSharedLayoutAnchor : public AActor
{
 GENERATED_BODY()
public:
 AKMSharedLayoutAnchor();
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") FName SourceId;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Door assembly") bool bDoorway=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Door assembly") bool bWindowAssembly=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Door assembly",meta=(ClampMin="60")) float DoorWidth=100;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Door assembly",meta=(ClampMin="180")) float DoorHeight=210;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Door assembly") float OpeningShift=0;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Door assembly") TObjectPtr<class UMaterialInterface> FrameMaterial;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Door assembly") TObjectPtr<class UMaterialInterface> LeafMaterial;
 // Centred 100 x 225 cm presentation. The moving door still supplies focus, sweep and collision.
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Door assembly") TObjectPtr<class UStaticMesh> LeafPresentationMesh;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Door assembly") FText SignText;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Door assembly") bool bSignOnReverseSide=false;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<class UTextRenderComponent> Sign;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<class UStaticMeshComponent> PreviewLeaf;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<class UStaticMeshComponent> FrameHinge;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<class UStaticMeshComponent> FrameLatch;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<class UStaticMeshComponent> FrameHead;
 UFUNCTION(BlueprintPure,Category="Shared layout") FTransform BindingTransform() const;
 UFUNCTION(CallInEditor,BlueprintCallable,Category="Shared layout") void RefreshAssembly();
 virtual void OnConstruction(const FTransform& Transform) override;
};

UCLASS(Blueprintable)
class KILLMOS_API AKMSharedLayoutRoot : public AActor
{
 GENERATED_BODY()
public:
 AKMSharedLayoutRoot();
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Shared layout") TArray<FName> HideUnlessBound;
 UFUNCTION(CallInEditor,BlueprintCallable,Category="Shared layout") void RefreshBindings();
 UFUNCTION(BlueprintCallable,Category="Shared layout") static void PrepareWorld(UObject* WorldContext);
 UFUNCTION(BlueprintCallable,Category="Shared layout|Editor") static TArray<AActor*> CopyToSharedLevel(UObject* WorldContext,const TArray<AActor*>& Actors,const FString& PackageName);
 UFUNCTION(BlueprintCallable,Category="Shared layout|Editor") static bool AddSharedLevel(UObject* WorldContext,const FString& PackageName);
 UFUNCTION(BlueprintCallable,Category="Shared layout|Editor") static AActor* SpawnSharedActor(UObject* WorldContext,const FString& PackageName,TSubclassOf<AActor> ActorClass,FTransform Transform);
 UFUNCTION(BlueprintPure,Category="Shared layout") static AActor* PresentationSource(AActor* Actor);
 UFUNCTION(BlueprintCallable,Category="Shared layout|Editor") static void RenewSharedActorGuids(UObject* WorldContext);
 virtual void Tick(float Delta) override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
 virtual bool ShouldTickIfViewportsOnly() const override {return true;}
private:
 TMap<FName,TWeakObjectPtr<AActor>> Sources;
 TArray<TWeakObjectPtr<UKMSharedPlacementComponent>> Bindings;
 bool bReady=false;
 float AuditAge=0,AuditNext=0;
 bool bMaterialAudited=false;
};
