#include "KMStoryCharacter.h"
#include "KMMondayLaundry.h"
#include "KMWednesdayNoiseRoom.h"
#include "KMTuesdayDing.h"
#include "KMCommuteAuthoring.h"
#include "KMQuestScenes.h"
#include "KMQuestDaily.h"
#include "KMStoryMessenger.h"
#include "KMPhoneDocuments.h"
#include "KMStoryMode.h"
#include "KMStoryActors.h"
#include "KMStorySettings.h"
#include "KMStoryStageSettings.h"
#include "Camera/CameraComponent.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InputComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "UObject/ConstructorHelpers.h"
#include "Framework/Application/IInputProcessor.h"
#include "Framework/Application/SlateApplication.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "Input/Events.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Sound/SoundBase.h"
#include "Widgets/SWidget.h"

// Only phone shortcuts are consumed. The viewport still receives movement
// keys, and Slate routes pointer events to the open phone.
class FKMPhoneWorldInput final : public IInputProcessor
{
 TWeakObjectPtr<AKMStoryCharacter> Owner;
 TSet<FKey> Consumed;
public:
 explicit FKMPhoneWorldInput(AKMStoryCharacter* P):Owner(P){}
 virtual void Tick(float,FSlateApplication&,TSharedRef<ICursor>) override {}
 virtual bool HandleKeyDownEvent(FSlateApplication&,const FKeyEvent& E) override
 {
  auto* P=Owner.Get();if(!P || !P->IsPhoneVisible() || P->HasPauseMenu() || !P->CanAct())return false;
  const auto K=E.GetKey();bool Handled=false;
  if((K==EKeys::Tab || K==EKeys::P || K==EKeys::Escape) && E.IsRepeat())Handled=true;
  else Handled=P->PhoneDocuments->IsOpen()?P->PhoneDocuments->HandlePhoneKey(E):P->Messenger->HandlePhoneKey(E);
  if(Handled)Consumed.Add(K);return Handled;
 }
 virtual bool HandleKeyUpEvent(FSlateApplication&,const FKeyEvent& E) override
 {return Consumed.Remove(E.GetKey())>0;}
 virtual const TCHAR* GetDebugName() const override{return TEXT("KillMosRightPhone");}
};

UKMStoryToolComponent::UKMStoryToolComponent() { PrimaryComponentTick.bCanEverTick=true; }
void UKMStoryToolComponent::BeginPlay()
{
    Super::BeginPlay();
    Loop=NewObject<UAudioComponent>(GetOwner());
    Loop->bAutoActivate=false; Loop->RegisterComponent();
    Loop->AttachToComponent(GetOwner()->GetRootComponent(),FAttachmentTransformRules::SnapToTargetNotIncludingScale);
    Loop->SetVolumeMultiplier(.3f);
    if(auto* Settings=UKMStorySettingsSubsystem::Get(this)) Settings->AttachAudio(Loop);
}
void UKMStoryToolComponent::Cancel(bool Immediate)
{
    bActive=false; Elapsed=0; RepairTarget.Reset(); Phase=EKMToolPhase::Cancel;
    if (Loop) { if(Immediate) Loop->Stop(); else Loop->FadeOut(.08f,0); }
}
void UKMStoryToolComponent::StartRepair(AKMStoryPropActor* Prop)
{
    Cancel();
    auto* Player=Cast<AKMStoryCharacter>(GetOwner());
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if (!Player || !Mode || !Player->CanAct() || !Mode->CanRepair(Prop) || !Player->CanReach(Prop,165,.92f)) return;
    RepairDuration=Mode->RepairSecondsFor(Prop); RepairTarget=Prop; bActive=true; Phase=EKMToolPhase::Start;
    if (Loop) { Loop->SetVolumeMultiplier(.7f); Loop->SetSound(LoadObject<USoundBase>(nullptr,TEXT("/Game/Story/A_StoryTapeRoll.A_StoryTapeRoll"))); Loop->Play(); }
}
void UKMStoryToolComponent::TickComponent(float Dt,ELevelTick TickType,FActorComponentTickFunction* TickFunction)
{
    Super::TickComponent(Dt,TickType,TickFunction);
    if (!bActive) return;
    auto* Player=Cast<AKMStoryCharacter>(GetOwner());
    if (!Player || !Player->CanAct() || !RepairTarget.IsValid() || !Player->CanReach(RepairTarget.Get(),165,.92f)) { Cancel(); return; }
    Phase=EKMToolPhase::Maintain; Elapsed+=Dt;
    if (Elapsed>=RepairDuration)
    {
        auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
        const bool Done=Mode && Mode->CompleteSeal(RepairTarget.Get());
        Cancel(); Phase=Done ? EKMToolPhase::Complete:EKMToolPhase::Cancel;
    }
}

