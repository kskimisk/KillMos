#include "KMQuestScenes.h"
#include "KMStoryCharacter.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include "KMStorySave.h"

FString AKMQuestChoice::QuestionText(const AKMStoryMode* M) const {return M->GetStoryText(QuestionKey,TEXT("어떻게 할까?"));}
FString AKMQuestChoice::OptionText(const AKMStoryMode* M,int32 I) const {return Replies.IsValidIndex(I) ? M->GetStoryText(Replies[I].LabelKey,FString()):FString();}
AKMQuestShop::AKMQuestShop(){bOneShot=false;bLockPlayerMovement=true;bHideInteractionMarker=true;}
bool AKMQuestShop::UseIndependently(AKMStoryMode* M)
{
 if(!M || Offers.Num()<1 || Offers.Num()>2)return false;
 if(WaitingForChoice())
 {
  auto* S=GetGameInstance()->GetSubsystem<UKMStorySession>();if(S->Wallet<0)S->Wallet=StartingCash;
  bInsufficient=false;
  Replies.Reset();for(const auto& O:Offers){FKMQuestReply R;R.LabelKey=O.NameKey;R.ReplyKeys=O.ReceiptKeys;R.Fact=O.PurchaseFact;Replies.Add(R);}
  FKMQuestReply Cancel;Cancel.LabelKey=CancelKey;Cancel.ReplyKeys={CancelReplyKey};Replies.Add(Cancel);
 }
 return Super::UseIndependently(M);
}
FString AKMQuestShop::BalanceText(const AKMStoryMode* Mode) const
{
 const auto* Session=GetGameInstance()->GetSubsystem<UKMStorySession>();
 const int32 Balance=Session && Session->Wallet>=0 ? Session->Wallet:StartingCash;
 return FString::Format(*Mode->GetStoryText(BalanceFormatKey,TEXT("잔고 {0}원")),
     {FText::AsNumber(Balance).ToString()});
}
FString AKMQuestShop::QuestionText(const AKMStoryMode* M) const
{return bInsufficient ? M->GetStoryText(InsufficientKey,TEXT("잔액 부족"))+TEXT(" · ")+BalanceText(M):BalanceText(M);}
FString AKMQuestShop::OptionText(const AKMStoryMode* M,int32 I) const
{return Offers.IsValidIndex(I) ? FString::Printf(TEXT("%s · %d원"),*M->GetStoryText(Offers[I].NameKey,FString()),Offers[I].Price):M->GetStoryText(CancelKey,TEXT("구매하지 않는다"));}
TOptional<int32> AKMQuestShop::RecordPurchase(FName ItemId,int32 Price,bool bCoverShortfall)
{
 auto* Session=GetGameInstance()->GetSubsystem<UKMStorySession>();
 if(!Session || ItemId.IsNone() || Price<1 || Session->ShopReceipts.FindRef(ItemId)>=999)return {};
 const int32 Balance=Session->Wallet>=0 ? Session->Wallet:StartingCash;
 if(Balance<Price && !bCoverShortfall)return {};
 const int32 Paid=FMath::Min(Balance,Price);
 Session->Wallet=Balance-Paid;
 ++Session->ShopReceipts.FindOrAdd(ItemId);
 return Paid;
}
bool AKMQuestShop::Select(AKMStoryMode* M,int32 I)
{
 if(!M || M->ActiveConversation.Get()!=this || !WaitingForChoice() || I<0 || I>Offers.Num())return false;
 auto* S=GetGameInstance()->GetSubsystem<UKMStorySession>();bInsufficient=false;
 if(Offers.IsValidIndex(I))
 {
  const auto& O=Offers[I];if(O.Price<1 || O.ItemId.IsNone())return false;
  if(S->Wallet<O.Price){bInsufficient=true;UE_LOG(LogTemp,Display,TEXT("KM_SHOP_INSUFFICIENT balance=%d"),S->Wallet);return false;}
  const int32 Cash=S->Wallet;
  if(!RecordPurchase(O.ItemId,O.Price).IsSet())return false;
  if(!Super::Select(M,I)){S->Wallet=Cash;--S->ShopReceipts.FindOrAdd(O.ItemId);return false;}
  UE_LOG(LogTemp,Display,TEXT("KM_SHOP_PURCHASE item=%s price=%d balance=%d"),*O.ItemId.ToString(),O.Price,S->Wallet);return true;
 }
 return Super::Select(M,I);
}

