#include "KMCommuteAuthoring.h"
#include "KMEvasionAuthoring.h"
#include "KMSiteAuthoring.h"
#include "KMQuestFlow.h"
#include "KMStoryCharacter.h"
#include "KMPhoneDocuments.h"
#include "KMStoryStageSettings.h"
#include "Camera/CameraComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerStart.h"
#include "Kismet/GameplayStatics.h"
#include "Components/AudioComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Tests/KMGameplayReview.h"
#include "KMSharedLayout.h"
#include "KMStorySettings.h"
#include "Sound/SoundBase.h"
#include "KMStorySave.h"

AKMQuestConversation::AKMQuestConversation() { Action=EKMEditableAction::Use; }
TArray<FString> AKMQuestConversation::PaginateDialogue(const FString& Text,int32 CharacterLimit)
{
 TArray<FString> Result;
 const int32 Limit=FMath::Clamp(CharacterLimit,12,80);
 FString Sentence;
 auto Flush=[&]()
 {
  Sentence.TrimStartAndEndInline();
  while(Sentence.Len()>Limit)
  {
   int32 Cut=Limit;
   for(int32 I=Limit;I>Limit/2;--I) if(FChar::IsWhitespace(Sentence[I])) {Cut=I;break;}
   Result.Add(Sentence.Left(Cut).TrimEnd()); Sentence=Sentence.Mid(Cut).TrimStart();
  }
  if(!Sentence.IsEmpty()) Result.Add(Sentence);
  Sentence.Empty();
 };
 for(int32 I=0;I<Text.Len();++I)
 {
  const TCHAR C=Text[I];
  if(C==TEXT('\r')) continue;
  if(C==TEXT('\n')) {Flush();continue;}
  Sentence+=C;
  const bool End=C==TEXT('.') || C==TEXT('!') || C==TEXT('?') || C==TCHAR(0x3002);
  // A decimal point inside 1.5 cm is not a sentence boundary.
  if(End && (I+1==Text.Len() || FChar::IsWhitespace(Text[I+1]))) Flush();
 }
 Flush();return Result;
}
void AKMQuestConversation::EndPlay(const EEndPlayReason::Type Reason)
{
 if(LineAudio) LineAudio->Stop();
 if(auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>(); M && M->ActiveConversation.Get()==this) M->ActiveConversation.Reset();
 Super::EndPlay(Reason);
}
void AKMQuestConversation::ResetDialogue()
{
 CurrentSpeaker.Empty();
 PendingPages.Empty();
 NextLine=NextPage=0;
 AdvanceAt=0;
}
bool AKMQuestConversation::InteractionFactSatisfied(const AKMStoryMode* M) const
{
 if(RequiredInteractionFact.IsNone()) return true;
 if(!M || !M->QuestFlow) return false;
 FKMQuestRequirement Requirement;
 Requirement.Fact=RequiredInteractionFact;Requirement.Compare=InteractionFactCompare;Requirement.Value=InteractionFactValue;
 return M->QuestFlow->Requirements({Requirement});
}
bool AKMQuestConversation::UseIndependently(AKMStoryMode* M)
{
 if(!M || !QuestAllowsUse(M) || (bOneShot && bCompleted) || GetWorld()->GetTimeSeconds()<AdvanceAt) return false;
 if(bHideWhenInteractionFactFails && !InteractionFactSatisfied(M)) return false;
 if(!InteractionFactSatisfied(M) ||
    (RequiredNearbyActor && FVector::Dist(GetActorLocation(),RequiredNearbyActor->GetActorLocation())>RequiredActorDistance))
 {M->SayStoryText(LockedTextKey,TEXT("함께 확인할 사람이 도착할 때까지 기다리자."),3);return false;}
 if(bRuleBook || !PhoneSubjectId.IsNone())
  if(auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0)))
   return bRuleBook ? P->PhoneDocuments->OpenRuleBook(this) : P->PhoneDocuments->OpenSubject(this);
 AdvanceAt=GetWorld()->GetTimeSeconds()+MinimumAdvanceSeconds;
 while(NextPage>=PendingPages.Num() && NextLine<LineKeys.Num())
 {
  const int32 VoiceIndex=NextLine;
  FString Body=M->GetStoryText(LineKeys[NextLine++],FString());
  if(LineSounds.IsValidIndex(VoiceIndex) && LineSounds[VoiceIndex])
  {
   if(LineAudio) {LineAudio->Stop();LineAudio->DestroyComponent();}
   LineAudio=NewObject<UAudioComponent>(this);LineAudio->bAutoActivate=false;LineAudio->bAutoDestroy=false;
   LineAudio->bAllowSpatialization=VoiceSource!=nullptr;
   if(VoiceSource)
   {
    LineAudio->bOverrideAttenuation=true;LineAudio->bAllowSpatialization=true;
    LineAudio->AttenuationOverrides.bAttenuate=true;LineAudio->AttenuationOverrides.bSpatialize=true;
    LineAudio->AttenuationOverrides.AttenuationShapeExtents=FVector(150);LineAudio->AttenuationOverrides.FalloffDistance=1800;
   }
   LineAudio->RegisterComponent();LineAudio->SetWorldLocation(VoiceSource ? VoiceSource->GetActorLocation():GetActorLocation());
   LineAudio->SetSound(LineSounds[VoiceIndex]);
   if(auto* Settings=UKMStorySettingsSubsystem::Get(this)) Settings->AttachAudio(LineAudio);
   LineAudio->SetVolumeMultiplier(VoiceVolume);LineAudio->Play();
   if(bWaitForLineSound)AdvanceAt=GetWorld()->GetTimeSeconds()+FMath::Clamp(LineSounds[VoiceIndex]->GetDuration(),.1f,20.f);
   UE_LOG(LogTemp,Display,TEXT("KM_DIALOGUE_VOICE quest=%s line=%d spatial=%d source=%s"),*RequiredQuest.ToString(),VoiceIndex,VoiceSource!=nullptr,*GetNameSafe(LineSounds[VoiceIndex]));
  }
  CurrentSpeaker.Empty();int32 Colon=INDEX_NONE;
  if(Body.FindChar(TEXT(':'),Colon) && Colon>0 && Colon<24)
  { CurrentSpeaker=Body.Left(Colon).TrimStartAndEnd();Body=Body.Mid(Colon+1).TrimStart(); }
  if(bKeepShortLineOnOnePage && !Body.IsEmpty() && Body.Len()<=MaxPageCharacters)
   PendingPages={Body.TrimStartAndEnd()};
  else
   PendingPages=PaginateDialogue(Body,MaxPageCharacters);
  NextPage=0;
 }
 if(PendingPages.IsValidIndex(NextPage))
 {
  M->ActiveConversation=this;
  M->Subtitle=PendingPages[NextPage++];M->SubtitleUntil=GetWorld()->GetTimeSeconds()+DialogueHoldSeconds;
  UE_LOG(LogTemp,Verbose,TEXT("KM_DIALOGUE_PAGE chars=%d quest=%s"),M->Subtitle.Len(),*RequiredQuest.ToString());
  return true;
 }
 // The final page is acknowledged separately, before publishing any completion fact.
 if(LineAudio) {LineAudio->Stop();LineAudio->DestroyComponent();LineAudio=nullptr;}
 M->ActiveConversation.Reset();
 M->Say(FString(),.01f);
 const bool Result=Super::UseIndependently(M);
 if(Result && StopSoundAfterCompletion)
  if(auto* Sound=StopSoundAfterCompletion->FindComponentByClass<UAudioComponent>()) Sound->FadeOut(.25f,0);
 return Result;
}
FString AKMQuestConversation::EditablePrompt() const
{
 auto* M=GetWorld() ? GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr;
 if(bRuleBook && !QuestAllowsUse(M)) return FString();
 if(bHideWhenInteractionFactFails && !InteractionFactSatisfied(M)) return FString();
 if(M && (!InteractionFactSatisfied(M) ||
   (RequiredNearbyActor && FVector::Dist(GetActorLocation(),RequiredNearbyActor->GetActorLocation())>RequiredActorDistance)))
  return M->GetStoryText(LockedTextKey,TEXT("함께 확인할 사람이 도착할 때까지 기다리자."));
 if(!PhoneSubjectId.IsNone() && QuestAllowsUse(M))return TEXT("F · 휴대폰으로 문서 기록");
 return Super::EditablePrompt();
}
void AKMQuestConversation::Tick(float Dt)
{
 Super::Tick(Dt);
 if(bAutoStartOnApproach && !bAutoStarted && !bCompleted && !IsHidden())
 {
  auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>();
  auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
  if(M && P && M->QuestFlow && QuestAllowsUse(M) && InteractionFactSatisfied(M) &&
     !M->ActiveConversation.IsValid() && P->CanControlStoryWorld() && !P->IsPhoneVisible() &&
     FVector::Dist2D(P->GetActorLocation(),GetActorLocation())<=AutoStartRadius &&
     FMath::Abs(P->GetActorLocation().Z-GetActorLocation().Z)<130.f)
  {
   FHitResult Hit;FCollisionQueryParams Q(SCENE_QUERY_STAT(ConversationApproach),false,P);Q.AddIgnoredActor(this);
   const bool Blocked=GetWorld()->LineTraceSingleByChannel(Hit,P->Camera->GetComponentLocation(),GetActorLocation(),ECC_Visibility,Q);
   if(!Blocked || (RequiredNearbyActor && Hit.GetActor()==RequiredNearbyActor))
    if(UseIndependently(M))
    {bAutoStarted=true;UE_LOG(LogTemp,Display,TEXT("KM_CONVERSATION_APPROACH quest=%s"),*RequiredQuest.ToString());}
  }
 }
 if(auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>(); M && M->ActiveConversation.Get()==this && !QuestAllowsUse(M))
 { M->ActiveConversation.Reset(); M->Say(FString(),.01f);PendingPages.Empty();NextLine=NextPage=0; }
 if(auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>(); M && M->ActiveConversation.Get()==this)
  M->SubtitleUntil=GetWorld()->GetTimeSeconds()+DialogueHoldSeconds;
 if(bHideInteractionMarker) { Visual->SetVisibility(false); Backing->SetVisibility(false); Patch->SetVisibility(false); }
 if(HideAfterCompletion) { HideAfterCompletion->SetActorHiddenInGame(bCompleted); HideAfterCompletion->SetActorEnableCollision(!bCompleted); }
 if(ShowAfterCompletion) { ShowAfterCompletion->SetActorHiddenInGame(!bCompleted); ShowAfterCompletion->SetActorEnableCollision(bCompleted); }
 for(AActor* A:HideActorsAfterCompletion) if(A) { A->SetActorHiddenInGame(bCompleted);A->SetActorEnableCollision(!bCompleted); }
 for(AActor* A:ShowActorsAfterCompletion) if(A) { A->SetActorHiddenInGame(!bCompleted);A->SetActorEnableCollision(bCompleted); }
 // Multiple conversations can share a desk/door; inactive points must not steal focus.
 if(!RequiredQuest.IsNone() || (bHideWhenInteractionFactFails && !RequiredInteractionFact.IsNone()))
 {
  const auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>();
  const bool Visible=QuestAllowsUse(M) && !(bOneShot && bCompleted) &&
   (!bHideWhenInteractionFactFails || InteractionFactSatisfied(M));
  SetActorHiddenInGame(!Visible); SetActorEnableCollision(Visible);
 }
 if(bHideWhenCompleted && bCompleted) { SetActorHiddenInGame(true); SetActorEnableCollision(false); }
}
AKMQuestFieldLog::AKMQuestFieldLog()
{
 bOneShot=false;
 bAllowAfterQuestCompleted=true;
 bHideInteractionMarker=true;
}

