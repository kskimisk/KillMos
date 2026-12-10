#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KMGameplayReview.generated.h"

// Opt-in traversal regression driver. Never enabled by normal play or map assets.
UCLASS(NotBlueprintable,Transient)
class AKMGameplayReview : public AActor
{
 GENERATED_BODY()
public:
 AKMGameplayReview();
 virtual void BeginPlay() override;
 virtual void Tick(float Dt) override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
 bool HasFinished() const { return bFinished; }
private:
 TArray<TSharedPtr<class FJsonValue>> Steps;
 int32 Step=0,Waypoint=0,RecoveryWaypoint=0;
 float Age=0,StepAge=0,Stalled=0,NextInput=0,ReleaseAt=0;
 float PeakStepSpeed=0;
 bool bUiKeySent=false;
 bool bHazardRetreating=false,bHazardReturning=false;
 FVector Previous=FVector::ZeroVector;
 FKey HeldKey;
 TSet<FName> ObservedReplies;
 TSet<FName> MovementLockChecked;
 TSet<FString> SpeakerCaptures;
 int32 FramedStep = INDEX_NONE;
 TWeakObjectPtr<AActor> FramedActor;
 FName MovementLockQuest;
 FVector MovementLockOrigin=FVector::ZeroVector;
 int32 WalkProbeStep=INDEX_NONE;
 FVector WalkProbeOrigin=FVector::ZeroVector;
 float WalkProbeInitialYaw=0.f;
 bool bWalkProbeKeySent=false;
 bool bFinished=false,bRecording=false;
 bool bLoggedCaptureWindow=false;
 int32 CompletedLaundryNoteStep=INDEX_NONE;
 double LaundryNoteProbeStarted=0.;
 double LaundryNoteWorldTime=0.;
 FVector LaundryNotePawnLocation=FVector::ZeroVector;
 FString AudioName;
 FString MetricsDirectory;
 TArray<float> MeasuredFrameMs,MeasuredGpuMs;
 void Finish(bool Success,const FString& Reason);
 void ReleaseKey();
 void Press(const FKey& Key,float Duration);
 // Screen-driven inspection only: relative input, without map positions or quest writes.
 FString ScreenCommandPath,ScreenAckPath;
 int32 ScreenCommandId=0;
 float ScreenBusyUntil=0,ScreenCaptureAt=0,ScreenPollAt=0,ScreenStopAt=0;
 bool bScreenPending=false;
 bool bScreenPauseBetween=false;
 bool bScreenPerfStarted=false;
 FRotator ScreenLookFrom,ScreenLookTo;
 float ScreenLookStart=0,ScreenLookEnd=0;
 TArray<FKey> ScreenHeld,ScreenPulsed;
 void TickScreenInput(float Dt);
 void ScreenKey(FKey Key,bool Down);
};