AKMStoryCharacter::AKMStoryCharacter()
{
    PrimaryActorTick.bCanEverTick=true;
    GetCapsuleComponent()->InitCapsuleSize(28,88);
    GetCharacterMovement()->MaxWalkSpeed=180;
    GetCharacterMovement()->MaxStepHeight=25;
    GetCharacterMovement()->BrakingDecelerationWalking=1600;
    Camera=CreateDefaultSubobject<UCameraComponent>(TEXT("Eyes"));
    Camera->SetupAttachment(GetRootComponent()); Camera->SetRelativeLocation({0,0,64});
    Camera->bUsePawnControlRotation=true; Camera->SetFieldOfView(90);
    Tool=CreateDefaultSubobject<UKMStoryToolComponent>(TEXT("StoryTool"));
    Messenger=CreateDefaultSubobject<UKMStoryMessengerComponent>(TEXT("Messenger"));
    PhoneDocuments=CreateDefaultSubobject<UKMPhoneDocumentsComponent>(TEXT("PhoneDocuments"));
    HeldTool=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ToolHandle"));
    HeldBucket=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("HeldCleaningBucket"));
    HeldBucket->SetupAttachment(Camera);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> BucketMesh(TEXT("/Game/UndergroundTunnel/Meshes/Props/SM_Bucket01a.SM_Bucket01a"));
    HeldBucket->SetStaticMesh(BucketMesh.Object);
    HeldBucket->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HeldBucket->SetCastShadow(false);
    HeldBucket->SetVisibility(false);
    PoseHeldBucket(0.f);
    HeldTool->SetupAttachment(Camera);
    HeldTool->SetVisibility(false);
    HeldTool->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Game/Story/Interior/SM_StoryTapeRoll.SM_StoryTapeRoll")));
    HeldTool->SetRelativeLocation({34,16,-14});
    HeldTool->SetRelativeRotation({0,0,18});
    HeldTool->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    HeldTool->SetCastShadow(false);
}
void AKMStoryCharacter::BeginPlay()
{
    Super::BeginPlay();
    if(const auto* Settings=UKMStorySettingsSubsystem::Get(this)) Settings->ApplyBrightness(*Camera);
    if (auto* PC=Cast<APlayerController>(Controller))
    { PC->SetInputMode(FInputModeGameOnly()); PC->bShowMouseCursor=false; PC->SetControlRotation({0,90,0}); }
    if(FSlateApplication::IsInitialized()){PhoneInput=MakeShared<FKMPhoneWorldInput>(this);FSlateApplication::Get().RegisterInputPreProcessor(PhoneInput,0);}
}
bool AKMStoryCharacter::CanAct() const
{
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    return Mode && !Mode->bAuthoredEndingComplete && !Mode->IsDeathScreenActive() && !UGameplayStatics::IsGamePaused(this);
}
bool AKMStoryCharacter::CanControlStoryWorld() const
{
    return CanAct() && GetWorld()->GetAuthGameMode<AKMStoryMode>()->AuthoredEndingId.IsNone();
}
bool AKMStoryCharacter::IsPhoneVisible() const {return Messenger->IsOpen() || PhoneDocuments->IsOpen();}
void AKMStoryCharacter::RefreshPhoneInput()
{
 bPhoneCursor=IsPhoneVisible();
 if(HasPauseMenu())return;
 if(auto* PC=Cast<APlayerController>(Controller))
 {
  PC->bShowMouseCursor=bPhoneCursor;
  if(bPhoneCursor)
      PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::LockInFullscreen));
  else PC->SetInputMode(FInputModeGameOnly());
 }
}
bool AKMStoryCharacter::CanReach(const AActor* Target,float Range,float MinDot) const
{
    if (!IsValid(Target) || Target->IsHidden()) return false;
    const auto* Prop=Cast<AKMStoryPropActor>(Target);
    const FVector TargetLocation=Prop ? Prop->FocusLocation(Camera->GetComponentLocation()):Target->GetActorLocation();
    const FVector From=Camera->GetComponentLocation(), Offset=TargetLocation-From;
    FCollisionQueryParams Params(SCENE_QUERY_STAT(StoryReach),false,this);
    if(Prop && (Prop->bFocusOnHitSurface || Prop->Kind==EKMStoryProp::Utility || Prop->Kind==EKMStoryProp::Door || Prop->Kind==EKMStoryProp::Exit))
    {
        FHitResult Surface;
        if(GetWorld()->LineTraceSingleByChannel(Surface,From,From+Camera->GetForwardVector()*Range,ECC_Visibility,Params) && Surface.GetActor()==Target) return true;
    }
    if (Offset.SizeSquared()>FMath::Square(Range) || FVector::DotProduct(Offset.GetSafeNormal(),Camera->GetForwardVector())<MinDot) return false;
    FHitResult Hit;
    return !GetWorld()->LineTraceSingleByChannel(Hit,From,TargetLocation,ECC_Visibility,Params) || Hit.GetActor()==Target ||
        (Prop && Hit.GetActor() && Prop->InteractionSurface()==Hit.GetActor());
}
AKMStoryPropActor* AKMStoryCharacter::FocusedProp() const
{
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>(); if (!Mode) return nullptr;
    // A visible leaf remains usable across its surface. A closely aimed repair
    // on the nearer jamb takes precedence over a leaf behind it.
    FHitResult DoorHit;
    AKMStoryPropActor* LeafDoor=nullptr;
    FCollisionQueryParams DoorQuery(SCENE_QUERY_STAT(StoryDoorFocus),false,this);
    const FVector Eye=Camera->GetComponentLocation();
    const float UseRange=Mode->StageSettings->Number(TEXT("interaction.useRange"),210.f);
    if(GetWorld()->LineTraceSingleByChannel(DoorHit,Eye,Eye+Camera->GetForwardVector()*UseRange,ECC_Visibility,DoorQuery))
        if(auto* Door=Cast<AKMStoryPropActor>(DoorHit.GetActor()))
        {
            if(!Door->IsHidden() && (Door->bFocusOnHitSurface || Door->Kind==EKMStoryProp::Utility) && !Mode->Prompt(Door).IsEmpty()) return Door;
            if(!Door->IsHidden() && (Door->Kind==EKMStoryProp::Door || Door->Kind==EKMStoryProp::Exit)) LeafDoor=Door;
        }
    AKMStoryPropActor* Best=nullptr; float BestDot=.92f;
    for (AKMStoryPropActor* Prop : Mode->Props)
    {
        if(!IsValid(Prop)) continue;
        if (DoorHit.GetActor() && Prop->InteractionSurface()==DoorHit.GetActor() &&
            !Prop->IsHidden() && !Mode->Prompt(Prop).IsEmpty()) return Prop;
        const bool IsDoor=Prop->Kind==EKMStoryProp::Door || Prop->Kind==EKMStoryProp::Exit;
        if (!CanReach(Prop,UseRange,IsDoor ? .92f:Mode->StageSettings->Number(TEXT("interaction.focusDot"),.93f))) continue;
        if(Mode->Prompt(Prop).IsEmpty()) continue;
        const float Dot=FVector::DotProduct((Prop->FocusLocation(Camera->GetComponentLocation())-Camera->GetComponentLocation()).GetSafeNormal(),Camera->GetForwardVector());
        if (Dot>BestDot) { BestDot=Dot; Best=Prop; }
    }
    if(LeafDoor)
    {
        if(Best && Best->Kind==EKMStoryProp::Breach && BestDot>.999f &&
            FVector::Distance(Eye,Best->FocusLocation(Eye))+4.f<DoorHit.Distance) return Best;
        return LeafDoor;
    }
    return Best;
}
void AKMStoryCharacter::SetupPlayerInputComponent(UInputComponent* Input)
{
    Super::SetupPlayerInputComponent(Input);
    // Development engine defaults bind F5/F6/F9 to debug views and screenshots.
    if(auto* PC=Cast<APlayerController>(Controller); PC && PC->PlayerInput)
    {
        PC->PlayerInput->DebugExecBindings.RemoveAll([](const FKeyBind& Bind)
        { return Bind.Key==EKeys::F5 || Bind.Key==EKeys::F6 || Bind.Key==EKeys::F9; });
        if(const auto* Settings=UKMStorySettingsSubsystem::Get(this)) Settings->ApplyControlKeys(*PC->PlayerInput);
    }
    Input->BindAxis(TEXT("MoveForward"),this,&AKMStoryCharacter::Forward);
    Input->BindAxis(TEXT("MoveRight"),this,&AKMStoryCharacter::Right);
    Input->BindAxis(TEXT("Turn"),this,&AKMStoryCharacter::Turn);
    Input->BindAxis(TEXT("LookUp"),this,&AKMStoryCharacter::Look);
    Input->BindAction(TEXT("Interact"),IE_Pressed,this,&AKMStoryCharacter::Interact).bExecuteWhenPaused=true;
    Input->BindAction(TEXT("Interact"),IE_Released,this,&AKMStoryCharacter::ReleaseInteract);
    Input->BindAction(TEXT("Fire"),IE_Pressed,this,&AKMStoryCharacter::Fire);
    Input->BindAction(TEXT("Fire"),IE_Released,this,&AKMStoryCharacter::ReleaseFire);
    // Number keys answer an open choice. The first two keep their old action names.
    Input->BindAction(TEXT("Electric"),IE_Pressed,this,&AKMStoryCharacter::SelectChoice1);
    Input->BindAction(TEXT("Spray"),IE_Pressed,this,&AKMStoryCharacter::SelectChoice2);
    Input->BindKey(EKeys::Three,IE_Pressed,this,&AKMStoryCharacter::SelectChoice3);
    Input->BindKey(EKeys::Four,IE_Pressed,this,&AKMStoryCharacter::SelectChoice4);
    Input->BindKey(EKeys::Five,IE_Pressed,this,&AKMStoryCharacter::SelectChoice5);
    Input->BindAction(TEXT("Restart"),IE_Pressed,this,&AKMStoryCharacter::RestartStory);
    Input->BindKey(EKeys::F8,IE_Pressed,this,&AKMStoryCharacter::ReloadStoryStageSettings).bExecuteWhenPaused=true;
    Input->BindAction(TEXT("Pause"),IE_Pressed,this,&AKMStoryCharacter::Pause).bExecuteWhenPaused=true;
    Input->BindKey(EKeys::R,IE_Pressed,this,&AKMStoryCharacter::LatchTuesdayDoor);
    Input->BindKey(EKeys::E,IE_Pressed,this,&AKMStoryCharacter::AnswerTuesdayDoor);
    Input->BindKey(EKeys::Tab,IE_Pressed,this,&AKMStoryCharacter::OpenPhone);
    Input->BindKey(EKeys::G,IE_Pressed,this,&AKMStoryCharacter::DropPortable);
    Input->BindKey(EKeys::M,IE_Pressed,this,&AKMStoryCharacter::ToggleMessenger);
    Input->BindKey(EKeys::P,IE_Pressed,this,&AKMStoryCharacter::OpenPhone);
}
void AKMStoryCharacter::ToggleMessenger() {PhoneDocuments->Close();Messenger->Toggle();}
void AKMStoryCharacter::OpenPhone() {if(IsPhoneVisible()){PhoneDocuments->Close();Messenger->Close();}else if(PhoneDocuments->Definition)PhoneDocuments->OpenHome();else Messenger->Toggle();}
void AKMStoryCharacter::DropPortable()
{
    for(TActorIterator<AKMQuestPortableItem> I(GetWorld());I;++I)
        if(I->IsCarried()) {I->Drop();return;}
}
void AKMStoryCharacter::Forward(float V)
{
    if(!CanControlStoryWorld()) return;
    AddMovementInput(FRotationMatrix(FRotator(0,GetControlRotation().Yaw,0)).GetUnitAxis(EAxis::X),V);
}
void AKMStoryCharacter::Right(float V)
{
    if(!CanControlStoryWorld()) return;
    AddMovementInput(FRotationMatrix(FRotator(0,GetControlRotation().Yaw,0)).GetUnitAxis(EAxis::Y),V);
}
void AKMStoryCharacter::Turn(float V)
{
    const auto* Settings=UKMStorySettingsSubsystem::Get(this);
    if(CanControlStoryWorld() && !bPhoneCursor) AddControllerYawInput(V*(Settings ? Settings->GetValue(3):1.f));
}
void AKMStoryCharacter::Look(float V)
{
    const auto* Settings=UKMStorySettingsSubsystem::Get(this);
    if(CanControlStoryWorld() && !bPhoneCursor) AddControllerPitchInput(V*(Settings ? Settings->GetValue(3):1.f));
}
void AKMStoryCharacter::Interact()
{
    if(CloseLaundryRuleNote()) return;
    if(!CanAct()) return;
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>(); auto* Prop=FocusedProp();
    Tool->Cancel();
    if(Mode->ActiveConversation.IsValid()) { Mode->ActiveConversation->UseIndependently(Mode); return; }
    if(PhoneDocuments->IsOpen() && PhoneDocuments->Page()==EKMPhoneDocumentPage::Capture){PhoneDocuments->CaptureApprovedSubject();return;}
    if(!CanControlStoryWorld()) return;
    if(HasEquippedWaterBucket() && !IsPhoneVisible())
        for(TActorIterator<AKMWednesdayNoiseRoom> It(GetWorld());It;++It)
            if(It->TryPourWater(*Mode,*this))return;
    bHoldingWorldInteract=true;
    if(Mode->CanRepair(Prop)) Tool->StartRepair(Prop);
    else Mode->Use(Prop);
}
void AKMStoryCharacter::ReleaseInteract()
{
    bHoldingWorldInteract=false;
    Tool->Cancel();
}
bool AKMStoryCharacter::OpenLaundryRuleNote(AKMMondayLaundry& Source)
{
    if(!CanControlStoryWorld() || IsPhoneVisible() || !UGameplayStatics::SetGamePaused(this,true))return false;
    LaundryRuleNote=&Source;
    bHoldingWorldInteract=false;
    return true;
}
bool AKMStoryCharacter::CloseLaundryRuleNote()
{
    auto* Source=LaundryRuleNote.Get();
    if(!Source)return false;
    if(UGameplayStatics::SetGamePaused(this,false))
    {
        LaundryRuleNote.Reset();
        if(auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>())Source->OnRuleNoteClosed(*Mode);
    }
    return true;
}
void AKMStoryCharacter::LatchTuesdayDoor()
{
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(!CanControlStoryWorld() || !Mode || Mode->ActiveConversation.IsValid() || IsPhoneVisible() ||
       Mode->QuestFlow->GetFact(TEXT("ding.started"))<=0) return;
    for(TActorIterator<AKMTuesdayDing> It(GetWorld());It;++It)
        if(It->NearDoor(*this) && It->Latch(*Mode))return;
}
void AKMStoryCharacter::AnswerTuesdayDoor()
{
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(!CanControlStoryWorld() || !Mode || Mode->ActiveConversation.IsValid() || IsPhoneVisible() ||
       Mode->QuestFlow->GetFact(TEXT("ding.started"))<=0)return;
    for(TActorIterator<AKMTuesdayDing> It(GetWorld());It;++It)
        if(It->Conversation && It->CanTalk(*Mode)){It->Conversation->UseIndependently(Mode);return;}
}
void AKMStoryCharacter::SelectChoice(int32 Index)
{
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(!Mode || !CanAct()) return;
    if(auto* Choice=Cast<AKMQuestChoice>(Mode->ActiveConversation.Get()); Choice && Choice->WaitingForChoice())
    {
        Choice->Select(Mode,Index);
        return;
    }
    if(CanControlStoryWorld() && !IsPhoneVisible() && !Mode->ActiveConversation.IsValid() &&
        Index>=0 && Index<InventorySlotCount)
        SelectedInventorySlot=SelectedInventorySlot==Index || InventoryItem(Index)==EInventoryItem::Empty ? INDEX_NONE:Index;
}