FString AKMQuestFieldLog::EditablePrompt() const
{
 const AKMStoryMode* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 if(Mode && Mode->QuestFlow->GetFact(CompletionFact)>0)
  return Mode->GetStoryText(RereadPromptKey,InteractionText.ToString());
 return Super::EditablePrompt();
}

bool AKMQuestFieldLog::UseIndependently(AKMStoryMode* Mode)
{
 if(!Mode || !QuestAllowsUse(Mode)) return false;
 if(Mode->ActiveConversation.Get()!=this)
 {
  const int32 WitnessIndex=Mode->QuestFlow->GetFact(WitnessFact)-1;
  if(!WitnessLineKeys.IsValidIndex(WitnessIndex)) return false;
  ResetDialogue();
  LineKeys={ObservationLineKey,WitnessLineKeys[WitnessIndex]};
 }
 return Super::UseIndependently(Mode);
}

AKMQuestCarryPresentation::AKMQuestCarryPresentation()
{
 PrimaryActorTick.bCanEverTick=true;RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("CarryRoot"));
 SetActorEnableCollision(false);
}
bool AKMQuestCarryPresentation::IsCarrying() const
{
 const auto* M=GetWorld() ? GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr;
 return M && M->QuestFlow && !DeliveryFact.IsNone() && M->QuestFlow->GetFact(DeliveryFact)<=0 &&
  (bStartsCarrying || (!PickupFact.IsNone() && M->QuestFlow->GetFact(PickupFact)>0));
}
FString AKMQuestCarryPresentation::CarryLabel() const
{
 const auto* M=GetWorld() ? GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr;
 return M ? M->GetStoryText(LabelKey,TEXT("물건 운반 중")):FString();
}
void AKMQuestCarryPresentation::BeginPlay()
{
 Super::BeginPlay();FBox Box(ForceInit);TArray<UStaticMeshComponent*> Sources;
 for(AActor* A:SourceActors) if(IsValid(A))
 {
  A=AKMSharedLayoutRoot::PresentationSource(A);
  TArray<UStaticMeshComponent*> Parts;A->GetComponents(Parts);
  for(auto* C:Parts) if(C && C->GetStaticMesh() && C->IsVisible() && !C->bHiddenInGame) {Sources.Add(C);Box+=C->Bounds.GetBox();}
 }
 if(Box.IsValid)
 {
  const FVector Origin=Box.GetCenter();const float Scale=MaximumDimensionCm/FMath::Max(1.f,Box.GetSize().GetMax());
  for(auto* C:Sources)
  {
   auto* Copy=NewObject<UStaticMeshComponent>(this);Copy->SetupAttachment(RootComponent);
   Copy->SetStaticMesh(C->GetStaticMesh());Copy->SetCollisionEnabled(ECollisionEnabled::NoCollision);Copy->SetCastShadow(false);
   for(int32 I=0;I<C->GetNumMaterials();++I) Copy->SetMaterial(I,C->GetMaterial(I));
   Copy->SetRelativeTransform(FTransform(C->GetComponentQuat(),(C->GetComponentLocation()-Origin)*Scale,C->GetComponentScale()*Scale));
   Copy->RegisterComponent();Copies.Add(Copy);
  }
 }
 if(SetDownAnchor)
 {
  for(auto* Part:GetComponents())
  {
   if(!Part->ComponentHasTag(TEXT("CarryFloorCarton")))continue;
   SetDownCarton=Cast<UStaticMeshComponent>(Part);
   if(SetDownCarton)break;
  }
 }
 SetActorHiddenInGame(true);
}

