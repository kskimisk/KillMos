#include "KMMainMenuMode.h"
#include "KMMainMenuWidget.h"
#include "KMStorySettings.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/LightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Light.h"
#include "EngineUtils.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Materials/MaterialInstanceDynamic.h"

DEFINE_LOG_CATEGORY_STATIC(LogKMMainMenu,Log,All);

AKMMainMenuMode::AKMMainMenuMode()
{
    DefaultPawnClass=nullptr;
    HUDClass=nullptr;
}

void AKMMainMenuMode::BeginPlay()
{
    Super::BeginPlay();
    APlayerController* PC=GetWorld()->GetFirstPlayerController();
    if(!PC || !PC->IsLocalController() || !GetWorld()->GetGameViewport()) return;

    for(TActorIterator<ACameraActor> Actor(GetWorld()); Actor; ++Actor)
    {
        if(!Actor->ActorHasTag(TEXT("MainMenuCamera"))) continue;
        MenuCamera=*Actor;
        PC->SetViewTarget(*Actor);
        RefreshBrightness();
        break;
    }
    for(TActorIterator<ALight> Actor(GetWorld()); Actor; ++Actor)
    {
        if(!Actor->ActorHasTag(TEXT("MainMenuCeilingLight"))) continue;
        RoomLight=Actor->GetLightComponent();
        if(RoomLight.IsValid())
        {
            NormalIntensity=RoomLight->Intensity;
            GetWorldTimerManager().SetTimer(LightTimer,this,&AKMMainMenuMode::AdvanceLight,2.3f,false);
        }
        break;
    }
    for(TActorIterator<AActor> Actor(GetWorld()); Actor; ++Actor)
    {
        if(!Actor->ActorHasTag(TEXT("MainMenuWallEyes"))) continue;
        if(auto* Mesh=Actor->FindComponentByClass<UStaticMeshComponent>())
        {
            if(auto* Eyes=Mesh->CreateDynamicMaterialInstance(0))
            {
                Eyes->SetScalarParameterValue(TEXT("Reveal"),0.f);
                WallEyes.Add(Eyes);
                Actor->SetActorHiddenInGame(false);
            }
        }
    }
    UE_LOG(LogKMMainMenu,Log,TEXT("Ready: camera=%d light=%d eye walls=%d"),
        MenuCamera.IsValid(),RoomLight.IsValid(),WallEyes.Num());

    Viewport=GetWorld()->GetGameViewport();
    Menu=MakeKMMainMenu(
        UKMStorySettingsSubsystem::Get(this),
        FSimpleDelegate::CreateUObject(this,&AKMMainMenuMode::StartGame),
        FSimpleDelegate::CreateUObject(this,&AKMMainMenuMode::QuitGame),
        FSimpleDelegate::CreateUObject(this,&AKMMainMenuMode::RefreshBrightness));
    Viewport->AddViewportWidgetContent(Menu.ToSharedRef(),90);
    PC->bShowMouseCursor=true;
    PC->SetInputMode(FInputModeUIOnly().SetWidgetToFocus(Menu).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
}

void AKMMainMenuMode::AdvanceLight()
{
    if(!RoomLight.IsValid()) return;
    // Space the first three blinks, then shorten each interruption until the lamp cuts out.
    struct FLightBeat { float Output; float HoldSeconds; };
    constexpr FLightBeat Beats[]={
        {0.f,.34f},{1.f,.69f},{0.f,.33f},{1.f,.63f},{0.f,.32f},{1.f,.53f},
        {0.f,.18f},{.88f,.31f},{0.f,.16f},{.78f,.24f},{0.f,.11f},{.65f,.16f},
        {0.f,.09f},{.48f,.12f},{0.f,.08f},{.35f,.08f},{0.f,.065f},{.26f,.065f},
        {0.f,.06f},{.18f,.055f},{0.f,2.1f}
    };
    if(LightStage<UE_ARRAY_COUNT(Beats))
    {
        const FLightBeat& Beat=Beats[LightStage++];
        RoomLight->SetIntensity(NormalIntensity*Beat.Output);
        UE_LOG(LogKMMainMenu,Verbose,TEXT("Lamp step %d: %.3f for %.3fs"),LightStage,Beat.Output,Beat.HoldSeconds);
        if(LightStage==UE_ARRAY_COUNT(Beats))
        {
            UE_LOG(LogKMMainMenu,Log,TEXT("Room blackout"));
        }
        GetWorldTimerManager().SetTimer(LightTimer,this,&AKMMainMenuMode::AdvanceLight,Beat.HoldSeconds,false);
        return;
    }
    RoomLight->SetLightColor(FLinearColor(.93f,.008f,.023f));
    RoomLight->SetIntensity(NormalIntensity*.22f);
    for(const auto& Eyes:WallEyes)
        if(Eyes.IsValid()) Eyes->SetScalarParameterValue(TEXT("Reveal"),1.f);
    UE_LOG(LogKMMainMenu,Log,TEXT("Red lighting and wall eyes"));
}

void AKMMainMenuMode::RefreshBrightness()
{
    if(const auto* Settings=UKMStorySettingsSubsystem::Get(this); Settings && MenuCamera.IsValid())
        Settings->ApplyBrightness(*MenuCamera->GetCameraComponent());
}

void AKMMainMenuMode::StartGame()
{
    if(GetWorldTimerManager().IsTimerActive(TravelTimer)) return;
    UE_LOG(LogKMMainMenu,Log,TEXT("Starting Sunday"));
    TravelTimer=GetWorldTimerManager().SetTimerForNextTick(FTimerDelegate::CreateWeakLambda(this,[this]()
    {
        UGameplayStatics::OpenLevel(this,TEXT("/Game/Story/Week35/L_Week35Sunday"));
    }));
}

void AKMMainMenuMode::QuitGame()
{
    UKismetSystemLibrary::QuitGame(this,GetWorld()->GetFirstPlayerController(),EQuitPreference::Quit,false);
}

void AKMMainMenuMode::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(LightTimer);
    GetWorldTimerManager().ClearTimer(TravelTimer);
    if(Viewport.IsValid() && Menu) Viewport->RemoveViewportWidgetContent(Menu.ToSharedRef());
    Menu.Reset();
    Super::EndPlay(Reason);
}
