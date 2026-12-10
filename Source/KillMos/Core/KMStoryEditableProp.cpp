#include "KMStoryEditableProp.h"
#include "KMStoryMode.h"
#include "KMQuestFlow.h"
#include "Kismet/GameplayStatics.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"

AKMStoryEditableProp::AKMStoryEditableProp()
{ InteractionText=FText::FromString(TEXT("F · 상호작용")); }
void AKMStoryEditableProp::OnConstruction(const FTransform& Transform)
{ Super::OnConstruction(Transform); RefreshAppearance(); }
void AKMStoryEditableProp::BeginPlay()
{
 Super::BeginPlay(); RefreshAppearance();
 if(Action==EKMEditableAction::Door && bInitiallyOpen) SetDoorState(true,true);
 if(auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>(); IsIndependent() && M) M->Props.AddUnique(this);
 else { SetActorHiddenInGame(true); SetActorEnableCollision(false); }
}
void AKMStoryEditableProp::RefreshAppearance()
{
 EKMStoryProp K=EKMStoryProp::Utility;
 if(PlacementRole>=EKMPlacementRole::R01 && PlacementRole<=EKMPlacementRole::H03) K=EKMStoryProp::Breach;
 else if(PlacementRole==EKMPlacementRole::Tape) K=EKMStoryProp::Tape;
 else if(PlacementRole==EKMPlacementRole::Spray) K=EKMStoryProp::Spray;
 else if(PlacementRole==EKMPlacementRole::BedroomDoor || PlacementRole==EKMPlacementRole::EntranceDoor || PlacementRole==EKMPlacementRole::OutsideDoor) K=EKMStoryProp::Door;
 else if(IsIndependent()) K=Action==EKMEditableAction::Repair ? EKMStoryProp::Breach:Action==EKMEditableAction::Door ? EKMStoryProp::Door:Action==EKMEditableAction::TapePickup ? EKMStoryProp::Tape:Action==EKMEditableAction::SprayPickup ? EKMStoryProp::Spray:EKMStoryProp::Utility;
 HandleInside->SetVisibility(false); HandleOutside->SetVisibility(false); DoorDetail->SetVisibility(false);
 for(UStaticMeshComponent* D:SurfaceDetails) D->SetVisibility(false);
 Patch->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
 Visual->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"))); Visual->SetRelativeLocation(FVector::ZeroVector); Visual->SetRelativeRotation(FRotator::ZeroRotator); Visual->SetRelativeScale3D({.28,.06,.28}); Visual->SetVisibility(true);
 Visual->SetCollisionEnabled(ECollisionEnabled::QueryOnly); Visual->SetCollisionResponseToAllChannels(ECR_Ignore); Visual->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
 Configure(K);
 if(K==EKMStoryProp::Breach) SetBreachProfile(PlacementRole>=EKMPlacementRole::R01 && PlacementRole<=EKMPlacementRole::H03 ? int32(PlacementRole)-int32(EKMPlacementRole::R01):1);
 else Patch->SetVisibility(false);
 if(K==EKMStoryProp::Door) UpdateDoorVisual();
 if(InteractionMesh)
 {
  Visual->SetStaticMesh(InteractionMesh); Visual->EmptyOverrideMaterials(); if(InteractionMaterial)Visual->SetMaterial(0,InteractionMaterial); Visual->SetRelativeScale3D(FVector::OneVector); Visual->SetVisibility(true);
  Backing->SetVisibility(false); DoorDetail->SetVisibility(false);
  for(UStaticMeshComponent* D:SurfaceDetails) D->SetVisibility(false); for(UStaticMeshComponent* F:Frays) F->SetVisibility(false);
 }
 if(SealedMesh) { Patch->SetStaticMesh(SealedMesh); Patch->EmptyOverrideMaterials(); Patch->SetRelativeScale3D(FVector::OneVector); }
 if(bCompleted && K==EKMStoryProp::Breach) ShowSeal();
}
bool AKMStoryEditableProp::CanRepairIndependently(const AKMStoryMode* M) const
{ return IsIndependent() && Action==EKMEditableAction::Repair && !bCompleted && (!bRequiresTape || (M && M->bHasTape)) && !IsHidden() && QuestAllowsUse(M); }
bool AKMStoryEditableProp::QuestAllowsUse(const AKMStoryMode* M) const
 { if(!AccessConditions.IsEmpty() && (!M || !M->QuestFlow || !M->QuestFlow->Requirements(AccessConditions)))return false; if(RequiredQuest.IsNone()) return true; if(!M || !M->UsesQuestDefinition()) return false; M->QuestFlow->Refresh(); return M->QuestFlow->IsQuestActive(RequiredQuest) || (bAllowAfterQuestCompleted && M->QuestFlow->IsQuestComplete(RequiredQuest)); }