void AKMQuestCarryPresentation::PrepareSetDown()
{
 FVector Point=SetDownAnchor->GetActorTransform().TransformPositionNoScale(SetDownFloorOffset);
 FCollisionQueryParams Query(SCENE_QUERY_STAT(CarryCartonFloor),false,this);
 Query.AddIgnoredActor(SetDownAnchor);
 Query.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this,0));
 FHitResult Floor;
 if(GetWorld()->LineTraceSingleByChannel(Floor,Point+FVector(0,0,26),Point-FVector(0,0,35),ECC_Visibility,Query)
    && Floor.ImpactNormal.Z>.85f)Point.Z=Floor.ImpactPoint.Z;

 const FQuat Rotation=FRotator(0,SetDownYaw,0).Quaternion();
 SetDownEnd=FTransform(Rotation,Point);
 const FBoxSphereBounds Bounds=SetDownCarton->CalcBounds(SetDownCarton->GetRelativeTransform()*SetDownEnd);
 SetDownEnd.AddToTranslation(FVector(0,0,Point.Z-(Bounds.Origin.Z-Bounds.BoxExtent.Z)+.2));
}

void AKMQuestCarryPresentation::SetDownAtRest()
{
 SetActorTransform(SetDownEnd);
 SetDownCarton->SetCastShadow(true);
 SetActorHiddenInGame(false);
 bSettingDown=false;
 bSetDownAtRest=true;
 UE_LOG(LogTemp,Display,TEXT("KM_CARRY_PLACEMENT_REST fact=%s center=%s"),*DeliveryFact.ToString(),*GetActorLocation().ToString());
}

