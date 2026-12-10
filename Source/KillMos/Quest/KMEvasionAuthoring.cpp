#include "KMEvasionAuthoring.h"
#include "KMCommuteAuthoring.h"
#include "KMQuestFlow.h"
#include "KMStoryCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/SpotLightComponent.h"
#include "KMStorySettings.h"
#include "KMStorySave.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"

static AKMStoryMode* ModeOf(const AActor* A) { return A->GetWorld()->GetAuthGameMode<AKMStoryMode>(); }
static AKMStoryCharacter* PlayerOf(const AActor* A) { return Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(A,0)); }
AKMEvasionThreat::AKMEvasionThreat()
{
 PrimaryActorTick.bCanEverTick=true;
 Body=CreateDefaultSubobject<UBoxComponent>(TEXT("Body")); SetRootComponent(Body);
 Body->SetBoxExtent({35,35,65}); Body->SetCollisionProfileName(TEXT("Pawn"));
 Shape=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Silhouette")); Shape->SetupAttachment(Body);
 Shape->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Sphere.Sphere")));
 Shape->SetRelativeScale3D({.5,.6,1.2}); Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AKMEvasionThreat::BeginPlay() { Super::BeginPlay(); Home=GetActorLocation(); }
void AKMEvasionThreat::State(FName Name) { if(LastState!=Name) { LastState=Name;StateChanged(Name); } }
bool AKMEvasionThreat::PursuitBroken() const { return bStarted && LostTime>=ForgetSeconds; }
bool AKMEvasionThreat::HearImpact(FVector Location)
{
 auto* M=ModeOf(this);
 if(!M || !M->QuestFlow->IsQuestActive(RequiredQuest) || FVector::Dist(Location,GetActorLocation())>HearingRange) return false;
 FHitResult Hit; FCollisionQueryParams Q;Q.AddIgnoredActor(this);
 // Hearing is bounded to this local encounter; it does not affect the safe lodging.
 if(GetWorld()->LineTraceSingleByChannel(Hit,GetActorLocation(),Location,ECC_Visibility,Q) && FVector::Dist(Hit.ImpactPoint,Location)>HearingOcclusionTolerance) return false;
 UE_LOG(LogTemp,Display,TEXT("KM_THREAT_HEARD at=%s"),*Location.ToString());Attention=Location;AttentionLeft=AttentionSeconds;bAttentionObserved=true;State(TEXT("Distracted"));return true;
}
void AKMEvasionThreat::Tick(float Dt)
{
 Super::Tick(Dt); auto* M=ModeOf(this);auto* P=PlayerOf(this);
 if(!M || !P) return;
 const bool Active=(bStarted || M->QuestFlow->IsQuestActive(RequiredQuest)) && M->QuestFlow->Requirements(ActiveConditions);
 SetActorHiddenInGame(!Active);SetActorEnableCollision(Active);
 if(!Active) return; // Continues to exist inside the building after the quest; never enters the lodging.
 if(bPauseWhilePlayerUI && (!P->CanControlStoryWorld() || M->ActiveConversation.IsValid())) return;
 if(!bStarted) { bStarted=true;Grace=2;M->SayStoryText(AlertLineKey,FString(),4); }
 Grace=FMath::Max(0.f,Grace-Dt);
 FHitResult Hit;FCollisionQueryParams Q;Q.AddIgnoredActor(this);
 const FVector Eye=GetActorLocation()+FVector(0,0,35),Target=P->Camera->GetComponentLocation();
 const bool Clear=!GetWorld()->LineTraceSingleByChannel(Hit,Eye,Target,ECC_Visibility,Q) || Hit.GetActor()==P;
 const FVector Pos=P->GetActorLocation(),Min=Home-AllowedExtent,Max=Home+AllowedExtent;
 const bool Inside=Pos.X>=Min.X && Pos.X<=Max.X && Pos.Y>=Min.Y && Pos.Y<=Max.Y && FMath::Abs(Pos.Z-Home.Z)<160;
 bSeeing=Clear && Inside && FVector::Dist(Eye,Target)<DetectionRange;
 LostTime=bSeeing ? 0:LostTime+Dt;
 const bool Distracted=AttentionLeft>0;
 AttentionLeft=FMath::Max(0.f,AttentionLeft-Dt);
 FVector Goal=GetActorLocation();
 if(Distracted) { Goal=Attention;State(TEXT("Distracted")); }
 else if(bSeeing) { Goal=Pos;State(TEXT("Approaching")); }
 else State(PursuitBroken() ? TEXT("Searching"):TEXT("Listening"));
 Goal.X=FMath::Clamp(Goal.X,Min.X,Max.X);Goal.Y=FMath::Clamp(Goal.Y,Min.Y,Max.Y);Goal.Z=Home.Z;
 const FVector Delta=Goal-GetActorLocation();
 if(Delta.Size()>5)
 {
  SetActorRotation(FRotator(0,Delta.Rotation().Yaw,0));
  SetActorLocation(GetActorLocation()+Delta.GetClampedToMaxSize(ChaseSpeed*Dt),true);
 }
 if(!Distracted && bSeeing && Grace<=0 && FVector::Dist2D(GetActorLocation(),Pos)<CatchDistance && RecoveryPoint)
 {
  P->Tool->Cancel();P->GetCharacterMovement()->StopMovementImmediately();
  P->SetActorLocation(RecoveryPoint->GetActorLocation(),false,nullptr,ETeleportType::TeleportPhysics);
  if(auto* PC=Cast<APlayerController>(P->GetController())) PC->SetControlRotation(RecoveryPoint->GetActorRotation());
  SetActorLocation(Home,false,nullptr,ETeleportType::TeleportPhysics);Grace=3;LostTime=0;AttentionLeft=0;++RecoveryCount;
  M->ShowDeath(TEXT("death.caught"),TEXT("붙잡혔다."),TEXT("death.caught.respawn"),TEXT("가까운 곳에서 다시 시작합니다."));
  // The reaction line follows the death card instead of playing under it.
  M->SayStoryText(CaughtLineKey,FString(),5+AKMStoryMode::DeathHoldSeconds);State(TEXT("Retry"));
 }
}


AKMQuestArrival::AKMQuestArrival()
{
 PrimaryActorTick.bCanEverTick=true;Area=CreateDefaultSubobject<UBoxComponent>(TEXT("ArrivalArea"));SetRootComponent(Area);
 Area->SetBoxExtent({100,100,120});Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AKMQuestArrival::Tick(float Dt)
{
 Super::Tick(Dt);auto* M=ModeOf(this);auto* P=PlayerOf(this);
 if(RequiredQuest.IsNone() && AccessConditions.IsEmpty()) return;
 if(!M || !P || (!RequiredQuest.IsNone() && !M->QuestFlow->IsQuestActive(RequiredQuest)) || !M->QuestFlow->Requirements(AccessConditions)) return;
 const FVector Local=Area->GetComponentTransform().InverseTransformPosition(P->GetActorLocation());
 const FVector Size=Area->GetUnscaledBoxExtent();
 if(FMath::Abs(Local.X)>Size.X || FMath::Abs(Local.Y)>Size.Y || FMath::Abs(Local.Z)>Size.Z) {Observed=0;if(bRepeatable)bDone=false;return;}
 if(bDone) return;
 if(LookAtActor)
 {
  // A covered world view is not a player observation. In particular, reading
  // a messenger reply at an arrival must not silently verify its world clue.
  if(!P->CanControlStoryWorld() || M->ActiveConversation.IsValid()) {Observed=0;return;}
  const FVector Offset=LookAtActor->GetActorLocation()-P->Camera->GetComponentLocation();
  FHitResult Hit;FCollisionQueryParams Q;Q.AddIgnoredActor(P);Q.AddIgnoredActor(this);
  const bool Clear=!GetWorld()->LineTraceSingleByChannel(Hit,P->Camera->GetComponentLocation(),LookAtActor->GetActorLocation(),ECC_Visibility,Q) || Hit.GetActor()==LookAtActor;
  if(!Clear || FVector::DotProduct(Offset.GetSafeNormal(),P->Camera->GetForwardVector())<LookFacing) {Observed=0;return;}
  Observed+=Dt;if(Observed<LookSeconds) return;
 }
 if(CloseDoorOnArrival && CloseDoorOnArrival->bDoorOpen) CloseDoorOnArrival->SetDoorState(false);
 if(Threat && !Threat->PursuitBroken()) return;
 if(RepeatDestination)
 {
  P->GetCharacterMovement()->StopMovementImmediately();
  const FRotator Facing=bUseDestinationRotation ? RepeatDestination->GetActorRotation():P->GetActorRotation();
  if(!P->TeleportTo(RepeatDestination->GetActorLocation(),Facing)) return;
  if(bUseDestinationRotation) if(auto* PC=Cast<APlayerController>(P->GetController())) PC->SetControlRotation(Facing);
 }
 bDone=true;
 if(!BrokenPursuitFact.IsNone()) M->QuestFlow->SetFact(BrokenPursuitFact,1);
 if(!CompletionFact.IsNone()) M->QuestFlow->SetFact(CompletionFact,1);
 if(!LineKey.IsNone()) M->SayStoryText(LineKey,FString(),4);
 if(!ArrivalCue.IsNone())
  M->PlayCue(*ArrivalCue.ToString(),IsValid(ArrivalCueSource) ? ArrivalCueSource->GetActorLocation():GetActorLocation(),.48f);
}
void AKMQuestMapExit::Tick(float Dt)
{
 Super::Tick(Dt);auto* M=ModeOf(this);
 if (BedRestSeconds>=0.f && M) { TickBedRest(Dt,*M); return; }
 const bool Visible=M && M->QuestFlow->IsQuestComplete(CompletedQuest);
 SetActorHiddenInGame(!Visible);SetActorEnableCollision(Visible);
}
bool AKMQuestMapExit::UseIndependently(AKMStoryMode* M)
{
 if(BedRestSeconds>=0.f || bTravelRequested) return true;
 if(!M || !M->QuestFlow->IsQuestComplete(CompletedQuest) || Destination.IsNull()) return false;
 const FString Path=Destination.ToSoftObjectPath().GetLongPackageName();
 if(!FPackageName::DoesPackageExist(Path)) return false;
 if(bReclineBeforeTravel) return BeginBedRest();
 Travel(*M);
 return true;
}
void AKMQuestMapExit::Travel(AKMStoryMode& Mode)
{
 bTravelRequested=true;
 if(Mode.FinishStandaloneDay(RequiredQuest))return;
 if(RequiredQuest==TEXT("mon.laundry.next") &&
    FParse::Param(FCommandLine::Get(),TEXT("KMStopAfterMonday")))
 {
  UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_ONLY_COMPLETE"));
  UKismetSystemLibrary::QuitGame(this,nullptr,EQuitPreference::Quit,false);
  return;
 }
 const FString Path=Destination.ToSoftObjectPath().GetLongPackageName();
 const FString Options=!TransferFact.IsNone() && Mode.QuestFlow->GetFact(TransferFact)>0
  ? FString(TEXT("KMTransferFact="))+TransferFact.ToString():FString();
 if(auto* Session=GetGameInstance()->GetSubsystem<UKMStorySession>())
 {
  Session->PendingQuestTravelFacts.Reset();Session->PendingQuestTransferFact=TransferFact;
  for(FName Fact:CarryFacts)if(!Fact.IsNone())Session->PendingQuestTravelFacts.Add(Fact,Mode.QuestFlow->GetFact(Fact));
 }
 UGameplayStatics::OpenLevel(this,FName(*Path),true,Options);
}

AKMQuestFactLight::AKMQuestFactLight()
{
 PrimaryActorTick.bCanEverTick=true;
 Light=CreateDefaultSubobject<UPointLightComponent>(TEXT("QuestLight"));
 SetRootComponent(Light);
 Light->SetMobility(EComponentMobility::Movable);
}
void AKMQuestFactLight::BeginPlay()
{
 Super::BeginPlay();
 Light->SetVisibility(false);
}
void AKMQuestFactLight::Tick(float Dt)
{
 Super::Tick(Dt);
 if(auto* M=ModeOf(this); M && !LitFact.IsNone())
 {
  const bool Lit=M->QuestFlow->GetFact(LitFact)>0;
  if(Light->IsVisible()!=Lit) Light->SetVisibility(Lit);
 }
}

