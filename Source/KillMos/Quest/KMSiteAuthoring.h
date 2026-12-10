#pragma once
#include "CoreMinimal.h"
#include "KMCommuteAuthoring.h"
#include "GameFramework/Character.h"
#include "KMSiteAuthoring.generated.h"

// Level-authored day/night presentation. No story IDs or world coordinates here.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestScenePhase : public AActor
{
 GENERATED_BODY()
public:
 AKMQuestScenePhase();
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName NightFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName DawnFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bStartAtNight=false;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<class ADirectionalLight> Sun;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<class ASkyLight> Ambient;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<class AStaticMeshActor> Sky;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<class UMaterialInterface> DaySky;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<class UMaterialInterface> NightSky;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float DaySunIntensity=3;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float NightSunIntensity=.02f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float DayAmbientIntensity=.8f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float NightAmbientIntensity=.12f;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TArray<TObjectPtr<AActor>> NightLights;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TArray<TObjectPtr<AActor>> DayOnlyActors;
 UFUNCTION(BlueprintImplementableEvent) void PhaseChanged(bool Night);
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
private:
 TArray<float> Intensities;
 int32 Applied=-1;
};


// A short authored companion route, with visible travel and waiting for the player.
USTRUCT(BlueprintType)
struct FKMCompanionLeg
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName RequiredQuest;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<TObjectPtr<AActor>> Waypoints;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ArrivedFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<class UAnimSequence> StationAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bWaitForPlayer=true;
};
UCLASS(Blueprintable)
class KILLMOS_API AKMInspectionCompanion : public ACharacter
{
 GENERATED_BODY()
public:
 AKMInspectionCompanion();
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<class UCapsuleComponent> Body;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<class UStaticMeshComponent> Shape;
 // Optional cosmetic locomotion. The existing capsule, route and arrival facts remain authoritative.
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Presentation") TObjectPtr<class UAnimSequence> IdleAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Presentation") TObjectPtr<class UAnimSequence> WalkAnimation;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Presentation") bool bUseSimpleLocomotion=true;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Presentation",meta=(ClampMin="1")) float AnimationWalkSpeed=165;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Presentation",meta=(ClampMin="0")) float AnimationMoveThreshold=5;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Presentation",meta=(ClampMin="0")) float AnimationIdleDelay=.15f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMCompanionLeg> Legs;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float WalkSpeed=135;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float WaitDistance=650;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float ReachRadius=25;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float MaxStep=25;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ArrivedFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ArrivalDialogueKey;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) FName CurrentQuest;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) bool bAtStation=false;
 UFUNCTION(BlueprintImplementableEvent) void PresentationChanged(bool Walking);
 virtual void Tick(float Dt) override;
private:
 int32 Next=0;
 bool bWalking=false;
 TWeakObjectPtr<class UAnimSequence> PlayingAnimation;
 float AnimationStillTime=0;
 void UpdateLocomotionPresentation(float Dt, class UAnimSequence* StationAnimation=nullptr);
};

UCLASS(Blueprintable)
class KILLMOS_API AKMFactReaction : public AActor
{
 GENERATED_BODY()
public:
 AKMFactReaction();
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName TriggerFact;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<AActor> Target;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FVector Offset=FVector(0,12,0);
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float Duration=1;
 virtual void Tick(float Dt) override;
private:
 FVector Start;
 float Age=0;
 bool bTriggered=false;
};
