#include "KMMondayDay.h"

#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "KMStoryCharacter.h"
#include "KMStoryMode.h"
#include "KMStorySave.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

namespace
{
    const FName MondayLunchPaidFact(TEXT("mon.day.lunch.paid"));
    const FName Warm(TEXT("mon.day.lunch.warm"));
    const FName Heating(TEXT("mon.day.lunch.heating"));
    const FName Eaten(TEXT("mon.day.lunch.eaten"));
    const FName Stock(TEXT("mon.day.lunch.stock"));
    const FName Finished(TEXT("mon.day.lunch.finished"));
    const FName LunchReceipt(TEXT("monday.lunch"));

    AKMStoryCharacter* Player(const AActor* Actor)
    {
        return Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(Actor,0));
    }
}

AKMMondayDayUse::AKMMondayDayUse()
{
    Action=EKMEditableAction::Use;
    PrimaryActorTick.bCanEverTick=true;
}

void AKMMondayDayUse::BeginPlay()
{
    Super::BeginPlay();
    SetActorEnableCollision(false);
    Visual->SetVisibility(false);
}

FString AKMMondayDayUse::EditablePrompt() const
{
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(!Mode || !QuestAllowsUse(Mode) || bCompleted)return {};
    return Mode->GetStoryText(InteractionTextKey,InteractionText.ToString());
}

bool AKMMondayDoorKnock::UseIndependently(AKMStoryMode* Mode)
{
    if(!Mode || bKnocked || !QuestAllowsUse(Mode))return false;
    bKnocked=true;
    Remaining=2.2f;
    UGameplayStatics::PlaySoundAtLocation(this,KnockSound,GetActorLocation(),.62f);
    UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY knock203"));
    return true;
}

FString AKMMondayDoorKnock::EditablePrompt() const
{
    return bKnocked ? FString():Super::EditablePrompt();
}

void AKMMondayDoorKnock::Tick(float Dt)
{
    Super::Tick(Dt);
    if(!bKnocked || bCompleted)return;
    Remaining-=Dt;
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    const auto* P=Player(this);
    if(Remaining>0 || !Mode || !P || P->IsPhoneVisible() || Mode->ActiveConversation.IsValid() ||
       FVector::Dist(P->GetActorLocation(),GetActorLocation())>175.)return;
    bCompleted=true;
    Mode->SayStoryText(TEXT("week35.mon.day.door.no_answer"),FString(),3.f);
    PublishQuestFact(Mode,true);
    UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY no_answer203"));
}

bool AKMMondayDoorNote::UseIndependently(AKMStoryMode* Mode)
{
    const bool bWasCompleted=bCompleted;
    if(!Super::UseIndependently(Mode))return false;
    if(!bWasCompleted && bCompleted)
        Mode->SayStoryText(TEXT("week35.mon.day.lunch.decide"),TEXT("배고프다. 마트 가서 어제 결제도 물어볼까."),3.4f);
    return true;
}

void AKMMondayLunchCheckout::BeginPlay()
{
    Super::BeginPlay();
    SetActorEnableCollision(false);
    Visual->SetVisibility(false);
}

bool AKMMondayLunchCheckout::HasRamen(const AKMStoryMode* Mode) const
{
    return Mode && !RamenFact.IsNone() && Mode->QuestFlow->GetFact(RamenFact)>0;
}