bool AKMQuestChoice::UseIndependently(AKMStoryMode* Mode)
{
 if(!Mode || !QuestAllowsUse(Mode) || (bCompleted && bOneShot) || Replies.IsEmpty() ||
    (bHideWhenInteractionFactFails && !InteractionFactSatisfied(Mode))) return false;
 if(WaitingForChoice())
 {
  Mode->ActiveConversation=this;
  Mode->Say(FString(),.01f);
  return true;
 }
 if(!Super::UseIndependently(Mode)) return false;
 if(bCompleted)
 {
  const FKMQuestReply& Reply=Replies[Selected];
  UE_LOG(LogTemp,Display,TEXT("KM_QUEST_REPLY quest=%s option=%d fact=%s value=%d lines=%d"),
      *RequiredQuest.ToString(),Selected+1,*Reply.Fact.ToString(),Reply.Value,Reply.ReplyKeys.Num());
  if(!Reply.Fact.IsNone()) Mode->QuestFlow->SetFact(Reply.Fact,Reply.Value);
  Selected=INDEX_NONE;
  if(!bOneShot) ResetDialogue();
 }
 return true;
}

bool AKMQuestChoice::Select(AKMStoryMode* Mode,int32 Index)
{
 if(!Mode || Mode->ActiveConversation.Get()!=this || !WaitingForChoice() ||
    !QuestAllowsUse(Mode) || !Replies.IsValidIndex(Index)) return false;
 bCompleted=false;
 Selected=Index;
 if(!SelectedFact.IsNone()) Mode->QuestFlow->SetFact(SelectedFact,Index+1);
 LineKeys=Replies[Index].ReplyKeys;
 ResetDialogue();
 return UseIndependently(Mode);
}

bool AKMQuestPhysicalAction::UseIndependently(AKMStoryMode* Mode)
{
 if(!Mode || bRequiresStrike || !QuestAllowsUse(Mode) || (bCompleted && bOneShot)) return false;
 if(Mode->ActiveConversation.Get()==this)
 {
  const bool Used=Super::UseIndependently(Mode);
  if(bCompleted)Held=0;
  return Used;
 }
 if(HoldSeconds<=0)
 {
  if(!ActionCue.IsNone() && !Mode->ActiveConversation.IsValid())
   Mode->PlayCue(*ActionCue.ToString(),GetActorLocation());
  return Super::UseIndependently(Mode);
 }
 bHolding=true;
 return true;
}

void AKMQuestPhysicalAction::EndHold(AKMStoryMode* Mode)
{
 if(!bHolding) return;
 bHolding=false;
 if(bRetainHoldProgressOnInterrupt && !bCompleted && Held>0 && Mode->ActiveConversation.Get()!=this) UE_LOG(LogTemp,Display,TEXT("KM_WORK_INTERRUPTED quest=%s retained=%.2f"),*RequiredQuest.ToString(),Held);
 if(!bRetainHoldProgressOnInterrupt || bCompleted) Held=0;
 if(!HoldingFact.IsNone()) Mode->QuestFlow->SetFact(HoldingFact,0);
}

void AKMQuestPhysicalAction::Tick(float Dt)
{
 Super::Tick(Dt);
 if(!bHolding) return;
 auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 auto* Player=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
 auto* PC=UGameplayStatics::GetPlayerController(this,0);
 if(!Mode) return;
 if(!Player || !PC || !PC->IsInputKeyDown(EKeys::F) || !QuestAllowsUse(Mode) || !Player->CanReach(this,210,.80f))
 {
  EndHold(Mode);
  return;
 }
 if(!HoldingFact.IsNone()) Mode->QuestFlow->SetFact(HoldingFact,1);
 Held+=Dt;
 if(Held<HoldSeconds) return;
 if(Super::UseIndependently(Mode))
 {
  UE_LOG(LogTemp,Display,TEXT("KM_QUEST_HOLD quest=%s seconds=%.2f"),*RequiredQuest.ToString(),Held);
  EndHold(Mode);
 }
}

FString AKMQuestPhysicalAction::EditablePrompt() const
{
 const FString Base=Super::EditablePrompt();
 return HoldSeconds>0 && Held>0 && !bCompleted ? Base+FString::Printf(TEXT(" · %d%%"),FMath::RoundToInt(100.f*FMath::Clamp(Held/HoldSeconds,0.f,1.f))):Base;
}

