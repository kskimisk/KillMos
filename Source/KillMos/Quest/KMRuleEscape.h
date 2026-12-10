#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KMQuestFlow.h"
#include "KMStoryEditableProp.h"
#include "KMRuleEscape.generated.h"
class UBoxComponent;
class UStaticMeshComponent;
class AKMStoryEditableProp;
class USoundBase;

UCLASS(Blueprintable)
class KILLMOS_API AKMRuleDoor : public AKMStoryEditableProp
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<UMaterialInterface> LeafMaterial;
 void RefreshRuleLeaf() { BuildUprightLeaf(); }
 virtual void OnConstruction(const FTransform& Transform) override;
 virtual void BeginPlay() override;
 virtual FString EditablePrompt() const override;
 virtual FVector FocusLocation(const FVector& ViewFrom=FVector::ZeroVector) const override;
private:
 void BuildUprightLeaf();
};

// A physical map boundary; carries actual prior state, never fabricates a checkpoint.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestLevelGateway : public AActor
{
 GENERATED_BODY()
public:
 AKMQuestLevelGateway();
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UBoxComponent> Area;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName RequiredQuest;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CompletionFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName TransferFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName DestinationStartTag;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> AccessConditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TSoftObjectPtr<UWorld> Destination;
 virtual void Tick(float Dt) override;
private:
 bool bTravelling=false;
};

// Waypoint pursuit with real occlusion and delayed physical door forcing.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestPatrolThreat : public AActor
{
 GENERATED_BODY()
public:
 AKMQuestPatrolThreat();
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UBoxComponent> Body;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Shape;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> ActiveConditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<TObjectPtr<AActor>> Route;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<TObjectPtr<AKMStoryEditableProp>> ForceableDoors;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<AActor> Recovery;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FVector BoundsMin;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FVector BoundsMax;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FVector SafeCenter;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FVector SafeExtent=FVector::ZeroVector;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float PatrolSpeed=175;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float ChaseSpeed=360;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float DetectionRange=1200;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float DoorForceSeconds=3;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float NavigationRadius=75;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float CatchDistance=92;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bWaitForFirstSight=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CaughtFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName DoorForcedFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName AlertLine;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName DoorLine;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CaughtLine;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<USoundBase> PressureSound;
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
private:
 FVector Home,LastSeen;
 int32 RouteIndex=0;
 float Lost=5,Grace=2,DoorAge=0,Blocked=0;
 bool bHunting=false,bAnnounced=false;
 TWeakObjectPtr<AKMStoryEditableProp> PressedDoor;
};