bool AKMMondayLunchCheckout::UseIndependently(AKMStoryMode* Mode)
{
    if(!Mode || !Checkout || !Meal || bCompleted || !QuestAllowsUse(Mode))return false;
    if(!bStarted)
    {
        // The carried shelf lunch is paid here; a cup ramen was already paid at the counter menu.
        bRamen=!Meal->IsCarried() && HasRamen(Mode);
        if(!Meal->IsCarried() && !bRamen)return false;
    }
    auto* Session=GetGameInstance()->GetSubsystem<UKMStorySession>();
    if(!Session)return false;
    if(!bStarted)
    {
        const int32 Balance=Session->Wallet>=0 ? Session->Wallet:Checkout->StartingCash;
        if(!bRamen && Balance<Price)LineKeys.Add(TEXT("week35.mon.day.lunch.tab"));
        bStarted=true;
    }
    if(!Super::UseIndependently(Mode))return false;
    if(!bCompleted)return true;
    if(bRamen)
    {
        if(RamenMesh)
        {
            Meal->Visual->SetStaticMesh(RamenMesh);
            if(RamenMaterial)Meal->Visual->SetMaterial(0,RamenMaterial);
            Meal->Visual->SetRelativeScale3D(RamenScale);
        }
        Meal->GiveToPlayer();
        Mode->QuestFlow->SetFact(TEXT("mon.day.lunch.held"),1);
        Mode->QuestFlow->SetFact(Warm,1);
    }
    else
    {
        const auto Charged=Checkout->RecordPurchase(LunchReceipt,Price,true);
        if(!Charged.IsSet())return false;
        UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY lunch_charged price=%d cash=%d"),Price,Charged.GetValue());
    }
    UGameplayStatics::PlaySoundAtLocation(this,ScanSound,GetActorLocation(),.54f);
    Mode->QuestFlow->SetFact(MondayLunchPaidFact,1);
    UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY lunch_paid meal=%s wallet=%d receipts=%d noodles=%d"),
        bRamen ? TEXT("ramen"):TEXT("box"),Session->Wallet,Session->ShopReceipts.FindRef(LunchReceipt),
        Session->ShopReceipts.FindRef(TEXT("noodles")));
    return true;
}

void AKMMondayLunchCheckout::Tick(float Dt)
{
    Super::Tick(Dt);
    SetActorEnableCollision(false);
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    const auto* P=Player(this);
    if(!Mode || !P || Mode->ActiveConversation.IsValid() || P->IsPhoneVisible())return;
    // Cup ramen bought from the counter menu: the clerk scene follows right away.
    if(!bStarted && !bCompleted && HasRamen(Mode) && !Meal->IsCarried() && QuestAllowsUse(Mode) &&
       FVector::Dist2D(P->GetActorLocation(),GetActorLocation())<320.)
    {
        UseIndependently(Mode);
        return;
    }
    if(!bCompleted || bReacted)return;
    const FVector TowardCounter=GetActorLocation()-P->GetActorLocation();
    if(TowardCounter.Size2D()<120. || FVector::DotProduct(TowardCounter.GetSafeNormal2D(),P->Camera->GetForwardVector())>=0.)return;
    bReacted=true;
    Mode->SayStoryText(TEXT("week35.mon.day.lunch.remember"),FString(),2.1f);
    Mode->QuestFlow->SetFact(TEXT("mon.day.lunch.remarked"),1);
    UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY checkout_aside distance=%.1f"),TowardCounter.Size2D());
}

bool AKMMondayMicrowave::UseIndependently(AKMStoryMode* Mode)
{
    if(!Mode || !Meal || !Meal->IsCarried() || bCompleted || Remaining>0 || !QuestAllowsUse(Mode))return false;
    if(!Meal->PlaceAt(Tray))return false;
    Remaining=3.7f;
    Mode->QuestFlow->SetFact(Heating,1);
    if(DoorPivot)
    {
        OpenRotation=DoorPivot->GetActorRotation();
        DoorPivot->SetActorRotation(OpenRotation+FRotator(0,100,0));
    }
    if(Light)Light->SetActorHiddenInGame(false);
    UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY heat_start"));
    return true;
}

FString AKMMondayMicrowave::EditablePrompt() const
{
    return Meal && Meal->IsCarried() && Remaining<=0 ? Super::EditablePrompt():FString();
}

void AKMMondayMicrowave::Tick(float Dt)
{
    Super::Tick(Dt);
    if(Remaining<=0)return;
    Remaining-=Dt;
    if(Remaining>0)return;
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(!Mode)return;
    bCompleted=true;
    if(DoorPivot)DoorPivot->SetActorRotation(OpenRotation);
    if(Light)Light->SetActorHiddenInGame(true);
    UGameplayStatics::PlaySoundAtLocation(this,DoneSound,GetActorLocation(),.32f);
    Mode->QuestFlow->SetFact(Warm,1);
    Mode->QuestFlow->SetFact(Heating,0);
    UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY heat_done"));
}

