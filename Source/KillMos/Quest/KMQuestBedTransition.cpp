#include "KMEvasionAuthoring.h"
#include "KMPhoneDocuments.h"
#include "KMStoryCharacter.h"
#include "KMStoryMessenger.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"

namespace
{
    constexpr float LieDownSeconds = 1.55f;
    constexpr float FadeStartsAt = LieDownSeconds + .45f;
    constexpr float BlackAt = FadeStartsAt + .85f;
    constexpr float TravelAt = BlackAt + .45f;
}

bool AKMQuestMapExit::IsFullyAsleep() const
{
    return BedRestSeconds >= BlackAt;
}

bool AKMQuestMapExit::BeginBedRest()
{
    APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
    auto* Player = PC ? Cast<AKMStoryCharacter>(PC->GetPawn()) : nullptr;
    if (!Player || !PC->PlayerCameraManager) return false;

    Player->Camera->GetCameraView(0.f, BedStartView);
    TArray<AActor*> Beds;
    UGameplayStatics::GetAllActorsWithTag(this, ReclineBedTag, Beds);
    if (!Beds.IsEmpty())
    {
        const FTransform Bed = Beds[0]->GetActorTransform();
        PillowView = FTransform(Bed.TransformRotation(PillowLook.Quaternion()), Bed.TransformPosition(PillowEyeOffset));
    }
    else
    {
        // A level designer can temporarily remove the shared furniture while testing the chapter.
        PillowView = FTransform(FRotator(38.f, BedStartView.Rotation.Yaw, -25.f),
            GetActorLocation() - GetActorForwardVector()*45.f - FVector(0,0,24));
        UE_LOG(LogTemp, Warning, TEXT("Bed %s has no visible furniture tagged %s"), *GetName(), *ReclineBedTag.ToString());
    }
    Player->Messenger->Close();
    Player->PhoneDocuments->Close();
    Player->GetCharacterMovement()->StopMovementImmediately();
    Player->DisableInput(PC);
    if (AHUD* HUD = PC->GetHUD())
    {
        bRestoreHUD = HUD->bShowHUD;
        HUD->bShowHUD = false;
    }
    BedRestSeconds = 0.f;
    PC->SetViewTarget(this);
    UE_LOG(LogTemp, Display, TEXT("KM_BED_RECLINE_START eyes=%s pillow=%s"),
        *BedStartView.Location.ToString(), *PillowView.GetLocation().ToString());
    return true;
}

void AKMQuestMapExit::CalcCamera(float Dt, FMinimalViewInfo& OutView)
{
    if (BedRestSeconds < 0.f)
    {
        Super::CalcCamera(Dt, OutView);
        return;
    }
    const float T = FMath::Clamp(BedRestSeconds/LieDownSeconds, 0.f, 1.f);
    const float PositionAlpha = FMath::SmoothStep(0.f, 1.f, T);
    // Sit onto the mattress before rolling the view up and back onto the pillow.
    const float TurnAlpha = FMath::SmoothStep(.16f, 1.f, T);
    OutView = BedStartView;
    OutView.Location = FMath::Lerp(BedStartView.Location, PillowView.GetLocation(), PositionAlpha);
    OutView.Rotation = FQuat::Slerp(BedStartView.Rotation.Quaternion(), PillowView.GetRotation(), TurnAlpha).Rotator();
}

void AKMQuestMapExit::TickBedRest(float Dt, AKMStoryMode& Mode)
{
    if (bTravelRequested) return;
    const float Previous = BedRestSeconds;
    BedRestSeconds += Dt;
    if (Previous < LieDownSeconds && BedRestSeconds >= LieDownSeconds)
        UE_LOG(LogTemp, Display, TEXT("KM_BED_RECLINED"));
    if (BedRestSeconds >= FadeStartsAt)
    {
        auto* PC = UGameplayStatics::GetPlayerController(this, 0);
        const float Fade = FMath::Clamp((BedRestSeconds-FadeStartsAt)/(BlackAt-FadeStartsAt), 0.f, 1.f);
        if (PC && PC->PlayerCameraManager)
            PC->PlayerCameraManager->SetManualCameraFade(Fade, FLinearColor::Black, false);
        if (Previous < FadeStartsAt) UE_LOG(LogTemp, Display, TEXT("KM_BED_FADE_START"));
        if (Previous < BlackAt && BedRestSeconds >= BlackAt) UE_LOG(LogTemp, Display, TEXT("KM_BED_FADE_BLACK"));
    }
    if (BedRestSeconds >= TravelAt) Travel(Mode);
}

void AKMQuestMapExit::EndPlay(const EEndPlayReason::Type Reason)
{
    // During travel the old world keeps its last frame black. Restore only if the exit itself was removed mid-scene.
    if (BedRestSeconds >= 0.f && (Reason == EEndPlayReason::Destroyed || Reason == EEndPlayReason::RemovedFromWorld))
    {
        APlayerController* PC = UGameplayStatics::GetPlayerController(this, 0);
        if (PC && PC->GetViewTarget() == this && PC->GetPawn())
        {
            PC->SetViewTarget(PC->GetPawn());
            PC->GetPawn()->EnableInput(PC);
            if (PC->PlayerCameraManager) PC->PlayerCameraManager->StopCameraFade();
            if (AHUD* HUD = PC->GetHUD()) HUD->bShowHUD = bRestoreHUD;
        }
    }
    Super::EndPlay(Reason);
}