AKMStoryCharacter::EInventoryItem AKMStoryCharacter::InventoryItem(int32 Index) const
{
    const auto* Mode=GetWorld() ? GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr;
    const auto* Flow=Mode ? Mode->QuestFlow.Get():nullptr;
    if(!Flow)return EInventoryItem::Empty;
    if(Index==0 && Flow->GetFact(TEXT("wed.bucket.picked"))>0 && !Flow->GetFact(TEXT("wed.bucket.returned")))
        return Flow->GetFact(TEXT("wed.bucket.poured"))>0 ? EInventoryItem::EmptyBucket:EInventoryItem::WaterBucket;
    static const FName Picked[]={TEXT("a.extinguisher.pickup"),TEXT("a.extinguisher.pickup2"),TEXT("a.extinguisher.pickup3")};
    static const FName Placed[]={TEXT("a.extinguisher.return"),TEXT("a.extinguisher.place2"),TEXT("a.extinguisher.place3")};
    if(Flow->GetFact(TEXT("sun.ext.notice"))>0 && Index>=0 && Index<UE_ARRAY_COUNT(Picked) &&
        Flow->GetFact(Picked[Index])>0 && !Flow->GetFact(Placed[Index]))
        return EInventoryItem::Extinguisher;
    return EInventoryItem::Empty;
}

