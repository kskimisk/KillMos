#pragma once
#include "CoreMinimal.h"
#include "InputCoreTypes.h"
#include "Camera/CameraTypes.h"
#include "KMCommuteAuthoring.h"
#include "KMEvasionAuthoring.generated.h"
class UBoxComponent;
class AKMStoryCharacter;
class UPointLightComponent;
class USpotLightComponent;


// Intentionally neither a mosquito hunt target nor a melee damage target.
UCLASS(Blueprintable)
class KILLMOS_API AKMEvasionThreat : public AActor
{
 GENERATED_BODY()
public:
 AKMEvasionThreat();
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UBoxComponent> Body;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UStaticMeshComponent> Shape;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName RequiredQuest;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bPauseWhilePlayerUI=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> ActiveConditions;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<AActor> RecoveryPoint;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FVector AllowedExtent=FVector(430,360,100);
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float ChaseSpeed=105;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float DetectionRange=1200;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float CatchDistance=65;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float ForgetSeconds=1.2f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float AttentionSeconds=4;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float HearingRange=1300;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float HearingOcclusionTolerance=160;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName AlertLineKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CaughtLineKey;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) bool bAttentionObserved=false;
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) int32 RecoveryCount=0;
 UFUNCTION(BlueprintCallable) bool HearImpact(FVector Location);
 UFUNCTION(BlueprintPure) bool PursuitBroken() const;
 UFUNCTION(BlueprintImplementableEvent) void StateChanged(FName State);
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
private:
 FVector Home,Attention;
 float AttentionLeft=0,LostTime=0,Grace=0;
 bool bStarted=false,bSeeing=false;
 FName LastState;
 void State(FName Name);
};


// Arrival, observation and safe-exit conditions authored using actor references and a box.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestArrival : public AActor
{
 GENERATED_BODY()
public:
 AKMQuestArrival();
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UBoxComponent> Area;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName RequiredQuest;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> AccessConditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bRepeatable=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bUseDestinationRotation=false;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CompletionFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName BrokenPursuitFact;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<AKMEvasionThreat> Threat;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<AActor> LookAtActor;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<AActor> RepeatDestination;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<AKMStoryEditableProp> CloseDoorOnArrival;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float LookSeconds=.6f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float LookFacing=.85f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName LineKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ArrivalCue;
 UPROPERTY(EditInstanceOnly,BlueprintReadWrite) TObjectPtr<AActor> ArrivalCueSource;
 virtual void Tick(float Dt) override;
private:
 float Observed=0;
 bool bDone=false;
};

UCLASS(Blueprintable)
class KILLMOS_API AKMQuestMapExit : public AKMQuestConversation
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CompletedQuest;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName TransferFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> CarryFacts;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TSoftObjectPtr<UWorld> Destination;
 // The camera finishes at this pose relative to the shared bed, so it follows edits to the room.
 UPROPERTY(EditInstanceOnly,Category="Bed") bool bReclineBeforeTravel=false;
 UPROPERTY(EditInstanceOnly,Category="Bed",meta=(EditCondition="bReclineBeforeTravel")) FName ReclineBedTag=TEXT("KMCommon:Part.Final_ANNEX_bed");
 UPROPERTY(EditInstanceOnly,Category="Bed",meta=(EditCondition="bReclineBeforeTravel",Units="cm")) FVector PillowEyeOffset=FVector(0,52,86);
 UPROPERTY(EditInstanceOnly,Category="Bed",meta=(EditCondition="bReclineBeforeTravel")) FRotator PillowLook=FRotator(38,-64,-25);
 virtual bool UseIndependently(AKMStoryMode* Mode) override;
 virtual void Tick(float Dt) override;
 virtual void CalcCamera(float Dt,FMinimalViewInfo& OutView) override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
 bool IsFullyAsleep() const;
private:
 bool BeginBedRest();
 void TickBedRest(float Dt,AKMStoryMode& Mode);
 void Travel(AKMStoryMode& Mode);
 float BedRestSeconds=-1.f;
 bool bTravelRequested=false;
 bool bRestoreHUD=false;
 FMinimalViewInfo BedStartView;
 FTransform PillowView;
};

// Reusable lamp whose output follows an authored quest fact.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestFactLight : public AActor
{
 GENERATED_BODY()
public:
 AKMQuestFactLight();
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<UPointLightComponent> Light;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName LitFact;
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
};

