#include "KMQuestDaily.h"
#include "KMStorySave.h"
#include "KMStoryStageSettings.h"
#include "EngineUtils.h"
#include "Engine/World.h"

AKMQuestDoorSignal::AKMQuestDoorSignal() {PrimaryActorTick.bCanEverTick=true;}
void AKMQuestDoorSignal::Tick(float Dt)
{
 Super::Tick(Dt);if(bApplied || !Door)return;
 auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 if(M && M->QuestFlow->Requirements(Conditions))
 {Door->SetDoorState(bOpen);bApplied=true;UE_LOG(LogTemp,Display,TEXT("KM_AUTHORED_DOOR_SIGNAL actor=%s open=%d"),*Door->GetName(),bOpen);}
}
#include "KMStoryCharacter.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Engine/World.h"

static AKMStoryMode* DailyMode(const AActor* A) { return A->GetWorld()->GetAuthGameMode<AKMStoryMode>(); }
AKMQuestPortableItem::AKMQuestPortableItem() { Action=EKMEditableAction::Use;bOneShot=false; }
void AKMQuestPortableItem::BeginPlay()
{
 Super::BeginPlay();
 FloorRotation=GetActorRotation();
}
bool AKMQuestPortableItem::IsCarried() const
{ const auto* M=DailyMode(this);return M && !HeldFact.IsNone() && M->QuestFlow->GetFact(HeldFact)>0; }
bool AKMQuestPortableItem::PlaceAt(AActor* Anchor)
{
 auto* M=DailyMode(this);if(!M || !Anchor)return false;
 DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
 if(bShowInHands)SetActorRotation(FloorRotation);
 const FVector Center=Visual->Bounds.Origin,Extent=Visual->Bounds.BoxExtent;
 const FVector RootOffset=GetActorLocation()-Center+FVector(0,0,Extent.Z+1);
 SetActorLocation(Anchor->GetActorLocation()+RootOffset,false);
 M->QuestFlow->SetFact(HeldFact,0);SetActorHiddenInGame(false);
 UE_LOG(LogTemp,Display,TEXT("KM_PORTABLE_PLACED actor=%s pos=%s"),*GetActorNameOrLabel(),*GetActorLocation().ToString());return true;
}
bool AKMQuestPortableItem::Drop()
{
 auto* M=DailyMode(this);auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
 if(!M || !P || !IsCarried() || !P->CanControlStoryWorld() || M->ActiveConversation.IsValid())return false;
 const FVector Start=P->GetActorLocation()+P->GetActorForwardVector()*55;
 FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(PortableFloor),false,P);Q.AddIgnoredActor(this);
 if(!GetWorld()->LineTraceSingleByObjectType(Hit,Start,Start-FVector(0,0,240),FCollisionObjectQueryParams(ECC_WorldStatic),Q) || Hit.ImpactNormal.Z<.7f)return false;
 if(bShowInHands)
 {DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);SetActorRotation(FloorRotation);}
 const FVector Center=Visual->Bounds.Origin,Extent=Visual->Bounds.BoxExtent;
 SetActorLocation(Hit.ImpactPoint+GetActorLocation()-Center+FVector(0,0,Extent.Z+1),false);
 M->QuestFlow->SetFact(HeldFact,0);SetActorHiddenInGame(false);
 M->SayStoryText(DropTextKey,FString(),3);return true;
}
bool AKMQuestPortableItem::GiveToPlayer()
{
 auto* M=DailyMode(this);if(!M || IsCarried())return false;
 if(bShowInHands)
 {
  auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
  if(!P || !AttachToComponent(P->Camera,FAttachmentTransformRules::KeepWorldTransform))return false;
  SetActorRelativeLocation(FVector(53,19,-39));
  SetActorRelativeRotation(FRotator(8,-20,0));
 }
 M->QuestFlow->SetFact(HeldFact,1);return true;
}
bool AKMQuestPortableItem::UseIndependently(AKMStoryMode* M)
{
 if(!M || !QuestAllowsUse(M) || IsCarried() || bAttached || M->QuestFlow->GetFact(ReturnReadyFact)>0 ||
    M->QuestFlow->GetFact(DeliveredFact)>0 || M->QuestFlow->GetFact(ReturnedFact)>0)return false;
 if(bShowInHands)
 {
  auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
  if(!P || !AttachToComponent(P->Camera,FAttachmentTransformRules::KeepWorldTransform))return false;
  SetActorRelativeLocation(FVector(53,19,-39));
  SetActorRelativeRotation(FRotator(8,-20,0));
 }
 M->QuestFlow->SetFact(HeldFact,1);return true;
}
FString AKMQuestPortableItem::EditablePrompt() const
{
 auto* M=DailyMode(this);
 if(!M || !QuestAllowsUse(M) || IsCarried() || bAttached || M->QuestFlow->GetFact(ReturnReadyFact)>0 ||
    M->QuestFlow->GetFact(DeliveredFact)>0 || M->QuestFlow->GetFact(ReturnedFact)>0)return FString();
 return Super::EditablePrompt();
}
void AKMQuestPortableItem::Tick(float Dt)
{
 Super::Tick(Dt);auto* M=DailyMode(this);if(!M)return;
 if(!ReturnRequestFact.IsNone() && M->QuestFlow->GetFact(ReturnRequestFact)>0 &&
    M->QuestFlow->GetFact(ReturnReadyFact)==0 && ReturnAnchor && FVector::Dist2D(GetActorLocation(),ReturnAnchor->GetActorLocation())<ReturnDistance)
 { if(PlaceAt(ReturnAnchor))M->QuestFlow->SetFact(ReturnReadyFact,1); }
 if(!bAttached && !AttachWhenFact.IsNone() && M->QuestFlow->GetFact(AttachWhenFact)>0 && AttachParent && AttachAnchor)
 { if(PlaceAt(AttachAnchor)) {AttachToActor(AttachParent,FAttachmentTransformRules::KeepWorldTransform);bAttached=true;M->QuestFlow->SetFact(AttachedFact,1);} }
 const bool Carrying=IsCarried();
 const bool Visible=(AvailableFact.IsNone() || M->QuestFlow->GetFact(AvailableFact)>0) && (!Carrying || bShowInHands);
 SetActorHiddenInGame(!Visible);SetActorEnableCollision(Visible && !Carrying);
 if(Carrying && !bShowInHands) if(auto* P=UGameplayStatics::GetPlayerPawn(this,0))SetActorLocation(P->GetActorLocation(),false);
}
bool AKMQuestPortablePlace::UseIndependently(AKMStoryMode* M)
{
 if(!M || !Item || !Item->IsCarried() || !PlacementAnchor || !QuestAllowsUse(M))return false;
 auto* Session=GetGameInstance()->GetSubsystem<UKMStorySession>();
 bool bPay=false;
 int32 BalanceBefore=0;
 if(PlacementPayWon>0)
 {
  if(!Session || PlacedFact.IsNone())return false;
  bPay=!Session->PaidPlacementFacts.Contains(PlacedFact);
  if(bPay)
  {
   BalanceBefore=Session->Wallet;
   if(BalanceBefore<0)
   {
    // The first visit to the checkout normally initializes the wallet.
    TActorIterator<AKMQuestShop> Shop(GetWorld());
    if(!Shop)return false;
    BalanceBefore=Shop->StartingCash;
   }
   if(BalanceBefore<0 || BalanceBefore>MAX_int32-PlacementPayWon)return false;
  }
 }
 if(!Super::UseIndependently(M))return false;
 if(!bCompleted)return true;
 if(!Item->PlaceAt(PlacementAnchor))
 {
  bCompleted=false;
  ResetDialogue();
  return false;
 }
 if(bPay)
 {
  Session->PaidPlacementFacts.Add(PlacedFact);
  Session->Wallet=BalanceBefore+PlacementPayWon;
  const FString Amount=FText::AsNumber(PlacementPayWon).ToString();
  const FString Balance=FText::AsNumber(Session->Wallet).ToString();
  M->Say(M->StageSettings->Format(PlacementPayReceiptKey.ToString(),TEXT("작업비 {0}원 입금 · 잔액 {1}원"),{Amount,Balance}),4.f);
  UE_LOG(LogTemp,Display,TEXT("KM_PLACEMENT_PAY fact=%s amount=%d before=%d after=%d"),*PlacedFact.ToString(),PlacementPayWon,BalanceBefore,Session->Wallet);
 }
 M->QuestFlow->SetFact(PlacedFact,1);
 if(!PlacementCue.IsNone())M->PlayCue(*PlacementCue.ToString(),PlacementAnchor->GetActorLocation(),.62f);
 return true;
}
AKMQuestFactRelay::AKMQuestFactRelay() {PrimaryActorTick.bCanEverTick=true;}
void AKMQuestFactRelay::Tick(float Dt)
{
 Super::Tick(Dt);auto* M=DailyMode(this);
 if(!bPublished && M && !Fact.IsNone() && !Conditions.IsEmpty() && M->QuestFlow->Requirements(Conditions))
 { bPublished=true;M->QuestFlow->SetFact(Fact,Value); }
}