void AKMStoryEditableProp::PublishQuestFact(AKMStoryMode* M,bool FirstCompletion)
{
 if(!M || !M->UsesQuestDefinition() || CompletionFact.IsNone() || (bPublishFactOnce && !FirstCompletion)) return;
 if(bAddCompletionFact) M->QuestFlow->AddFact(CompletionFact,CompletionFactValue); else M->QuestFlow->SetFact(CompletionFact,CompletionFactValue);
 if(!CompletionCue.IsNone())M->PlayCue(*CompletionCue.ToString(),GetActorLocation(),.68f);
}
bool AKMStoryEditableProp::CompleteRepair()
{
 auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 if(!IsIndependent() || Action!=EKMEditableAction::Repair || bCompleted || !QuestAllowsUse(Mode)) return false;
 bCompleted=true; ShowSeal();
 if(LinkedDoor && LinkedDoor->Action==EKMEditableAction::Door) LinkedDoor->SetDoorState(true);
 if(!CompletedText.IsEmpty() || !CompletedTextKey.IsNone()) if(auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>()) M->SayStoryText(CompletedTextKey,CompletedText.ToString());
 PublishQuestFact(Mode,true); OnCompleted.Broadcast(this); return true;
}
bool AKMStoryEditableProp::UseIndependently(AKMStoryMode* M)
{
 if(!IsIndependent() || !M || Action==EKMEditableAction::Repair || (bCompleted && bOneShot && Action!=EKMEditableAction::Door)) return false;
 if(!QuestAllowsUse(M))
 {
  if(OnBlocked.IsBound()) OnBlocked.Broadcast();
  else if(bSpeakLockedText && !LockedTextKey.IsNone()) M->SayStoryText(LockedTextKey,FString(),2.5f);
  return false;
 }
 const bool FirstCompletion=!bCompleted;
 if(Action==EKMEditableAction::Door)
 {
  if(!bDoorOpen && bOpenAwayFromPlayer)
   if(auto* Player=UGameplayStatics::GetPlayerPawn(this,0))
    DoorOpenAngle=(GetActorTransform().InverseTransformPosition(Player->GetActorLocation()).X>=0 ? -1.f:1.f)*FMath::Abs(DoorOpenAngle);
  SetDoorOpen(!bDoorOpen);
 }
 else if(Action==EKMEditableAction::TapePickup) { M->bHasTape=true; SetActorHiddenInGame(true); SetActorEnableCollision(false); }
 else if(Action==EKMEditableAction::SprayPickup) { M->bHasSpray=true; SetActorHiddenInGame(true); SetActorEnableCollision(false); }
 if(Action==EKMEditableAction::Use && LinkedDoor && LinkedDoor->Action==EKMEditableAction::Door) LinkedDoor->SetDoorState(bOpenLinkedDoorInsteadOfToggle || !LinkedDoor->bDoorOpen);
 if(!CompletedText.IsEmpty() || !CompletedTextKey.IsNone()) M->SayStoryText(CompletedTextKey,CompletedText.ToString());
 bCompleted=true; PublishQuestFact(M,FirstCompletion); OnCompleted.Broadcast(this); return true;
}
FString AKMStoryEditableProp::EditablePrompt() const
{
 const auto* Mode=GetWorld() ? GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr;
 if(!QuestAllowsUse(Mode)) return bSpeakLockedText ? TEXT("F · 문 확인") :
  (Mode ? Mode->GetStoryText(LockedTextKey,TEXT("아직 확인할 차례가 아니다.")):FString());
 if(Mode && !InteractionTextKey.IsNone() && (!bCompleted || !bOneShot || Action==EKMEditableAction::Door))
  return Mode->GetStoryText(InteractionTextKey,InteractionText.ToString());
 if(Action==EKMEditableAction::Repair)
 {
  const auto* M=GetWorld() ? GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr;
  return bCompleted ? TEXT("테이프로 막은 곳"):bRequiresTape && M && !M->bHasTape ? TEXT("테이프가 필요하다"):TEXT("F 유지 · 테이프 붙이기");
 }
 if(Action==EKMEditableAction::Door) return bDoorOpen ? TEXT("F · 문 닫기"):TEXT("F · 문 열기");
 return bCompleted && bOneShot ? TEXT("확인한 곳"):InteractionText.ToString();
}
void AKMStoryEditableProp::RestoreInteractionState(bool Completed)
{
 bCompleted=Completed; SetActorHiddenInGame(Completed && (Action==EKMEditableAction::TapePickup || Action==EKMEditableAction::SprayPickup));
 SetActorEnableCollision(!IsHidden());
 if(Action==EKMEditableAction::Repair) { if(Completed) ShowSeal(); else ShowUnsealed(); }
 if(Action==EKMEditableAction::Door) SetDoorOpen(Completed,true);
}