FString AKMMondayLunchSeat::EditablePrompt() const
{
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(!Mode || !QuestAllowsUse(Mode))return {};
    switch(State)
    {
    case ESeatState::Empty:
    {
        const auto* P=Player(this);
        return Meal && Meal->IsCarried() && P &&
            FVector::Dist2D(P->GetActorLocation(),Stool ? Stool->GetActorLocation():GetActorLocation())<105.
            ? Super::EditablePrompt():FString();
    }
    case ESeatState::Seated: return Mode->GetStoryText(TEXT("week35.mon.day.lunch.eat.use"),TEXT("F · 점심 먹기"));
    case ESeatState::ReadyToStand: return Mode->GetStoryText(TEXT("week35.mon.day.lunch.stand.use"),TEXT("F · 자리에서 일어나기"));
    default: return {};
    }
}

bool AKMMondayLunchSeat::UseIndependently(AKMStoryMode* Mode)
{
    if(!Mode || EditablePrompt().IsEmpty())return false;
    if(State==ESeatState::Empty)
    {
        auto* P=Player(this);
        auto* PC=P ? Cast<APlayerController>(P->GetController()):nullptr;
        if(!PC || !Meal->PlaceAt(TableTop))return false;
        Diner=P;
        FVector SeatEye=Stool ? Stool->GetActorLocation():P->GetActorLocation();
        SeatEye.Z=P->Camera->GetComponentLocation().Z-38.;
        P->SetSeatedEyeLocation(SeatEye);
        P->GetCharacterMovement()->StopMovementImmediately();
        PC->SetIgnoreMoveInput(true);
        State=ESeatState::Seated;
        Mode->QuestFlow->SetFact(TEXT("mon.day.lunch.seated"),1);
        UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY lunch_seated"));
    }
    else if(State==ESeatState::Seated)
    {
        State=ESeatState::Eating;
        Remaining=2.8f;
    }
    else if(State==ESeatState::ReadyToStand)
    {
        Stand();
        State=ESeatState::Done;
        Mode->QuestFlow->SetFact(Finished,1);
        UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY lunch_stood"));
    }
    return true;
}

void AKMMondayLunchSeat::Tick(float Dt)
{
    Super::Tick(Dt);
    if(RestaurantWindow && WindowLightRemaining>0.f)
    {
        WindowLightRemaining-=Dt;
        if(WindowLightRemaining<=0.f)RestaurantWindow->SetActorHiddenInGame(true);
    }
    if(const auto* P=Diner.Get(); P && RestaurantWindow && !bSawWindow && !P->IsPhoneVisible())
    {
        const FVector ToWindow=RestaurantWindow->GetActorLocation()-P->Camera->GetComponentLocation();
        if(FVector::DotProduct(ToWindow.GetSafeNormal(),P->Camera->GetForwardVector())>.979)
        {
            if(auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>())
            {
                bSawWindow=true;
                WindowLightRemaining=2.6f;
                RestaurantWindow->SetActorHiddenInGame(false);
                Mode->QuestFlow->SetFact(TEXT("mon.day.lunch.window_seen"),1);
                UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY closed_restaurant_window_lit"));
            }
        }
    }
    if(State!=ESeatState::Eating)return;
    Remaining-=Dt;
    if(Remaining>0)return;
    if(auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>())
    {
        State=ESeatState::ReadyToStand;
        Mode->QuestFlow->SetFact(Eaten,1);
        Mode->QuestFlow->SetFact(Stock,0);
        UE_LOG(LogTemp,Display,TEXT("KM_MONDAY_DAY lunch_eaten"));
    }
}

void AKMMondayLunchSeat::Stand()
{
    if(IsValid(RestaurantWindow.Get()))RestaurantWindow->SetActorHiddenInGame(true);
    WindowLightRemaining=0.f;
    if(auto* P=Diner.Get())
    {
        P->SetSeatedEyeLocation({});
        if(auto* PC=Cast<APlayerController>(P->GetController()))PC->SetIgnoreMoveInput(false);
    }
    Diner.Reset();
}

void AKMMondayLunchSeat::EndPlay(const EEndPlayReason::Type Reason)
{
    Stand();
    Super::EndPlay(Reason);
}