void AKMQuestCarryPresentation::UpdateSetDown(float DeltaSeconds)
{
 constexpr float LowerSeconds=.82f;
 SetDownElapsed+=DeltaSeconds;
 if(SetDownElapsed>=LowerSeconds)
 {
  SetDownAtRest();
  return;
 }
 const float Lower=FMath::SmoothStep(0.f,LowerSeconds,SetDownElapsed);
 FTransform Pose;
 Pose.Blend(SetDownStart,SetDownEnd,Lower);
 // Keep the lowest corner above the floor while the box levels out.
 const FBoxSphereBounds Box=SetDownCarton->CalcBounds(SetDownCarton->GetRelativeTransform()*Pose);
 const FBoxSphereBounds Rest=SetDownCarton->CalcBounds(SetDownCarton->GetRelativeTransform()*SetDownEnd);
 const double Lift=FMath::Max(0.,Rest.Origin.Z-Rest.BoxExtent.Z-(Box.Origin.Z-Box.BoxExtent.Z));
 Pose.AddToTranslation(FVector(0,0,Lift));
 SetActorTransform(Pose);
}

void AKMQuestCarryPresentation::Tick(float Dt)
{
 Super::Tick(Dt);
 const bool bCarrying=IsCarrying();
 const auto* Mode=SetDownAnchor && SetDownCarton?GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr;
 const bool bDelivered=Mode && Mode->QuestFlow && !DeliveryFact.IsNone() && Mode->QuestFlow->GetFact(DeliveryFact)>0;
 if(bCarrying)
 {
  if(!bWasCarrying && SetDownCarton)SetDownCarton->SetCastShadow(false);
  bSettingDown=false;
  bSetDownAtRest=false;
  SetActorHiddenInGame(false);
  if(auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0)))
  {
   if(GetAttachParentActor()!=P)AttachToComponent(P->Camera,FAttachmentTransformRules::SnapToTargetNotIncludingScale);
   SetActorRelativeLocation(CameraOffset);SetActorRelativeRotation(CameraRotation);
  }
 }
 else if(bDelivered)
 {
  if(!bSetDownAtRest && !bSettingDown)
  {
   PrepareSetDown();
   DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
   if(bWasCarrying)
   {
    SetDownStart=GetActorTransform();
    SetDownElapsed=0;
    bSettingDown=true;
    UE_LOG(LogTemp,Display,TEXT("KM_CARRY_PLACEMENT_START fact=%s from=%s"),*DeliveryFact.ToString(),*GetActorLocation().ToString());
   }
   else SetDownAtRest();
  }
  if(bSettingDown)UpdateSetDown(Dt);
 }
 else SetActorHiddenInGame(true);
 bWasCarrying=bCarrying;
}
AActor* AKMCommutePrototypeMode::ChoosePlayerStart_Implementation(AController* Player)
{
 const FName Requested(*UGameplayStatics::ParseOption(OptionsString,TEXT("KMStartTag")));
 if(!Requested.IsNone())for(TActorIterator<APlayerStart> It(GetWorld());It;++It)
  if(It->PlayerStartTag==Requested)return *It;
 for(TActorIterator<APlayerStart> It(GetWorld());It;++It)
  if(It->PlayerStartTag.IsNone())return *It;
 return Super::ChoosePlayerStart_Implementation(Player);
}
void AKMCommutePrototypeMode::StartPlay()
{
 AKMSharedLayoutRoot::PrepareWorld(this);
 Super::StartPlay();
}
void AKMCommutePrototypeMode::BeginPlay()
{
 QuestFlow->LocalDay=PrototypeDay;
 Super::BeginPlay();
 // The previous day's map hands over its exit fact and any travel facts it carried.
 const bool bTransferred=!IncomingFact.IsNone() && UGameplayStatics::ParseOption(OptionsString,TEXT("KMTransferFact"))==IncomingFact.ToString();
 if(bTransferred) QuestFlow->SetFact(IncomingFact,1);
 if(auto* Session=GetGameInstance()->GetSubsystem<UKMStorySession>())
 {
  if(bTransferred && Session->PendingQuestTransferFact==IncomingFact)
   for(const auto& Pair:Session->PendingQuestTravelFacts)QuestFlow->SetFact(Pair.Key,Pair.Value);
  Session->PendingQuestTravelFacts.Reset();Session->PendingQuestTransferFact=NAME_None;
 }
 bApplyStartView=bUsePlayerStartView || !UGameplayStatics::ParseOption(OptionsString,TEXT("KMStartTag")).IsEmpty();
 FString ReviewRoute;
 if(FParse::Value(FCommandLine::Get(),TEXT("KMGameplayRoute="),ReviewRoute)) GetWorld()->SpawnActor<AKMGameplayReview>();
}
void AKMCommutePrototypeMode::Tick(float Dt)
{
 Super::Tick(Dt);
 if(bApplyStartView)
  if(auto* PC=UGameplayStatics::GetPlayerController(this,0); PC && PC->GetPawn())
   if(AActor* Start=ChoosePlayerStart_Implementation(PC))
   {PC->SetControlRotation(Start->GetActorRotation());bApplyStartView=false;}
}