bool AKMQuestPhysicalAction::Strike(AKMStoryMode* Mode)
{
 if(!bRequiresStrike || !Super::UseIndependently(Mode)) return false;
 if(!ActionCue.IsNone()) Mode->PlayCue(*ActionCue.ToString(),GetActorLocation());
 UE_LOG(LogTemp,Display,TEXT("KM_QUEST_STRIKE quest=%s"),*RequiredQuest.ToString());
 return true;
}

AKMQuestMotion::AKMQuestMotion()
{
 PrimaryActorTick.bCanEverTick=true;
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Motion"));
}

void AKMQuestMotion::BeginPlay()
{
 Super::BeginPlay();
 if(Target) Origin=Target->GetActorLocation();
}

void AKMQuestMotion::Tick(float Dt)
{
 Super::Tick(Dt);
 auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 if(!Mode || !Mode->QuestFlow || !IsValid(Target)) return;
 int32 Next=INDEX_NONE;
 for(int32 I=0;I<Poses.Num();++I)
  if(Mode->QuestFlow->Requirements(Poses[I].Conditions)) Next=I;
 if(Next==INDEX_NONE) return;
 const FKMQuestPose& Pose=Poses[Next];
 if(Active!=Next)
 {
  Start=Target->GetActorLocation();
  Elapsed=0;
  bArrived=false;
  if(Active==INDEX_NONE) Elapsed=Pose.Seconds;
  Active=Next;
  if(Pose.bVisible) Target->SetActorHiddenInGame(false);
  Target->SetActorEnableCollision(Pose.bCollision);
 }
 if(bArrived) return;
 Elapsed+=Dt;
 const float Alpha=Pose.Seconds>0 ? FMath::Min(1.f,Elapsed/Pose.Seconds):1.f;
 Target->SetActorLocation(FMath::Lerp(Start,Origin+Pose.Offset,Alpha));
 if(Alpha<1) return;
 bArrived=true;
 Target->SetActorHiddenInGame(!Pose.bVisible);
 if(!Pose.ReachedFact.IsNone())
 {
  Mode->QuestFlow->SetFact(Pose.ReachedFact,1);
  UE_LOG(LogTemp,Display,TEXT("KM_QUEST_MOTION fact=%s"),*Pose.ReachedFact.ToString());
 }
 if(!Pose.Caption.IsNone()) Mode->SayStoryText(Pose.Caption,FString(),4);
 if(!Pose.Cue.IsNone()) Mode->PlayCue(*Pose.Cue.ToString(),Target->GetActorLocation());
}

void AKMQuestEnding::Tick(float Dt)
{
 Super::Tick(Dt);
 auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 if(Mode && Mode->AuthoredEndingId.IsNone() && !Mode->ActiveConversation.IsValid() && QuestAllowsUse(Mode))
  UseIndependently(Mode);
}

bool AKMQuestEnding::UseIndependently(AKMStoryMode* Mode)
{
 if(!Mode || EndingId.IsNone() || (!Mode->AuthoredEndingId.IsNone() && Mode->AuthoredEndingId!=EndingId)) return false;
 if(!Super::UseIndependently(Mode)) return false;
 if(Mode->AuthoredEndingId.IsNone())
 {
  Mode->AuthoredEndingId=EndingId;
  Mode->AuthoredEndingTitleKey=TitleKey;
  if(auto* PC=UGameplayStatics::GetPlayerController(this,0); PC && FinalView && bShowFinalViewDuringDialogue)
   PC->SetViewTargetWithBlend(FinalView,.25f);
  UE_LOG(LogTemp,Display,TEXT("KM_AUTHORED_ENDING %s"),*EndingId.ToString());
 }
 if(bCompleted)
 {
  Mode->bAuthoredEndingComplete=true;
  if(auto* PC=UGameplayStatics::GetPlayerController(this,0); PC && FinalView && !bShowFinalViewDuringDialogue) PC->SetViewTargetWithBlend(FinalView,.25f);
  if(!FinalCue.IsNone()) Mode->PlayCue(*FinalCue.ToString(),FinalView ? FinalView->GetActorLocation():GetActorLocation(),.7f,true);
  UE_LOG(LogTemp,Display,TEXT("KM_AUTHORED_ENDING_COMPLETE %s"),*EndingId.ToString());
 }
 return true;
}
