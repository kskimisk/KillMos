#include "KMRuleEscape.h"
#include "KMCommuteAuthoring.h"
#include "KMStoryCharacter.h"
#include "KMStoryEditableProp.h"
#include "KMStorySave.h"
#include "Camera/CameraComponent.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/PackageName.h"

void AKMRuleDoor::BuildUprightLeaf()
{
 if(Action!=EKMEditableAction::Door)return;
 Visual->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
 Visual->SetRelativeScale3D(FVector(.06f,DoorWidth/100.f,DoorHeight/100.f));
 if(LeafMaterial)Visual->SetMaterial(0,LeafMaterial);
 Visual->SetVisibility(true);Visual->SetCollisionProfileName(TEXT("BlockAll"));
 DoorDetail->SetVisibility(false);HandleInside->SetVisibility(true);HandleOutside->SetVisibility(true);UpdateDoorVisual();
 for(auto* Handle:{HandleInside.Get(),HandleOutside.Get()})
 {
  Handle->AttachToComponent(Visual,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
  Handle->SetAbsolute(false,false,true);
  Handle->SetRelativeLocation(FVector(Handle==HandleInside ? 85.f:-85.f,-35.f,0));
  Handle->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
  Handle->SetWorldScale3D(FVector(.05f,.22f,.05f));
  Handle->SetCollisionEnabled(ECollisionEnabled::QueryOnly);Handle->SetCollisionResponseToAllChannels(ECR_Ignore);Handle->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
 }
}
FString AKMRuleDoor::EditablePrompt() const
{
 if(Action!=EKMEditableAction::Door)return Super::EditablePrompt();
 if(bDoorBlocked && IsMoving())return TEXT("문이 몸에 걸렸다. 한 걸음 물러서자.");
 return bDoorOpen ? TEXT("F · 문 닫기"):TEXT("F · 문 열기");
}
FVector AKMRuleDoor::FocusLocation(const FVector& ViewFrom) const
{
 FVector Closest;
 if(Action==EKMEditableAction::Door && Visual->GetClosestPointOnCollision(ViewFrom,Closest)>=0)return Closest;
 return Super::FocusLocation(ViewFrom);
}
void AKMRuleDoor::OnConstruction(const FTransform& Transform){Super::OnConstruction(Transform);BuildUprightLeaf();}
void AKMRuleDoor::BeginPlay(){Super::BeginPlay();BuildUprightLeaf();}

AKMQuestLevelGateway::AKMQuestLevelGateway()
{
 PrimaryActorTick.bCanEverTick=true;Area=CreateDefaultSubobject<UBoxComponent>(TEXT("Boundary"));SetRootComponent(Area);
 Area->SetBoxExtent({120,100,100});Area->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AKMQuestLevelGateway::Tick(float Dt)
{
 Super::Tick(Dt);auto* M=GetWorld()->GetAuthGameMode<AKMCommutePrototypeMode>();
 auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
 if(bTravelling || !M || !P || !P->CanControlStoryWorld() || M->ActiveConversation.IsValid() ||
    !M->QuestFlow->IsQuestActive(RequiredQuest) || !M->QuestFlow->Requirements(AccessConditions))return;
 const FVector V=Area->GetComponentTransform().InverseTransformPosition(P->GetActorLocation()),S=Area->GetUnscaledBoxExtent();
 if(FMath::Abs(V.X)>S.X || FMath::Abs(V.Y)>S.Y || FMath::Abs(V.Z)>S.Z)return;
 // The final exit ends the game in place; any other gateway needs a destination that still exists.
 const FString Path=Destination.IsNull()?FString():Destination.ToSoftObjectPath().GetLongPackageName();
 if(!M->EndsStoryHere(RequiredQuest) && (Path.IsEmpty() || !FPackageName::DoesPackageExist(Path)))return;
 auto* Session=GetGameInstance()->GetSubsystem<UKMStorySession>();if(!Session)return;
 bTravelling=true;
 if(!CompletionFact.IsNone())M->QuestFlow->SetFact(CompletionFact,1);
 if(M->FinishStandaloneDay(RequiredQuest))return;
 Session->PendingQuestTravelFacts=M->QuestFlow->CaptureSnapshot().Facts;
 for(FName Completed:M->QuestFlow->CaptureSnapshot().Completed)
  if(!Session->PendingQuestTravelFacts.Contains(Completed))Session->PendingQuestTravelFacts.Add(Completed,1);
 Session->PendingQuestTransferFact=TransferFact;
 Session->PendingQuestTravelFacts.Add(TransferFact,1);
 UE_LOG(LogTemp,Display,TEXT("KM_PHYSICAL_GATEWAY destination=%s carried=%d"),*Path,Session->PendingQuestTravelFacts.Num());
 FString Options=TEXT("KMTransferFact=")+TransferFact.ToString();
 if(!DestinationStartTag.IsNone())Options+=TEXT("?KMStartTag=")+DestinationStartTag.ToString();
 UGameplayStatics::OpenLevel(this,FName(*Path),true,Options);
}
AKMQuestPatrolThreat::AKMQuestPatrolThreat()
{
 PrimaryActorTick.bCanEverTick=true;Body=CreateDefaultSubobject<UBoxComponent>(TEXT("Body"));SetRootComponent(Body);
 Body->SetBoxExtent({72,72,83});Body->SetCollisionProfileName(TEXT("Pawn"));
 Shape=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Organ"));Shape->SetupAttachment(Body);Shape->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
void AKMQuestPatrolThreat::BeginPlay(){Super::BeginPlay();Home=GetActorLocation();}
void AKMQuestPatrolThreat::Tick(float Dt)
{
 Super::Tick(Dt);auto* M=GetWorld()->GetAuthGameMode<AKMCommutePrototypeMode>();auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
 if(!M || !P)return;
 const bool Active=M->QuestFlow->Requirements(ActiveConditions);SetActorHiddenInGame(!Active);SetActorEnableCollision(Active);if(!Active)return;
 if(!P->CanControlStoryWorld() || M->ActiveConversation.IsValid())return;
 Grace=FMath::Max(0.f,Grace-Dt);
 const FVector Player=P->GetActorLocation(),Eye=GetActorLocation()+FVector(0,0,45),To=Player-GetActorLocation();
 const FVector SafeDelta=(Player-SafeCenter).GetAbs();
 const bool Safe=SafeExtent.X>0 && SafeDelta.X<=SafeExtent.X && SafeDelta.Y<=SafeExtent.Y && SafeDelta.Z<=SafeExtent.Z;
 const bool InBounds=!Safe && Player.X>=BoundsMin.X-CatchDistance && Player.X<=BoundsMax.X+CatchDistance && Player.Y>=BoundsMin.Y-CatchDistance && Player.Y<=BoundsMax.Y+CatchDistance && FMath::Abs(To.Z)<150;
 FHitResult Sight;FCollisionQueryParams Q;Q.AddIgnoredActor(this);
 const bool Clear=!GetWorld()->LineTraceSingleByChannel(Sight,Eye,P->Camera->GetComponentLocation(),ECC_Visibility,Q) || Sight.GetActor()==P;
 const bool Seen=InBounds && Clear && To.Size2D()<DetectionRange && (FVector::DotProduct(To.GetSafeNormal2D(),GetActorForwardVector())>-.15f || To.Size2D()<180);
 if(Seen)
 {
  if(!bHunting)UE_LOG(LogTemp,Display,TEXT("KM_PATROL_CHASE player=%s"),*Player.ToString());
  bHunting=true;LastSeen=Player;Lost=0;
  if(!bAnnounced){bAnnounced=true;M->SayStoryText(AlertLine,FString(),3);}
 }
 else Lost+=Dt;
 if(bWaitForFirstSight && !bAnnounced)return;
 if(bHunting && Lost>6.f && !PressedDoor.IsValid())
 {
  bHunting=false;float Best=MAX_flt;
  for(int32 I=0;I<Route.Num();++I)if(Route[I])
  {
   FHitResult Hit;const FVector Point=Route[I]->GetActorLocation();
   const bool CanSee=!GetWorld()->LineTraceSingleByChannel(Hit,Eye,Point+FVector(0,0,30),ECC_Visibility,Q);
   const float D=FVector::Dist2D(GetActorLocation(),Point);
   if(CanSee && D<Best){Best=D;RouteIndex=I;}
  }
  UE_LOG(LogTemp,Display,TEXT("KM_PATROL_LOST route=%d"),RouteIndex);
 }
 FVector Goal=GetActorLocation();
 if(bHunting)Goal=LastSeen;
 else if(!Route.IsEmpty() && Route[RouteIndex])
 {
  Goal=Route[RouteIndex]->GetActorLocation();
  if(FVector::Dist2D(GetActorLocation(),Goal)<12){RouteIndex=(RouteIndex+1)%Route.Num();if(Route[RouteIndex])Goal=Route[RouteIndex]->GetActorLocation();}
 }
 Goal.X=FMath::Clamp(Goal.X,BoundsMin.X,BoundsMax.X);Goal.Y=FMath::Clamp(Goal.Y,BoundsMin.Y,BoundsMax.Y);Goal.Z=Home.Z;
 // Steer through authored junctions with body clearance. Ignore doors only
 // when planning; physical movement still collides and must force them open.
 FCollisionQueryParams PathQuery;PathQuery.AddIgnoredActor(this);PathQuery.AddIgnoredActor(P);
 for(AKMStoryEditableProp* D:ForceableDoors)if(D)PathQuery.AddIgnoredActor(D);
 auto Walkable=[&](FVector From,FVector ToPoint)
 {
  FHitResult H;return !GetWorld()->SweepSingleByChannel(H,From,ToPoint,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeSphere(NavigationRadius),PathQuery);
 };
 FVector Steering=Goal;
 if(!Walkable(GetActorLocation(),Goal))
 {
  TArray<FVector> Nodes;Nodes.Add(GetActorLocation());for(AActor* N:Route)if(N)Nodes.Add(N->GetActorLocation());Nodes.Add(Goal);
  const int32 Count=Nodes.Num();TArray<float> Dist;Dist.Init(MAX_flt,Count);Dist[0]=0;TArray<int32> Parent;Parent.Init(-1,Count);TArray<bool> Used;Used.Init(false,Count);
  for(int32 K=0;K<Count;++K)
  {
   int32 U=-1;for(int32 I=0;I<Count;++I)if(!Used[I] && (U<0 || Dist[I]<Dist[U]))U=I;
   if(U<0 || Dist[U]==MAX_flt || U==Count-1)break;Used[U]=true;
   for(int32 V=1;V<Count;++V)if(!Used[V])
   {
    const float Candidate=Dist[U]+FVector::Dist2D(Nodes[U],Nodes[V]);
    if(Candidate<Dist[V] && Walkable(Nodes[U],Nodes[V])){Dist[V]=Candidate;Parent[V]=U;}
   }
  }
  int32 Next=Count-1;
  // The player capsule may stand nearer a wall than this larger body can.
  // Approach the nearest reachable junction rather than steering into the wall.
  if(Parent[Next]<0)
  {
   float Best=MAX_flt;
   for(int32 I=1;I<Count-1;++I)if(Parent[I]>=0)
   {const float D=FVector::DistSquared2D(Nodes[I],Goal);if(D<Best){Best=D;Next=I;}}
  }
  if(Parent[Next]>=0){while(Parent[Next]>0)Next=Parent[Next];Steering=Nodes[Next];}
 }
 const FVector Delta=Steering-GetActorLocation();FHitResult MoveHit;const FVector Before=GetActorLocation();
 if(Delta.Size2D()>4){SetActorRotation(FRotator(0,Delta.Rotation().Yaw,0));SetActorLocation(Before+Delta.GetClampedToMaxSize((bHunting ? ChaseSpeed:PatrolSpeed)*Dt),true,&MoveHit);}
 auto* Door=Cast<AKMStoryEditableProp>(MoveHit.GetActor());
 // Sweep contact can alternate at a navigation junction. Keep pressing the
 // same nearby closed leaf instead of resetting its force timer every frame.
 if(!Door && PressedDoor.IsValid() && !PressedDoor->bDoorOpen)
 {
  FVector Closest;
  if(PressedDoor->Visual->GetClosestPointOnCollision(GetActorLocation(),Closest)>=0 &&
     FVector::Dist2D(Closest,GetActorLocation())<NavigationRadius+45.f)Door=PressedDoor.Get();
 }
 if(Door && !Door->bDoorOpen && ForceableDoors.Contains(Door))
 {
  if(PressedDoor.Get()!=Door)
  {
   PressedDoor=Door;DoorAge=0;M->SayStoryText(DoorLine,FString(),3);
   if(PressureSound)UGameplayStatics::PlaySoundAtLocation(this,PressureSound,Door->GetActorLocation(),.6f);
   UE_LOG(LogTemp,Display,TEXT("KM_PATROL_DOOR_PRESSURE door=%s"),*Door->GetActorNameOrLabel());
  }
  DoorAge+=Dt;
  if(DoorAge>=DoorForceSeconds)
  {
   Door->SetDoorState(true,true);if(!DoorForcedFact.IsNone())M->QuestFlow->AddFact(DoorForcedFact,1);
   UE_LOG(LogTemp,Display,TEXT("KM_PATROL_DOOR_FORCED door=%s seconds=%.2f"),*Door->GetActorNameOrLabel(),DoorAge);PressedDoor.Reset();DoorAge=0;
  }
 }
 else {PressedDoor.Reset();DoorAge=0;}
 Blocked=Delta.Size2D()>20 && FVector::Dist2D(Before,GetActorLocation())<Dt*8 ? Blocked+Dt:0;
 if(Blocked>1.5f && !Door){bHunting=false;Lost=5;RouteIndex=Route.IsEmpty() ? 0:(RouteIndex+1)%Route.Num();Blocked=0;}
 if(Seen && Grace<=0 && To.Size2D()<CatchDistance && Recovery)
 {
  P->Tool->Cancel();P->GetCharacterMovement()->StopMovementImmediately();P->SetActorLocation(Recovery->GetActorLocation(),false,nullptr,ETeleportType::TeleportPhysics);
  if(auto* PC=Cast<APlayerController>(P->GetController()))PC->SetControlRotation(Recovery->GetActorRotation());
  SetActorLocation(Home,false,nullptr,ETeleportType::TeleportPhysics);bHunting=false;Lost=5;Grace=3;RouteIndex=0;PressedDoor.Reset();DoorAge=0;
  if(!CaughtFact.IsNone())M->QuestFlow->AddFact(CaughtFact,1);
  M->ShowDeath(TEXT("death.caught"),TEXT("붙잡혔다."),TEXT("death.caught.respawn"),TEXT("가까운 곳에서 다시 시작합니다."));
  M->SayStoryText(CaughtLine,FString(),4+AKMStoryMode::DeathHoldSeconds);UE_LOG(LogTemp,Display,TEXT("KM_PATROL_CAUGHT recovery=%s"),*Recovery->GetActorLocation().ToString());
 }
}
