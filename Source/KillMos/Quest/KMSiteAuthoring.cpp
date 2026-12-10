#include "KMSiteAuthoring.h"
#include "KMEvasionAuthoring.h"
#include "KMQuestFlow.h"
#include "KMStoryCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Animation/AnimSequence.h"
#include "Animation/AnimSingleNodeInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMeshActor.h"
#include "Components/LightComponent.h"
#include "Components/SkyLightComponent.h"

AKMQuestScenePhase::AKMQuestScenePhase() { PrimaryActorTick.bCanEverTick=true; RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Phase")); }
void AKMQuestScenePhase::BeginPlay()
{
 Super::BeginPlay();
 for(AActor* A:NightLights) { auto* L=A ? A->FindComponentByClass<ULightComponent>():nullptr; Intensities.Add(L ? L->Intensity:0); }
}
void AKMQuestScenePhase::Tick(float Dt)
{
 Super::Tick(Dt); const auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 if(!M || !M->QuestFlow) return;
 const bool Night=(bStartAtNight || (!NightFact.IsNone() && M->QuestFlow->GetFact(NightFact)>0)) &&
                  (DawnFact.IsNone() || M->QuestFlow->GetFact(DawnFact)<=0);
 if(Applied==int32(Night)) return; Applied=int32(Night);
 if(Sun) Sun->GetLightComponent()->SetIntensity(Night ? NightSunIntensity:DaySunIntensity);
 if(Ambient) Ambient->GetLightComponent()->SetIntensity(Night ? NightAmbientIntensity:DayAmbientIntensity);
 if(Sky && (Night ? NightSky:DaySky)) Sky->GetStaticMeshComponent()->SetMaterial(0,Night ? NightSky:DaySky);
 for(int32 I=0;I<NightLights.Num();++I) if(AActor* A=NightLights[I])
  if(auto* L=A->FindComponentByClass<ULightComponent>()) L->SetIntensity(Night && Intensities.IsValidIndex(I) ? Intensities[I]:0);
 for(AActor* A:DayOnlyActors) if(A) { A->SetActorHiddenInGame(Night); A->SetActorEnableCollision(!Night); }
 UE_LOG(LogTemp,Display,TEXT("KM_SCENE_PHASE night=%d"),Night); PhaseChanged(Night);
}


AKMInspectionCompanion::AKMInspectionCompanion()
{
 PrimaryActorTick.bCanEverTick=true;
 Body=GetCapsuleComponent();Body->InitCapsuleSize(23,88);
 GetCharacterMovement()->bRunPhysicsWithNoController=true;GetCharacterMovement()->MaxWalkSpeed=WalkSpeed;GetCharacterMovement()->MaxStepHeight=MaxStep;
 Shape=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("TechnicianProxy"));Shape->SetupAttachment(Body);
 Shape->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));Shape->SetRelativeScale3D({.45,.45,1.65});Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AKMInspectionCompanion::Tick(float Dt)
{
 Super::Tick(Dt);
 // Fact-gated companions can wait offstage for a whole night. Disabled collision
 // must not make their CharacterMovement fall through the level while hidden.
 if(IsHidden()) {GetCharacterMovement()->StopMovementImmediately();GetCharacterMovement()->DisableMovement();return;}
 if(GetCharacterMovement()->MovementMode==MOVE_None)GetCharacterMovement()->SetMovementMode(MOVE_Walking);
 auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>();auto* P=UGameplayStatics::GetPlayerPawn(this,0);
 const FKMCompanionLeg* Leg=nullptr;
 if(M && M->QuestFlow)
  for(const auto& L:Legs) if(M->QuestFlow->IsQuestActive(L.RequiredQuest)) {Leg=&L;break;}
 UpdateLocomotionPresentation(Dt,Leg && CurrentQuest==Leg->RequiredQuest && bAtStation ? Leg->StationAnimation.Get() : nullptr);
 if(!M || !P) return;
 if(!Leg) return;
 if(CurrentQuest!=Leg->RequiredQuest) {CurrentQuest=Leg->RequiredQuest;Next=0;bAtStation=false;UE_LOG(LogTemp,Display,TEXT("KM_COMPANION_LEG %s"),*CurrentQuest.ToString());}
 if(Next>=Leg->Waypoints.Num())
 {
  if(!bAtStation)
  {
   bAtStation=true;bWalking=false;
   if(Leg->StationAnimation && !Leg->Waypoints.IsEmpty() && Leg->Waypoints.Last())
   {
    SetActorRotation(FRotator(0,Leg->Waypoints.Last()->GetActorRotation().Yaw,0));
    GetCharacterMovement()->StopMovementImmediately();
    UpdateLocomotionPresentation(Dt,Leg->StationAnimation);
    UE_LOG(LogTemp,Display,TEXT("KM_COMPANION_STATION_ANIMATION quest=%s clip=%s"),*CurrentQuest.ToString(),*GetNameSafe(Leg->StationAnimation));
   }
   UE_LOG(LogTemp,Display,TEXT("KM_COMPANION_ARRIVED %s"),*CurrentQuest.ToString());
   if(!Leg->ArrivedFact.IsNone()) M->QuestFlow->SetFact(Leg->ArrivedFact,1);
   if(!ArrivedFact.IsNone()) M->QuestFlow->SetFact(ArrivedFact,1);
   PresentationChanged(false);
   if(!ArrivalDialogueKey.IsNone()) M->SayStoryText(ArrivalDialogueKey,FString(),3);
  }
  return;
 }
 if(!Leg->Waypoints[Next] || (Leg->bWaitForPlayer && FVector::Dist2D(P->GetActorLocation(),GetActorLocation())>WaitDistance)) return;
 const FVector Delta=Leg->Waypoints[Next]->GetActorLocation()-GetActorLocation();
 if(Delta.Size2D()<ReachRadius && FMath::Abs(Delta.Z)<45) {++Next;return;}
 GetCharacterMovement()->MaxWalkSpeed=WalkSpeed;GetCharacterMovement()->MaxStepHeight=MaxStep;
 SetActorRotation(FRotator(0,Delta.Rotation().Yaw,0));AddMovementInput(Delta.GetSafeNormal2D(),1,true);
 if(FParse::Param(FCommandLine::Get(),TEXT("KMReviewDoorAudit")) && GetVelocity().Size2D()<2 && GFrameCounter%120==0)
 {
  FHitResult Hit;FCollisionQueryParams Q;Q.AddIgnoredActor(this);
  GetWorld()->SweepSingleByChannel(Hit,GetActorLocation(),GetActorLocation()+Delta.GetSafeNormal2D()*90,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(GetCapsuleComponent()->GetScaledCapsuleRadius(),GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),Q);
  UE_LOG(LogTemp,Display,TEXT("KM_COMPANION_BLOCKED actor=%s quest=%s next=%d pos=%s goal=%s obstruction=%s"),*GetActorNameOrLabel(),*CurrentQuest.ToString(),Next,*GetActorLocation().ToString(),*Leg->Waypoints[Next]->GetActorLocation().ToString(),*GetNameSafe(Hit.GetActor()));
 }
 if(!bWalking) {bWalking=true;PresentationChanged(true);}
}
void AKMInspectionCompanion::UpdateLocomotionPresentation(float Dt,UAnimSequence* StationAnimation)
{
 auto* Visual=GetMesh();
 if(!bUseSimpleLocomotion || !Visual || !Visual->GetSkeletalMeshAsset() || !IdleAnimation || !WalkAnimation) return;
 // Actual movement also covers slowing down, waiting for the player and a completed leg.
 const float Speed=GetVelocity().Size2D();
 const bool HasSpeed=Speed>AnimationMoveThreshold;
 AnimationStillTime=HasSpeed ? 0.f : AnimationStillTime+Dt;
 const bool Moving=!StationAnimation && (HasSpeed || (PlayingAnimation.Get()==WalkAnimation.Get() && AnimationStillTime<AnimationIdleDelay));
 UAnimSequence* Clip=StationAnimation ? StationAnimation : Moving ? WalkAnimation.Get():IdleAnimation.Get();
 if(PlayingAnimation.Get()!=Clip)
 {
  Visual->PlayAnimation(Clip,!StationAnimation);PlayingAnimation=Clip;
  UE_LOG(LogTemp,Display,TEXT("KM_COMPANION_ANIMATION actor=%s walking=%d speed=%.2f"),*GetName(),Moving,Speed);
 }
 Visual->SetPlayRate(Moving ? FMath::Clamp((HasSpeed ? Speed : WalkSpeed)/FMath::Max(1.f,AnimationWalkSpeed),.35f,1.8f):1.f);
 Shape->SetVisibility(false);
}
AKMFactReaction::AKMFactReaction() {PrimaryActorTick.bCanEverTick=true;RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Response"));}
void AKMFactReaction::Tick(float Dt)
{
 Super::Tick(Dt);auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 if(!M || !Target || TriggerFact.IsNone() || M->QuestFlow->GetFact(TriggerFact)<=0) return;
 if(!bTriggered) {bTriggered=true;Start=Target->GetActorLocation();UE_LOG(LogTemp,Display,TEXT("KM_FACT_REACTION %s"),*TriggerFact.ToString());}
 Age+=Dt;Target->SetActorLocation(FMath::Lerp(Start,Start+Offset,FMath::Clamp(Age/FMath::Max(.01f,Duration),0.f,1.f)));
}