void AKMStoryCharacter::PoseHeldBucket(float PourAlpha)
{
    HeldBucket->SetRelativeLocation(FMath::Lerp(FVector(51,28,-52),FVector(58,13,-20),PourAlpha));
    HeldBucket->SetRelativeRotation(FRotator(-115.f*PourAlpha,0,0));
}
void AKMStoryCharacter::Fire()
{
    // Left click strikes an authored physical action (Friday). Nothing else uses it.
    if(IsPhoneVisible() || !CanControlStoryWorld()) return;
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(!Mode || Mode->ActiveConversation.IsValid()) return;
    if(auto* Target=Cast<AKMQuestPhysicalAction>(FocusedProp()); Target && Target->Strike(Mode)) return;
    for(TActorIterator<AKMQuestPhysicalAction> It(GetWorld());It;++It)
        if(It->bRequiresStrike && !It->MissKey.IsNone() && It->QuestAllowsUse(Mode))
        { Mode->SayStoryText(It->MissKey,FString(),2.5f); return; }
}
void AKMStoryCharacter::ReleaseFire() { Tool->Cancel(false); }
void AKMStoryCharacter::Pause()
{
    if(CloseLaundryRuleNote())return;
    Messenger->Close();
    PhoneDocuments->Close();
    bSprinting=false;GetCharacterMovement()->MaxWalkSpeed=WalkSpeed;
    Tool->Cancel();
    if(UGameplayStatics::IsGamePaused(this)) { ClosePauseMenu(); UGameplayStatics::SetGamePaused(this,false); return; }
    UGameplayStatics::SetGamePaused(this,true);
    auto* PC=Cast<APlayerController>(Controller);
    auto* Viewport=GetWorld()->GetGameViewport();
    if(!PC || !Viewport) return;
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    PauseMenu=MakeStorySettingsMenu(UKMStorySettingsSubsystem::Get(this),
        FSimpleDelegate::CreateUObject(this,&AKMStoryCharacter::Pause),FSimpleDelegate::CreateUObject(this,&AKMStoryCharacter::RestoreCheckpoint),
        FSimpleDelegate::CreateUObject(this,&AKMStoryCharacter::QuitStory),Mode && Mode->HasCheckpointSave());
    Viewport->AddViewportWidgetContent(PauseMenu.ToSharedRef(),100);
    PC->bShowMouseCursor=true;
    PC->SetInputMode(FInputModeGameAndUI().SetWidgetToFocus(PauseMenu).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock).SetHideCursorDuringCapture(false));
}
void AKMStoryCharacter::ClosePauseMenu()
{
    if(auto* Settings=UKMStorySettingsSubsystem::Get(this); Settings && Settings->IsDirty()) Settings->SavePreferences();
    if(PauseMenu.IsValid())
    {
        if(auto* Viewport=GetWorld()->GetGameViewport()) Viewport->RemoveViewportWidgetContent(PauseMenu.ToSharedRef());
        PauseMenu.Reset();
    }
    if(auto* PC=Cast<APlayerController>(Controller)) { PC->bShowMouseCursor=false; PC->SetInputMode(FInputModeGameOnly()); }
}
void AKMStoryCharacter::RestoreCheckpoint()
{
    if(auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>()) Mode->RequestRestore();
}
void AKMStoryCharacter::RestartStory()
{
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(!Mode || !Mode->bAuthoredEndingComplete || Mode->AuthoringRestartMap.IsNone()) return;
    if (Mode->AuthoredEndingId == TEXT("segment.complete"))
        if (auto* Session = GetGameInstance()->GetSubsystem<UKMStorySession>())
        {
            // A new day trial starts with its own allowance, purchases and one-time wages.
            Session->Wallet = -1;
            Session->ShopReceipts.Reset();
            Session->PaidPlacementFacts.Reset();
        }
    UGameplayStatics::OpenLevel(this, Mode->AuthoringRestartMap);
}
void AKMStoryCharacter::QuitStory()
{
    Tool->Cancel();
    if(auto* Settings=UKMStorySettingsSubsystem::Get(this); Settings && Settings->IsDirty()) Settings->SavePreferences();
    if(auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>()) Mode->StopCues();
    UKismetSystemLibrary::QuitGame(this,Cast<APlayerController>(Controller),EQuitPreference::Quit,false);
}
void AKMStoryCharacter::ReloadStoryStageSettings()
{ if(auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>()) Mode->ReloadStageSettings(); }
void AKMStoryCharacter::EndPlay(const EEndPlayReason::Type Reason)
{ if(PhoneInput && FSlateApplication::IsInitialized())FSlateApplication::Get().UnregisterInputPreProcessor(PhoneInput);PhoneInput.Reset();Messenger->Close();PhoneDocuments->Close();ClosePauseMenu();Tool->Cancel();Super::EndPlay(Reason); }
void AKMStoryCharacter::Tick(float Dt)
{
    Super::Tick(Dt);
    // Apply the field-of-view preference only when it changes, so scripted zooms (Sunday checkout) keep control.
    if(const auto* Settings=UKMStorySettingsSubsystem::Get(this); Settings && Settings->GetValue(4)!=AppliedFieldOfView)
    {
        AppliedFieldOfView=Settings->GetValue(4);
        Camera->SetFieldOfView(AppliedFieldOfView);
    }
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    const auto* Dialogue=Mode ? Mode->ActiveConversation.Get():nullptr;
    const auto SelectedItem=InventoryItem(SelectedInventorySlot);
    if(SelectedItem==EInventoryItem::Empty)SelectedInventorySlot=INDEX_NONE;
    HeldBucket->SetVisibility(!IsPhoneVisible() &&
        (SelectedItem==EInventoryItem::WaterBucket || SelectedItem==EInventoryItem::EmptyBucket));
    if(IsPhoneVisible() && (Dialogue || !CanAct())){Messenger->Close();PhoneDocuments->Close();}
    const bool Freeze=Dialogue && Dialogue->bLockPlayerMovement;
    if(Freeze && !bDialogueMovementFrozen)
    {
        MovementBeforeDialogue=GetCharacterMovement()->MovementMode;
        CustomMovementBeforeDialogue=GetCharacterMovement()->CustomMovementMode;
        GetCharacterMovement()->StopMovementImmediately();GetCharacterMovement()->DisableMovement();
        bDialogueMovementFrozen=true;
    }
    if(Freeze)ConsumeMovementInputVector();
    if(!Freeze && bDialogueMovementFrozen)
    {GetCharacterMovement()->SetMovementMode(EMovementMode(MovementBeforeDialogue),CustomMovementBeforeDialogue);bDialogueMovementFrozen=false;}
    const auto* PC=Cast<APlayerController>(Controller);
    bool Carrying=false;
    for(TActorIterator<AKMQuestCarryPresentation> I(GetWorld());I;++I)
        if(I->IsCarrying()) {Carrying=true;break;}
    const auto* Settings=UKMStorySettingsSubsystem::Get(this);
    const FKey SprintKey=Settings ? Settings->GetControlKey(EKMStoryControl::Sprint):EKeys::LeftShift;
    bSprinting=PC && (PC->IsInputKeyDown(SprintKey) || (SprintKey==EKeys::LeftShift && PC->IsInputKeyDown(EKeys::RightShift))) &&
        CanControlStoryWorld() && Mode && !Mode->ActiveConversation.IsValid() && !Tool->IsActive();
    const float SpeedLimit=bSprinting ? FMath::Max(WalkSpeed,Carrying ? CarrySprintSpeed:SprintSpeed):WalkSpeed;
    GetCharacterMovement()->MaxWalkSpeed=SpeedLimit*LaundryMovementScale;
    if(Mode && CanAct() && GetVelocity().Size2D()>40 && GetCharacterMovement()->IsMovingOnGround() && GetWorld()->GetTimeSeconds()>NextStep)
    {
        NextStep=GetWorld()->GetTimeSeconds()+FMath::Max(.15f,bSprinting ? SprintStepInterval:WalkStepInterval);
        if(bLaundryWetFeet)
        {
            constexpr const TCHAR* WetTakes[]={TEXT("WetStep01"),TEXT("WetStep02"),TEXT("WetStep03"),TEXT("WetStep04")};
            Mode->PlayCue(WetTakes[WetFootstepIndex % UE_ARRAY_COUNT(WetTakes)],GetActorLocation(),.54f);
            ++WetFootstepIndex;
        }
        else Mode->PlayCue(TEXT("Step"),GetActorLocation(),.25f);
    }
    HeldTool->SetVisibility(CanAct() && !IsPhoneVisible() && Tool->IsRepairing());
    if(SeatedEyeLocation.IsSet())
    {
        const FVector SeatView=GetRootComponent()->GetComponentTransform().InverseTransformPosition(SeatedEyeLocation.GetValue());
        Camera->SetRelativeLocation(FMath::VInterpTo(Camera->GetRelativeLocation(),SeatView,Dt,12.f));
    }
    else
    {
        const FVector Eye=Camera->GetRelativeLocation();
        Camera->SetRelativeLocation({FMath::FInterpTo(Eye.X,0.,Dt,12.),FMath::FInterpTo(Eye.Y,0.,Dt,12.),FMath::FInterpTo(Eye.Z,64.,Dt,4.)});
    }
}
