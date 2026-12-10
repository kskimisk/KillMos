#include "KMSundayShop.h"

#include "Camera/PlayerCameraManager.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "CollisionQueryParams.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/MeshComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/Light.h"
#include "Engine/Level.h"
#include "Engine/StaticMesh.h"
#include "Animation/SkeletalMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "KMStoryMode.h"
#include "KMNeighborhoodHours.h"
#include "KMSharedLayout.h"
#include "KMSundayHomeThresholdComponent.h"
#include "KMStoryCharacter.h"
#include "KMPhoneDocuments.h"
#include "KMStoryMessenger.h"
#include "Sound/AmbientSound.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    const FName ShopNight(TEXT("sun.shop.night"));
    constexpr float CatchRadius = 59.f;
    constexpr float ReturnLineSeconds = 2.15f;

    bool HasVisibleBody(const ASkeletalMeshActor* Actor)
    {
        if (!Actor || Actor->IsHidden()) return false;
        const USkeletalMeshComponent* Body = Actor->GetSkeletalMeshComponent();
        return Body->GetSkeletalMeshAsset() && Body->IsVisible();
    }

    void SetGoal(AKMStoryMode& Mode, const TCHAR* Key, const TCHAR* Fallback)
    {
        Mode.AuthoringObjectiveKey = FName(Key);
        Mode.AuthoringObjective = Fallback;
    }

    void Show(AActor* Actor, bool bShow)
    {
        if (Actor)
        {
            Actor->SetActorHiddenInGame(!bShow);
            Actor->SetActorEnableCollision(bShow);
        }
    }
}

AKMSundayShop::AKMSundayShop()
{
    PrimaryActorTick.bCanEverTick = true;
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Encounter"));
    ReturnDoor = CreateDefaultSubobject<UKMSundayHomeThresholdComponent>(TEXT("ReturnDoor"));
    ReturnDoor->SetupAttachment(RootComponent);
    StoreExposureBounds = CreateDefaultSubobject<UBoxComponent>(TEXT("StoreExposureBounds"));
    StoreExposureBounds->SetupAttachment(RootComponent);
    StoreExposureBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    StoreExposureBounds->SetGenerateOverlapEvents(false);
    StoreExposureBounds->SetCanEverAffectNavigation(false);
    StoreExposure = CreateDefaultSubobject<UPostProcessComponent>(TEXT("StoreExposure"));
    StoreExposure->SetupAttachment(StoreExposureBounds);
    StoreExposure->bUnbound = false;
    StoreExposure->bEnabled = false;
    StoreExposure->BlendRadius = 60.f;
    StoreExposure->Priority = 10.f;
    StoreExposure->Settings.bOverride_AutoExposureBias = true;
    StoreExposure->Settings.bOverride_BloomIntensity = true;
    StoreExposure->Settings.BloomIntensity = .12f;
    StoreExposure->Settings.bOverride_ColorGainHighlights = true;
    StoreExposure->Settings.ColorGainHighlights = FVector4(1.f, 1.f, 1.f, .82f);
    StoreExposure->Settings.bOverride_SceneColorTint = true;
    Prints = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("OlderFootprints"));
    CurrentPrints = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("LatestFootprints"));
    for (auto* Group : { Prints.Get(), CurrentPrints.Get() })
    {
        Group->SetupAttachment(RootComponent);
        Group->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Group->SetCanEverAffectNavigation(false);
        Group->SetCastShadow(false);
        Group->SetNumCustomDataFloats(1);
    }
    // The clerk's barcode scanner: a thin beam and the dot where it lands.
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cylinder(TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sphere(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    ScannerBeam = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ScannerBeam"));
    ScannerDot = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("ScannerDot"));
    ScannerBeam->SetStaticMesh(Cylinder.Object);
    ScannerDot->SetStaticMesh(Sphere.Object);
    for (auto* Part : { ScannerBeam.Get(), ScannerDot.Get() })
    {
        Part->SetupAttachment(RootComponent);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetUsingAbsoluteLocation(true);
        Part->SetUsingAbsoluteRotation(true);
        Part->SetUsingAbsoluteScale(true);
        Part->SetVisibility(false);
    }
}

void AKMSundayShop::BeginPlay()
{
    Super::BeginPlay();
    UStaticMesh* Tread = PrintMesh;
    // Early saved placements used a scaled engine sphere for each toe and heel.
    if (!Tread || Tread->GetPathName() == TEXT("/Engine/BasicShapes/Sphere.Sphere"))
        Tread = ReturnDoor->GetStaticMesh();
    for (auto* Group : { Prints.Get(), CurrentPrints.Get() })
    {
        Group->SetStaticMesh(Tread);
        Group->SetMaterial(0, PrintMaterial);
    }
    if (LatestPrintMaterial) CurrentPrints->SetMaterial(0, LatestPrintMaterial);
    // Blend out through the inside of the shop door so the street retains its own exposure.
    const float ThresholdInset = StoreExposure->BlendRadius;
    const float Depth = FMath::Max(1.f, StoreSize.Y - ThresholdInset);
    StoreExposureBounds->SetBoxExtent(FVector(StoreSize.X * .5f, Depth * .5f, 180.f));
    StoreExposureBounds->SetWorldLocation(StoreEntry + FVector(0.f, (-ThresholdInset - Depth * .5f) * StoreOut(), 130.f));
    for (const auto& Sound : DayAmbience)
        OriginalAmbienceVolumes.Add(Sound ? Sound->GetAudioComponent()->VolumeMultiplier : 0.f);
    Show(Toothbrush, false);
    if (Toothbrush) BrushOnShelf = Toothbrush->GetActorTransform();
    Show(SinkToothbrush, false);
    Show(FaceBox, false);
    Show(FaceArt, false);
    for (AActor* Packaging : {FaceBox.Get(), FaceArt.Get()})
        if (Packaging)
        {
            TInlineComponentArray<UMeshComponent*> Meshes(Packaging);
            for (auto* Mesh : Meshes) Mesh->PrecachePSOs();
        }
    Show(NightClerk, false);
    if (NightClerkLight) NightClerkLight->GetLightComponent()->SetVisibility(false);
    if (EntranceVisitor)
    {
        // Older maps used this actor's body. Only its authored position is needed.
        Show(EntranceVisitor, false);
        USkeletalMeshComponent* Mesh = EntranceVisitor->GetSkeletalMeshComponent();
        Mesh->SetVisibility(false, true);
        Mesh->SetCastShadow(false);
        Mesh->SetComponentTickEnabled(false);
    }
    Show(NightSky, false);
    if (NeutralMoon) NeutralMoon->GetLightComponent()->SetVisibility(false);
    for (const auto& Shadow : MoonShadows)
        Show(Shadow, false);
    for (TActorIterator<AKMSundayShopInteraction> It(GetWorld()); It; ++It)
    {
        if (It->Encounter != this || It->ShopAction != EKMSundayShopAction::Pay) continue;
        PayPoint = *It;
        break;
    }
    if (ClerkBeamMaterial)
    {
        ScannerBeam->SetMaterial(0, ClerkBeamMaterial);
        ScannerDot->SetMaterial(0, ClerkBeamMaterial);
    }
    if (NightClerk)
    {
        ClerkOriginalRotation = NightClerk->GetActorRotation();
        // The clerk's resting gaze is across the counter, toward the paying shopper.
        const FVector ToCounter = PayPoint.IsValid()
            ? (PayPoint->GetActorLocation() - NightClerk->GetActorLocation()).GetSafeNormal2D()
            : (StoreEntry - NightClerk->GetActorLocation()).GetSafeNormal2D();
        ClerkBaseYaw = ToCounter.Rotation().Yaw;
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_CLERK at=%s yaw=%.1f gaze_yaw=%.1f pay=%s"),
            *NightClerk->GetActorLocation().ToCompactString(), ClerkOriginalRotation.Yaw, ClerkBaseYaw,
            PayPoint.IsValid() ? *PayPoint->GetActorLocation().ToCompactString() : TEXT("none"));
    }
}

void AKMSundayShop::ResetClerk()
{
    bSaidRobot = false;
    bClerkSeesPlayer = false;
    bVisitorGuarding = false;
    ClerkYawOffset = 0.f;
    ClerkAlertLeft = 0.f;
    ClerkSweepDirection = 1.f;
    ClerkLastSawAt = -100.0;
    SearchArrivedAt = -1.0;
    NextClerkBellAt = 0.0;
    ScannerBeam->SetVisibility(false);
    ScannerDot->SetVisibility(false);
    if (NightClerk) NightClerk->SetActorRotation(ClerkOriginalRotation);
}

void AKMSundayShop::ClerkTakesBrush()
{
    bCarryingBrush = false;
    if (!Toothbrush || !NightClerk) return;
    // The scan goes through, but the clerk keeps the toothbrush in its hand.
    const FRotator Gaze(0.f, ClerkBaseYaw, 0.f);
    Toothbrush->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
    Toothbrush->SetActorLocationAndRotation(NightClerk->GetActorLocation() + Gaze.RotateVector(ClerkHoldOffset),
        FRotator(0.f, ClerkBaseYaw + 90.f, 72.f));
    Toothbrush->SetActorEnableCollision(false);
    Toothbrush->SetActorHiddenInGame(false);
    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_BRUSH_TAKEN at=%s"), *Toothbrush->GetActorLocation().ToCompactString());
}

FVector AKMSundayShop::ScannerDirection() const
{
    return FRotator(0.f, ClerkBaseYaw + ClerkYawOffset, 0.f).Vector();
}

FVector AKMSundayShop::ScannerOrigin() const
{
    if (!NightClerk) return GetActorLocation();
    // The scanner is held in front of the clerk at chest height.
    FVector Origin = NightClerk->GetActorLocation() + ScannerDirection() * ClerkHoldOffset.X;
    Origin.Z = StoreEntry.Z + ClerkBeamHeight;
    return Origin;
}

bool AKMSundayShop::ClerkCanSee(const APawn& Player) const
{
    if (!NightClerk) return false;
    const FVector Origin = ScannerOrigin();
    // The shopper's chest, at the same height the beam travels.
    const FVector Target(Player.GetActorLocation().X, Player.GetActorLocation().Y, Origin.Z);
    const FVector ToPlayer = Target - Origin;
    if (ToPlayer.SizeSquared2D() > FMath::Square(ClerkSightRange)) return false;
    if (FMath::Abs(FMath::FindDeltaAngleDegrees(ClerkBaseYaw + ClerkYawOffset, ToPlayer.Rotation().Yaw)) > ClerkSightHalfAngle)
        return false;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SundayClerkSight), false, &Player);
    Query.AddIgnoredActor(NightClerk);
    Query.AddIgnoredActor(this);
    if (Toothbrush) Query.AddIgnoredActor(Toothbrush);
    // Shelves stop the beam on either channel; low freezers below the beam do not.
    return !GetWorld()->LineTraceTestByChannel(Origin, Target, ECC_Visibility, Query)
        && !GetWorld()->LineTraceTestByChannel(Origin, Target, ECC_Pawn, Query);
}

void AKMSundayShop::UpdateScannerBeam(const APawn& Player, bool bVisible)
{
    ScannerBeam->SetVisibility(bVisible);
    ScannerDot->SetVisibility(bVisible);
    if (!bVisible || !NightClerk) return;
    const FVector Origin = ScannerOrigin();
    const FVector Direction = ScannerDirection();
    FVector End = Origin + Direction * ClerkSightRange;
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SundayScannerBeam), false, this);
    Query.AddIgnoredActor(NightClerk);
    if (Toothbrush) Query.AddIgnoredActor(Toothbrush);
    // The beam stops on whatever it touches, including the shopper.
    if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, End, ECC_Visibility, Query)) End = Hit.ImpactPoint;
    else if (GetWorld()->LineTraceSingleByChannel(Hit, Origin, End, ECC_Pawn, Query)) End = Hit.ImpactPoint;
    const float Length = FMath::Max(1.f, FVector::Dist(Origin, End));
    ScannerBeam->SetWorldLocationAndRotation((Origin + End) * .5f, FRotationMatrix::MakeFromZ(Direction).Rotator());
    ScannerBeam->SetWorldScale3D(FVector(ClerkBeamWidth / 100.f, ClerkBeamWidth / 100.f, Length / 100.f));
    ScannerDot->SetWorldLocation(End - Direction * 1.5f);
    ScannerDot->SetWorldScale3D(FVector(ClerkBeamWidth * 4.f / 100.f));
}

void AKMSundayShop::UpdateClerkWatch(const APawn& Player, AKMStoryMode& Mode, float DeltaSeconds)
{
    if (!NightClerk) return;
    const double Now = GetWorld()->GetTimeSeconds();
    const bool bSees = ClerkCanSee(Player);
    if (bSees) ClerkLastSawAt = Now;
    if (bSees)
    {
        // Locked on: the beam follows the shopper with a lag.
        const float Wanted = FMath::Clamp(FMath::FindDeltaAngleDegrees(ClerkBaseYaw,
            (Player.GetActorLocation() - ScannerOrigin()).Rotation().Yaw), -ClerkMaxTurn, ClerkMaxTurn);
        ClerkYawOffset += FMath::Clamp(Wanted - ClerkYawOffset, -ClerkTurnSpeed * DeltaSeconds, ClerkTurnSpeed * DeltaSeconds);
    }
    else if (Now - ClerkLastSawAt > ClerkLoseSightHold)
    {
        // Nobody in the beam: sweep the store like a searchlight.
        ClerkYawOffset += ClerkSweepDirection * ClerkSweepSpeed * DeltaSeconds;
        if (ClerkYawOffset > ClerkSweepHalfAngle) { ClerkYawOffset = ClerkSweepHalfAngle; ClerkSweepDirection = -1.f; }
        if (ClerkYawOffset < -ClerkSweepHalfAngle) { ClerkYawOffset = -ClerkSweepHalfAngle; ClerkSweepDirection = 1.f; }
    }
    NightClerk->SetActorRotation(ClerkOriginalRotation + FRotator(0.f, ClerkYawOffset, 0.f));
    UpdateScannerBeam(Player, true);
    ClerkAlertLeft = FMath::Max(0.f, ClerkAlertLeft - DeltaSeconds);

    if (bSees != bClerkSeesPlayer)
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_CLERK_SIGHT visible=%d turn=%.1f"), bSees, ClerkYawOffset);
    bClerkSeesPlayer = bSees;
    if (!bSees || Now < NextClerkBellAt) return;

    // Each beep marks the shopper; the eyeless visitor walks to that mark.
    NextClerkBellAt = Now + ClerkBellInterval;
    ClerkAlertLeft = ClerkAlertSeconds;
    LastKnownPosition = FVector(Player.GetActorLocation().X, Player.GetActorLocation().Y, CustomerLocation.Z);
    LastSeenDirection = (LastKnownPosition - CustomerLocation).GetSafeNormal2D();
    bSearchingAisle = false;
    bVisitorGuarding = false;
    SearchArrivedAt = -1.0;
    RepathIn = 0.f;
    if (USoundBase* Beep = ClerkScanSound ? ClerkScanSound.Get() : ScanSound.Get())
        UGameplayStatics::PlaySoundAtLocation(this, Beep, ScannerOrigin(), .85f);
    Mode.QuestFlow->AddFact(TEXT("sun.shop.clerk.bells"), 1);
    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_CLERK_BELL player=%s visitor=%s"),
        *LastKnownPosition.ToCompactString(), *CustomerLocation.ToCompactString());
}

void AKMSundayShop::ChangePhase(EPhase Next)
{
    Phase = Next;
    PhaseSeconds = 0.f;
}

bool AKMSundayShop::CanUse(EKMSundayShopAction Action) const
{
    switch (Action)
    {
    case EKMSundayShopAction::Rest: return Phase == EPhase::Day;
    case EKMSundayShopAction::PickUp: return Phase == EPhase::Shopping && !bCarryingBrush;
    case EKMSundayShopAction::Pay: return Phase == EPhase::Shopping && bCarryingBrush;
    // The clerk keeps the toothbrush, so the shopper comes home without one.
    case EKMSundayShopAction::PutAway: return false;
    }
    return false;
}

bool AKMSundayShop::Use(EKMSundayShopAction Action, AKMStoryMode& Mode)
{
    if (!CanUse(Action)) return false;
    switch (Action)
    {
    case EKMSundayShopAction::Rest:
        if (!WakePoint || !Mode.QuestFlow) return false;
        ChangePhase(EPhase::FallingAsleep);
        if (auto* Controller = GetWorld()->GetFirstPlayerController()) LockInput(*Controller, true);
        Mode.PlayCue(TEXT("Bed"), WakePoint->GetActorLocation(), .22f);
        break;
    case EKMSundayShopAction::PickUp:
        QueueBrushFound();
        bCarryingBrush = true;
        if (auto* Character = Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this, 0)); Character && Toothbrush)
        {
            Toothbrush->AttachToComponent(Character->Camera, FAttachmentTransformRules::KeepWorldTransform);
            Toothbrush->SetActorRelativeLocation(FVector(42, 16, -12));
            Toothbrush->SetActorRelativeRotation(FRotator(47, -65, 0));
            Toothbrush->SetActorEnableCollision(false);
        }
        SetGoal(Mode, TEXT("week35.shop.pay.goal"), TEXT("칫솔을 셀프 계산대에서 계산하자."));
        Mode.QuestFlow->SetFact(TEXT("sun.shop.brush"), 1);
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_PICKUP"));
        break;
    case EKMSundayShopAction::Pay:
        QueueCounterGreeting();
        ChangePhase(EPhase::Paid);
        if (auto* Controller = GetWorld()->GetFirstPlayerController()) LockInput(*Controller, true);
        // The scanner tells the visitor where the sound came from, even behind a shelf.
        if (const APawn* Shopper = UGameplayStatics::GetPlayerPawn(this, 0))
        {
            LastKnownPosition = Shopper->GetActorLocation();
            LastKnownPosition.Z = StoreEntry.Z + 1.f;
        }
        break;
    case EKMSundayShopAction::PutAway:
        ChangePhase(EPhase::BrushPlaced);
        bCarryingBrush = false;
        Show(Toothbrush, false);
        Show(SinkToothbrush, true);
        Mode.AuthoringObjectiveKey = NAME_None;
        Mode.AuthoringObjective.Reset();
        Mode.SayStoryText(TEXT("week35.shop.nightmare"), TEXT("도윤: 악몽인가."), ReturnLineSeconds);
        Mode.QuestFlow->SetFact(TEXT("sun.shop.placed"), 1);
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_PLACED"));
        break;
    }
    return true;
}

void AKMSundayShop::SetNightStreetLights()
{
    TArray<AActor*> CurbLights;
    UGameplayStatics::GetAllActorsOfClassWithTag(this, ALight::StaticClass(), TEXT("Hillside.QuestStreetlight"), CurbLights);
    for (const auto& Lamp : StreetLights)
    {
        if (!Lamp) continue;
        ALight* Fixture = Lamp.Get();
        if (const auto* Binding = Lamp->FindComponentByClass<UKMSharedPlacementComponent>())
        {
            for (AActor* Candidate : CurbLights)
                if (Candidate->ActorHasTag(Binding->SourceId))
                {
                    Fixture = CastChecked<ALight>(Candidate);
                    Lamp->GetLightComponent()->SetVisibility(false);
                    break;
                }
        }
        // The shared neighborhood clock owns these lamps, including the 21:18 shop scene.
        if (Fixture->ActorHasTag(TEXT("Hillside.ScheduledStreetlight"))) continue;
        Fixture->SetActorHiddenInGame(false);
        Fixture->GetLightComponent()->SetVisibility(true);
        Fixture->GetLightComponent()->SetLightColor(StreetRed, false);
        if (Fixture != Lamp.Get() && FParse::Param(FCommandLine::Get(), TEXT("KMReviewDoorAudit")))
        {
            const auto* Light = Fixture->GetLightComponent();
            UE_LOG(LogTemp, Display, TEXT("KM_HILLSIDE_EVENT_LAMP fixture=%s location=%s original_visible=%d physical_visible=%d intensity=%.1f color=%s"),
                *Fixture->GetActorNameOrLabel(), *Fixture->GetActorLocation().ToString(),
                Lamp->GetLightComponent()->IsVisible(), Light->IsVisible(), Light->Intensity, *Light->GetLightColor().ToString());
        }
    }
}

void AKMSundayShop::OnNightLevelAdded(ULevel* AddedLevel, UWorld* World)
{
    if (!AddedLevel || World != GetWorld()) return;
    for (AActor* Actor : AddedLevel->Actors)
        if (Actor && Actor->ActorHasTag(TEXT("Hillside.QuestStreetlight")))
        {
            SetNightStreetLights();
            return;
        }
}

void AKMSundayShop::ShowNight()
{
    for (const auto& Lamp : DayLights)
        if (Lamp) Lamp->GetLightComponent()->SetVisibility(false);
    SetNightStreetLights();
    if (!NightLevelAdded.IsValid())
        NightLevelAdded = FWorldDelegates::LevelAddedToWorld.AddUObject(this, &AKMSundayShop::OnNightLevelAdded);
    for (int32 Index = 0; Index < DayAmbience.Num(); ++Index)
        if (auto* Sound = DayAmbience[Index].Get())
            Sound->GetAudioComponent()->SetVolumeMultiplier(OriginalAmbienceVolumes[Index] * .24f);
    Show(DayClerk, false);
    TArray<AActor*> SharedClerks;
    UGameplayStatics::GetAllActorsWithTag(this, TEXT("SundayShopDayClerk"), SharedClerks);
    for (auto* Clerk : SharedClerks) Show(Clerk, false);
    if (NightClerk) NightClerk->SetActorHiddenInGame(false);
    if (NightClerkLight) NightClerkLight->GetLightComponent()->SetVisibility(true);
    if (NightSky) NightSky->SetActorHiddenInGame(false);
    if (NeutralMoon) NeutralMoon->GetLightComponent()->SetVisibility(true);
    for (const auto& Shadow : MoonShadows)
        if (Shadow) Shadow->SetActorHiddenInGame(false);
}

void AKMSundayShop::ResetAttempt(AKMStoryMode& Mode, bool bRetry)
{
    ChangePhase(EPhase::Shopping);
    bCarryingBrush = false;
    bCommentedAtDoor = false;
    bCommentedInside = false;
    bFoundBrush = false;
    bAddressedCounter = false;
    bOutsideChase = false;
    bDoorPatrol = false;
    bCaughtLeavingRefuge = false;
    bCaughtByGuest = false;
    PatrolIndex = 0;
    ResetClerk();
    PendingLines.Reset();
    bHasSight = false;
    bSearchingAisle = false;
    bParcelViewActive = false;
    RepathIn = 0.f;
    ClearFootprints();
    Show(FaceBox, false);
    Show(FaceArt, false);
    PlaceVisitorAtEntrance();
    if (Toothbrush)
    {
        Toothbrush->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
        Toothbrush->SetActorTransform(BrushOnShelf);
    }
    Show(Toothbrush, true);
    if (HomeDoor) HomeDoor->SetDoorState(false, true);
    SetStoreLighting(false);
    Mode.QuestFlow->SetFact(ShopNight, 1);
    // Hours pass during the first nap, even if the player left Sujin mid-walk.
    if (!bRetry && Mode.QuestFlow->IsQuestActive(TEXT("a.tour.sujin.leave")))
        Mode.QuestFlow->SetFact(TEXT("rev3.opening.sujin.left"), 1);
    Mode.QuestFlow->SetFact(TEXT("sun.shop.brush"), 0);
    Mode.QuestFlow->SetFact(TEXT("sun.shop.paid"), 0);
    Mode.QuestFlow->SetFact(TEXT("sun.shop.chasing"), 0);
    Mode.QuestFlow->SetFact(TEXT("sun.shop.outside"), 0);
    Mode.QuestFlow->SetFact(TEXT("sun.shop.escaped"), 0);
    Mode.QuestFlow->SetFact(TEXT("sun.shop.door.closed"), 0);
    if (bRetry) Mode.QuestFlow->AddFact(TEXT("sun.shop.retries"), 1);
    SetGoal(Mode, TEXT("week35.shop.buy.goal"), TEXT("편의점에서 칫솔을 사자."));
    Mode.SayStoryText(bRetry ? TEXT("week35.shop.dream") : TEXT("week35.shop.no_toothbrush"),
        bRetry ? TEXT("도윤: 무슨 꿈을 꾼 거지?") : TEXT("도윤: 칫솔을 안 가져왔네."), 3.f);
    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_WAKE 21:18 retry=%d"), bRetry);
}

void AKMSundayShop::SetStoreLighting(bool bPursuit)
{
    StoreExposure->Settings.AutoExposureBias = bPursuit ? PursuitExposureBias : ShoppingExposureBias;
    StoreExposure->Settings.SceneColorTint = bPursuit ? FLinearColor(1.f, .82f, .76f) : FLinearColor::White;
    StoreExposure->bEnabled = true;
    for (const ALight* Lamp : StoreLights)
        if (Lamp) Lamp->GetLightComponent()->SetVisibility(false);
    for (TActorIterator<AKMNeighborhoodHours> Hours(GetWorld()); Hours; ++Hours)
        Hours->SetSundayShopLighting(bPursuit);
    if (NightClerkLight)
        NightClerkLight->GetLightComponent()->SetLightColor(
            bPursuit ? FLinearColor(1.f, .56f, .45f) : FLinearColor(.88f, .95f, 1.f));
    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_LIGHTING pursuit=%d exposure_ev=%.2f fixtures=%d"),
        bPursuit, StoreExposure->Settings.AutoExposureBias, StoreLights.Num());
}

void AKMSundayShop::PlaceVisitorAtEntrance()
{
    CustomerLocation = EntranceVisitor ? EntranceVisitor->GetActorLocation() : StoreEntry;
    CustomerLocation.Z = StoreEntry.Z + 1.f;
    CustomerFacing = (StoreEntry - CustomerLocation).GetSafeNormal2D();
    LastFootstep = CustomerLocation;
}

void AKMSundayShop::CatchPlayer(APlayerController& Controller, const TCHAR* Stage)
{
    if (auto* Character = Cast<AKMStoryCharacter>(Controller.GetPawn()))
    {
        Character->PhoneDocuments->Close();
        Character->Messenger->Close();
    }
    ChangePhase(EPhase::Caught);
    ScannerBeam->SetVisibility(false);
    ScannerDot->SetVisibility(false);
    LockInput(Controller, true);
    RevealBox();
    if (auto* Mode = GetWorld()->GetAuthGameMode<AKMStoryMode>())
        Mode->QuestFlow->AddFact(TEXT("sun.shop.caught"), 1);
    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_CAUGHT stage=%s"), Stage);
}

void AKMSundayShop::CatchByGuest(APlayerController& Controller)
{
    if (Phase != EPhase::Shopping) return;
    bCaughtByGuest = true;
    CatchPlayer(Controller, TEXT("night guest"));
}

UStaticMesh* AKMSundayShop::GuestPrintMesh() const { return PrintMesh; }
// Guests use the fresh (red) print so they read under the red street lights.
UMaterialInterface* AKMSundayShop::GuestPrintMaterial() const { return LatestPrintMaterial ? LatestPrintMaterial : PrintMaterial; }
USoundBase* AKMSundayShop::GuestCheckoutSound() const { return ScanSound; }

void AKMSundayShop::LockInput(APlayerController& Controller, bool bLock)
{
    if (bInputLocked == bLock) return;
    bInputLocked = bLock;
    Controller.SetIgnoreMoveInput(bLock);
    Controller.SetIgnoreLookInput(bLock);
    if (auto* Character = Cast<ACharacter>(Controller.GetPawn()))
        Character->GetCharacterMovement()->StopMovementImmediately();
}

void AKMSundayShop::EndPlay(const EEndPlayReason::Type Reason)
{
    FWorldDelegates::LevelAddedToWorld.Remove(NightLevelAdded);
    if (GetWorld())
        if (auto* Controller = GetWorld()->GetFirstPlayerController())
            LockInput(*Controller, false);
    Super::EndPlay(Reason);
}

void AKMSundayShop::RevealBox()
{
    if (FaceBox) FaceBox->SetActorHiddenInGame(false);
    if (FaceArt) FaceArt->SetActorHiddenInGame(false);
    if (auto* Mode = GetWorld()->GetAuthGameMode<AKMStoryMode>())
    {
        const TCHAR* const Takes[] = {TEXT("Packing01"), TEXT("Packing02"), TEXT("Packing03")};
        Mode->PlayCue(Takes[PackingTake], FaceBox ? FaceBox->GetActorLocation() : GetActorLocation(), .66f, true);
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_PACKING take=%d"), PackingTake + 1);
        PackingTake = (PackingTake + 1) % UE_ARRAY_COUNT(Takes);
    }
}

void AKMSundayShop::ClearFootprints()
{
    PrintedSteps = 0;
    NextFootstepSoundAt = 0.0;
    Prints->ClearInstances();
    CurrentPrints->ClearInstances();
}

void AKMSundayShop::LeaveFootstep(AKMStoryMode& Mode, const FVector& At, const FVector& Direction, float Volume)
{
    // A single fresh tread at the hazard's leading edge shows both position and heading.
    const float Side = (PrintedSteps % 2 == 0) ? -1.f : 1.f;
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Direction);
    FVector Foot = At + Side * 8.5f * Across;
    FHitResult Floor;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SundayShopFoot), false, this);
    Query.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this, 0));
    if (GetWorld()->LineTraceSingleByChannel(Floor, Foot + FVector(0,0,18.f), Foot - FVector(0,0,30.f),
        ECC_Visibility, Query))
        Foot.Z = Floor.ImpactPoint.Z + .18f;
    const FTransform Stamp(Direction.Rotation() + FRotator(0, Side * 5.f, 0), Foot, FVector(1.18f, Side * 1.22f, 1.f));
    const auto Exterior = [this](const FVector& Location) { return (Location.Y - StoreEntry.Y) * StoreOut() >= 0.0 ? 1.f : 0.f; };
    FTransform Previous;
    if (CurrentPrints->GetInstanceTransform(0, Previous, true))
    {
        constexpr int32 TrailLimit = 48;
        int32 TrailIndex;
        if (Prints->GetInstanceCount() < TrailLimit)
            TrailIndex = Prints->AddInstance(Previous, true);
        else
        {
            TrailIndex = (PrintedSteps - 1) % TrailLimit;
            Prints->UpdateInstanceTransform(TrailIndex, Previous, true, false, true);
        }
        Prints->SetCustomDataValue(TrailIndex, 0, Exterior(Previous.GetLocation()), true);
        CurrentPrints->UpdateInstanceTransform(0, Stamp, true, false, true);
    }
    else
        CurrentPrints->AddInstance(Stamp, true);
    CurrentPrints->SetCustomDataValue(0, 0, Exterior(Foot), true);
    ++PrintedSteps;
    LastFootstep = At;
    const double Now = GetWorld()->GetTimeSeconds();
    if (Now >= NextFootstepSoundAt)
    {
        Mode.PlayCue(TEXT("ShopStep"), Foot + FVector(0,0,12.f), Volume * .64f);
        NextFootstepSoundAt = Now + .16;
    }
    if (PrintedSteps <= 7)
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_TREAD number=%d floor=%s fresh=%d older=%d body=%d clerk=%d"),
            PrintedSteps, *Foot.ToCompactString(), CurrentPrints->GetInstanceCount(), Prints->GetInstanceCount(),
            HasVisibleBody(EntranceVisitor), HasVisibleBody(Cast<ASkeletalMeshActor>(NightClerk)));
}

bool AKMSundayShop::ClearChaseSegment(const FVector& Start, const FVector& End, const APawn& Player) const
{
    const FVector BodyHeight(0, 0, 51);
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SundayShopChase), false, &Player);
    return !GetWorld()->SweepTestByChannel(Start + BodyHeight, End + BodyHeight, FQuat::Identity,
        ECC_Pawn, FCollisionShape::MakeSphere(24.f), Query);
}

void AKMSundayShop::UpdatePursuitTarget(const APawn& Player, const FVector& PlayerFloor)
{
    const FVector ToPlayer = (PlayerFloor - CustomerLocation).GetSafeNormal2D();
    const FVector EyeHeight(0, 0, 119);
    // An eyeless visitor only knows what the scanner marked.
    const bool bVisible = !bVisitorIsBlind && FVector::DotProduct(ToPlayer, CustomerFacing) > .12f
        && ClearChaseSegment(CustomerLocation, PlayerFloor, Player)
        && !GetWorld()->LineTraceTestByChannel(CustomerLocation + EyeHeight, PlayerFloor + EyeHeight,
            ECC_Visibility, FCollisionQueryParams(SCENE_QUERY_STAT(SundayShopSight), false, &Player));
    if (bVisible)
    {
        const FVector SeenMovement = PlayerFloor - LastKnownPosition;
        if (bHasSight && SeenMovement.SizeSquared2D() > 16.f)
            LastSeenDirection = SeenMovement.GetSafeNormal2D();
        else if (!bHasSight)
            LastSeenDirection = ToPlayer;
        LastKnownPosition = PlayerFloor;
        bSearchingAisle = false;
    }
    if (bHasSight != bVisible)
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_SIGHT visible=%d last_known=%s"), bVisible, *LastKnownPosition.ToCompactString());
    bHasSight = bVisible;

    // At the last sighting, search in the direction the player was actually seen moving.
    if (!bHasSight && !bSearchingAisle && FVector::DistSquared2D(CustomerLocation, LastKnownPosition) < FMath::Square(28.f))
    {
        bSearchingAisle = true;
        AisleSearchEnd = CustomerLocation;
        for (int32 Step = 1; Step <= 5; ++Step)
        {
            const FVector Next = CustomerLocation + LastSeenDirection * (Step * 44.f);
            if (!ClearChaseSegment(AisleSearchEnd, Next, Player)) break;
            AisleSearchEnd = Next;
        }
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_AISLE_SEARCH end=%s"), *AisleSearchEnd.ToCompactString());
    }
    if (bVisitorGuarding)
    {
        // Lost the shopper: go back and stand inside the entrance.
        const FVector Guard = FootstepPath.IsValidIndex(1) ? FootstepPath[1] : StoreEntry + FVector(0, -180 * StoreOut(), 1);
        ChaseTarget = FindChaseTarget(Guard, Player);
        if (FVector::DistSquared2D(CustomerLocation, Guard) < FMath::Square(14.f))
            CustomerFacing = (FVector(StoreEntry.X, StoreEntry.Y - StoreSize.Y * .5f * StoreOut(), Guard.Z) - Guard).GetSafeNormal2D()
                .RotateAngleAxis(40.f * FMath::Sin(PhaseSeconds * .9f), FVector::UpVector);
        return;
    }
    ChaseTarget = FindChaseTarget(bSearchingAisle ? AisleSearchEnd : LastKnownPosition, Player);
    if (bSearchingAisle && FVector::DistSquared2D(CustomerLocation, AisleSearchEnd) < FMath::Square(12.f))
    {
        CustomerFacing = LastSeenDirection.RotateAngleAxis(56.f * FMath::Sin(PhaseSeconds * 1.6f), FVector::UpVector);
        const double Now = GetWorld()->GetTimeSeconds();
        if (SearchArrivedAt < 0.0) SearchArrivedAt = Now;
        else if (Now - SearchArrivedAt > VisitorIdleBeforeGuard)
        {
            bVisitorGuarding = true;
            UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_VISITOR_GUARDS_DOOR searched=%s"), *AisleSearchEnd.ToCompactString());
        }
    }
}

void AKMSundayShop::BuildChaseGraph(const APawn& Player)
{
    // Store corners surround the shelves. Cache traversable links when the chase starts.
    PursuitCorners = ChaseCorners;
    const FVector Front = StoreEntry + FVector(0, 210 * StoreOut(), 1);
    const FVector Approach = ReturnDoor->PatrolPoint(0) - FVector(0, 75, 0);
    PursuitCorners.Append({
        StoreEntry + FVector(0, -77 * StoreOut(), 1), StoreEntry + FVector(0, 67 * StoreOut(), 1), Front,
        FVector(Front.X, Approach.Y, Front.Z), FVector(Approach.X, Front.Y, Front.Z), Approach
    });
    const int32 Count = PursuitCorners.Num();
    CornerDistances.SetNum(Count);
    for (int32 From = 0; From < Count; ++From)
    {
        CornerDistances[From].Init(BIG_NUMBER, Count);
        CornerDistances[From][From] = 0.f;
        for (int32 To = 0; To < From; ++To)
        {
            if (!ClearChaseSegment(PursuitCorners[From], PursuitCorners[To], Player)) continue;
            const float Distance = FVector::Dist2D(PursuitCorners[From], PursuitCorners[To]);
            CornerDistances[From][To] = Distance;
            CornerDistances[To][From] = Distance;
        }
    }
    for (int32 Via = 0; Via < Count; ++Via)
        for (int32 From = 0; From < Count; ++From)
            for (int32 To = 0; To < Count; ++To)
                CornerDistances[From][To] = FMath::Min(CornerDistances[From][To],
                    CornerDistances[From][Via] + CornerDistances[Via][To]);
}

FVector AKMSundayShop::FindChaseTarget(const FVector& Destination, const APawn& Player) const
{
    if (ClearChaseSegment(CustomerLocation, Destination, Player)) return Destination;
    float BestDistance = BIG_NUMBER;
    FVector Best = CustomerLocation;
    for (int32 From = 0; From < PursuitCorners.Num(); ++From)
    {
        if (FVector::DistSquared2D(CustomerLocation, PursuitCorners[From]) < FMath::Square(12.f)) continue;
        if (!ClearChaseSegment(CustomerLocation, PursuitCorners[From], Player)) continue;
        for (int32 To = 0; To < PursuitCorners.Num(); ++To)
        {
            const FVector FromCorner = PursuitCorners[From];
            const FVector ToCorner = PursuitCorners[To];
            const float Distance = FVector::Dist2D(CustomerLocation, FromCorner)
                + CornerDistances[From][To] + FVector::Dist2D(ToCorner, Destination);
            if (Distance >= BestDistance || !ClearChaseSegment(ToCorner, Destination, Player)) continue;
            BestDistance = Distance;
            Best = FromCorner;
        }
    }
    return Best;
}

void AKMSundayShop::QueueBrushFound()
{
    if (bFoundBrush) return;
    bFoundBrush = true;
    PendingLines.Add({TEXT("week35.shop.found"), TEXT("찾았다"), .9f});
}

void AKMSundayShop::QueueCounterGreeting()
{
    if (bAddressedCounter) return;
    bAddressedCounter = true;
    PendingLines.Add({TEXT("week35.shop.counter"), TEXT("여기요."), 1.05f});
}

void AKMSundayShop::ShowPendingLine(AKMStoryMode& Mode)
{
    if (PendingLines.IsEmpty() || GetWorld()->GetTimeSeconds() < Mode.SubtitleUntil) return;
    const FShopLine Line = PendingLines[0];
    PendingLines.RemoveAt(0);
    Mode.SayStoryText(Line.Key, Line.Fallback, Line.Duration);
    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_LINE key=%s text=%s"), Line.Key, *Mode.Subtitle);
}

void AKMSundayShop::UpdateShopping(const APawn& Player, const AKMStoryMode& Mode)
{
    const FVector Position = Player.GetActorLocation();
    const double Depth = (StoreEntry.Y - Position.Y) * StoreOut();
    const double Across = FMath::Abs(Position.X - StoreEntry.X);
    const bool bInStore = Depth > 24.0 && Depth < StoreSize.Y && Across < StoreSize.X * .5f;
    // Morgan said the shop is unattended at night; someone is standing at the counter.
    if (!bCommentedAtDoor && NightClerk && (bInStore || (Depth >= -235.0 && Depth <= 24.0 && Across < 160.0)))
    {
        bool bSeesClerk = false;
        if (const auto* Viewer = Cast<AKMStoryCharacter>(&Player))
        {
            const FVector Eye = Viewer->Camera->GetComponentLocation();
            const FVector ToClerk = NightClerk->GetActorLocation() + FVector(0, 0, ClerkEyeHeight * .8f) - Eye;
            FCollisionQueryParams Query(SCENE_QUERY_STAT(SundayShopperSeesClerk), false, &Player);
            Query.AddIgnoredActor(NightClerk);
            bSeesClerk = ToClerk.SizeSquared() < FMath::Square(1400.f)
                && FVector::DotProduct(ToClerk.GetSafeNormal(), Viewer->Camera->GetForwardVector()) > .86f
                && !GetWorld()->LineTraceTestByChannel(Eye, Eye + ToClerk, ECC_Visibility, Query);
        }
        if (bSeesClerk || (bInStore && bCommentedInside && PhaseSeconds > 0.f && Depth > 260.0))
        {
            bCommentedAtDoor = true;
            PendingLines.Add({TEXT("week35.shop.clerk_seen"), TEXT("뭐야, 사람이 있는데?"), 1.6f});
            UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_CLERK_NOTICED looked=%d"), bSeesClerk);
        }
    }
    if (bInStore && !bCommentedInside)
    {
        bCommentedInside = true;
        UGameplayStatics::PlaySoundAtLocation(this, EntryChime, StoreEntry, .75f);
        PendingLines.Add({TEXT("week35.shop.search"), TEXT("칫솔이~ 어딨더라아~"), 1.65f});
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_ENTRY_CLEAR footprints=%d"), PrintedSteps);
    }
    if (!bInStore || !bCommentedInside || Mode.ActiveConversation.IsValid()) return;

    const auto* Character = Cast<AKMStoryCharacter>(&Player);
    if (!bFoundBrush && !bCarryingBrush && Toothbrush && Character && Character->CanControlStoryWorld())
    {
        const FVector Eye = Character->Camera->GetComponentLocation();
        const FVector ToBrush = Toothbrush->GetActorLocation() - Eye;
        if (ToBrush.SizeSquared() < FMath::Square(215.f) &&
            FVector::DotProduct(ToBrush.GetSafeNormal(), Character->Camera->GetForwardVector()) > .91)
        {
            FHitResult Hit;
            const FCollisionQueryParams Query(SCENE_QUERY_STAT(SundayBrushSight), false, &Player);
            if (!GetWorld()->LineTraceSingleByChannel(Hit, Eye, Eye + ToBrush, ECC_Visibility, Query) ||
                Hit.GetActor() == Toothbrush)
                QueueBrushFound();
        }
    }
    if (bCarryingBrush && PayPoint.IsValid() &&
        FVector::DistSquared2D(Position, PayPoint->GetActorLocation()) < FMath::Square(162.f))
        QueueCounterGreeting();
}

void AKMSundayShop::BeginFootprintSequence(APlayerController& Controller, AKMStoryMode& Mode)
{
    SetStoreLighting(true);
    SetGoal(Mode, TEXT("week35.shop.chime.goal"), TEXT("입구에서 소리가 났다."));
    PlaceVisitorAtEntrance();
    UGameplayStatics::PlaySoundAtLocation(this, EntryChime, StoreEntry, 1.f);
    CheckoutViewRotation = Controller.GetControlRotation();
    if (const auto* Character = Cast<AKMStoryCharacter>(Controller.GetPawn()))
        CheckoutViewFov = Character->Camera->FieldOfView;
    ChangePhase(EPhase::FootprintSequence);
    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_VISITOR_NOTICED footprints=%d"), PrintedSteps);
}

void AKMSundayShop::UpdateFootprintSequence(APawn& Player, APlayerController& Controller, AKMStoryMode& Mode)
{
    constexpr float FirstStepTime = .86f;
    constexpr float SecondStepTime = 2.06f;
    constexpr float ChaseTime = 2.76f;
    const FVector FirstStep = FootstepPath.IsValidIndex(0) ? FootstepPath[0] : CustomerLocation;
    const FVector SecondStep = FootstepPath.IsValidIndex(1) ? FootstepPath[1] : FirstStep + FVector(0, -125 * StoreOut(), 0);
    if (auto* Character = Cast<AKMStoryCharacter>(&Player))
    {
        UCameraComponent* View = Character->Camera;
        const FVector FloorFocus = FMath::Lerp(FirstStep, SecondStep, FMath::SmoothStep(1.55f, 2.15f, PhaseSeconds));
        const FVector Focus = FloorFocus + FVector(0, 0, 82.f * (1.f - FMath::SmoothStep(.48f, 1.02f, PhaseSeconds)));
        const FQuat Target = (Focus - View->GetComponentLocation()).Rotation().Quaternion();
        const float Turn = FMath::SmoothStep(0.f, .78f, PhaseSeconds);
        Controller.SetControlRotation(FQuat::Slerp(CheckoutViewRotation.Quaternion(), Target, Turn).Rotator());
        const float Zoom = FMath::SmoothStep(.46f, 1.24f, PhaseSeconds) *
                           (1.f - FMath::SmoothStep(1.58f, 2.68f, PhaseSeconds));
        View->SetFieldOfView(FMath::Lerp(CheckoutViewFov, 33.f, Zoom));
    }
    if (PrintedSteps == 0 && PhaseSeconds >= FirstStepTime)
    {
        CustomerLocation = FirstStep;
        const FVector Direction = (SecondStep - FirstStep).GetSafeNormal2D();
        LeaveFootstep(Mode, CustomerLocation, Direction, .9f);
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_SLOW_STEP 1"));
        Mode.SayStoryText(TEXT("week35.shop.footprint_question"), TEXT("?"), 1.05f);
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_CLOSEUP first_person=1 subtitle=%s"), *Mode.Subtitle);
    }
    if (PrintedSteps == 1 && PhaseSeconds >= SecondStepTime)
    {
        const FVector Direction = (SecondStep - FirstStep).GetSafeNormal2D();
        if (ClearChaseSegment(CustomerLocation, SecondStep, Player)) CustomerLocation = SecondStep;
        LeaveFootstep(Mode, CustomerLocation, Direction, .9f);
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_SLOW_STEP 2"));
    }
    if (PhaseSeconds < ChaseTime) return;

    ChangePhase(EPhase::Chase);
    LastFootstep = CustomerLocation;
    LastSeenDirection = (LastKnownPosition - CustomerLocation).GetSafeNormal2D();
    CustomerFacing = LastSeenDirection;
    ReturnDoor->Arm(*this);
    BuildChaseGraph(Player);
    SetGoal(Mode, TEXT("week35.shop.escape.goal"), TEXT("칫솔을 가지고 숙소로 돌아가자."));
    Mode.QuestFlow->SetFact(TEXT("sun.shop.chasing"), 1);
    LockInput(Controller, false);
    Mode.SayStoryText(TEXT("week35.shop.chase_reaction"), TEXT("저게 뭐야?! 귀신인가?"), 2.2f);
    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_CHASE speed=%.0f subtitle=%s"), CheckoutChaseSpeed, *Mode.Subtitle);
}

void AKMSundayShop::UpdateChase(APawn& Player, APlayerController& Controller, AKMStoryMode& Mode, float DeltaSeconds)
{
    const FVector Position = Player.GetActorLocation();
    const FVector Destination(Position.X, Position.Y, CustomerLocation.Z);
    if (!bOutsideChase && (Position.Y - StoreEntry.Y) * StoreOut() >= 12.0)
    {
        bOutsideChase = true;
        RepathIn = 0.f;
        ScannerBeam->SetVisibility(false);
        ScannerDot->SetVisibility(false);
        Mode.QuestFlow->SetFact(TEXT("sun.shop.outside"), 1);
        SetGoal(Mode, TEXT("week35.shop.return.goal"), TEXT("숙소로 돌아가자."));
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_OUTSIDE chase_active=1"));
    }
    if (bOutsideChase && HomeDoor)
    {
        const bool bWasInside = ReturnDoor->HasEntered();
        ReturnDoor->Observe(*HomeDoor, Player);
        if (ReturnDoor->IsLatched())
        {
            ChangePhase(EPhase::DoorClosed);
            Mode.QuestFlow->SetFact(TEXT("sun.shop.door.closed"), 1);
            Mode.QuestFlow->SetFact(TEXT("sun.shop.chasing"), 0);
            Mode.QuestFlow->SetFact(TEXT("sun.shop.escaped"), 1);
            Mode.AuthoringObjectiveKey = NAME_None;
            Mode.AuthoringObjective.Reset();
            Mode.SayStoryText(TEXT("week35.shop.left_brush"), TEXT("김도윤: …칫솔, 두고 왔네."), 2.5f);
            UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_ESCAPED stage=closed subtitle=%s"), *Mode.Subtitle);
            return;
        }
        if (ReturnDoor->HasSteppedBackOutside(Player))
        {
            bCaughtLeavingRefuge = true;
            CatchPlayer(Controller, TEXT("home_reexit"));
            return;
        }
        if (!bWasInside && ReturnDoor->HasEntered())
        {
            RepathIn = 0.f;
            SetGoal(Mode, TEXT("week35.shop.close_door.goal"), TEXT("숙소 현관문을 닫자."));
        }
    }

    const bool bPlayerInRefuge = bOutsideChase && ReturnDoor->HasEntered();
    if (!bOutsideChase) UpdateClerkWatch(Player, Mode, DeltaSeconds);
    RepathIn -= DeltaSeconds;
    float Speed = bSearchingAisle ? CheckoutChaseSpeed * .55f : CheckoutChaseSpeed;
    if (!bOutsideChase && bVisitorGuarding) Speed = CheckoutChaseSpeed * VisitorGuardSpeedScale;
    if (!bOutsideChase && ClerkAlertLeft > 0.f
        && FVector::DistSquared2D(Position, CustomerLocation) > FMath::Square(ClerkAlertMinDistance))
        Speed = CheckoutChaseSpeed * ClerkAlertSpeedScale;
    if (bOutsideChase)
    {
        const FVector Front = StoreEntry + FVector(0, 104 * StoreOut(), 1);
        Speed = FMath::Min(ChaseSpeed, CheckoutChaseSpeed * 1.12f);
        FVector NextDestination = Destination;
        if ((CustomerLocation.Y - StoreEntry.Y) * StoreOut() < 38.0)
            NextDestination = Front;
        else if (bPlayerInRefuge)
        {
            NextDestination = ReturnDoor->PatrolPoint(PatrolIndex);
            NextDestination.Z = CustomerLocation.Z;
            if (FVector::DistSquared2D(CustomerLocation, NextDestination) < FMath::Square(21.f))
            {
                if (!bDoorPatrol)
                {
                    bDoorPatrol = true;
                    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_RETURN_PATROL_TURN chase_active=1"));
                }
                NextDestination = ReturnDoor->PatrolPoint(++PatrolIndex);
                NextDestination.Z = CustomerLocation.Z;
                RepathIn = 0.f;
            }
            if (bDoorPatrol) Speed = 142.f;
        }
        if (RepathIn <= 0.f)
            ChaseTarget = FindChaseTarget(NextDestination, Player);
    }
    else if (RepathIn <= 0.f)
        UpdatePursuitTarget(Player, Destination);
    if (RepathIn <= 0.f) RepathIn = .12f;

    const FVector Delta = ChaseTarget - CustomerLocation;
    const FVector Direction = Delta.GetSafeNormal2D();
    const FVector Next = CustomerLocation + Direction * FMath::Min(Delta.Size2D(), Speed * DeltaSeconds);
    if (!Direction.IsNearlyZero() && ClearChaseSegment(CustomerLocation, Next, Player))
    {
        CustomerLocation = Next;
        CustomerFacing = Direction;
    }
    if (FVector::DistSquared2D(LastFootstep, CustomerLocation) >= FMath::Square(bDoorPatrol ? 48.f : 64.f))
        LeaveFootstep(Mode, CustomerLocation, (CustomerLocation - LastFootstep).GetSafeNormal2D(), .9f);
    if (!bPlayerInRefuge && FVector::DistSquared2D(Position, CustomerLocation) < FMath::Square(CatchRadius)
        && ClearChaseSegment(CustomerLocation, Destination, Player))
        CatchPlayer(Controller, bOutsideChase ? TEXT("street") : TEXT("chase"));
}

void AKMSundayShop::RestoreRefuge(AKMStoryMode& Mode)
{
    if (HomeDoor) ReturnDoor->RestoreDoorAfterCapture(*HomeDoor);
    Show(FaceBox, false);
    Show(FaceArt, false);
    bParcelViewActive = false;
    bCaughtLeavingRefuge = false;
    bCaughtByGuest = false;
    ChangePhase(EPhase::Chase);
    SetGoal(Mode, TEXT("week35.shop.close_door.goal"), TEXT("숙소 현관문을 닫자."));
    Mode.QuestFlow->AddFact(TEXT("sun.shop.retries"), 1);
    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_RETURN_RECOVERED paid=%d"),
        Mode.QuestFlow->GetFact(TEXT("sun.shop.paid")));
}

void AKMSundayShop::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (Phase == EPhase::Day || Phase == EPhase::Finished) return;
    auto* Controller = GetWorld()->GetFirstPlayerController();
    auto* Mode = GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if (!Controller || !Controller->GetPawn() || !Controller->PlayerCameraManager || !Mode || !Mode->QuestFlow) return;

    PhaseSeconds += DeltaSeconds;
    auto& Camera = *Controller->PlayerCameraManager;
    auto& Player = *Controller->GetPawn();
    switch (Phase)
    {
    case EPhase::Shopping:
        UpdateShopping(Player, *Mode);
        ShowPendingLine(*Mode);
        return;
    case EPhase::Paid:
        ShowPendingLine(*Mode);
        if (!PendingLines.IsEmpty() || GetWorld()->GetTimeSeconds() < Mode->SubtitleUntil) return;
        if (Mode->QuestFlow->GetFact(TEXT("sun.shop.paid")) == 0)
        {
            // The payment goes through. The clerk neither answers nor lets go of the toothbrush.
            UGameplayStatics::PlaySoundAtLocation(this, ScanSound, LastKnownPosition, .75f);
            Mode->QuestFlow->SetFact(TEXT("sun.shop.paid"), 1);
            ClerkTakesBrush();
            UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_PAID"));
            PhaseSeconds = 0.f;
        }
        if (!bSaidRobot)
        {
            if (PhaseSeconds < RobotLineDelay) return;
            bSaidRobot = true;
            PhaseSeconds = 0.f;
            Mode->SayStoryText(TEXT("week35.shop.robot"), TEXT("진짜 로봇인가?"), 1.35f);
            UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_LINE key=week35.shop.robot text=%s"), *Mode->Subtitle);
            return;
        }
        if (PhaseSeconds >= ChimeAfterRobotLine) BeginFootprintSequence(*Controller, *Mode);
        return;
    case EPhase::FootprintSequence:
        UpdateFootprintSequence(Player, *Controller, *Mode);
        return;
    case EPhase::Chase:
        UpdateChase(Player, *Controller, *Mode, DeltaSeconds);
        return;
    case EPhase::DoorClosed:
        // No sink step any more: home without the toothbrush, unsure it really happened.
        if (PhaseSeconds < 2.5f) return;
        ChangePhase(EPhase::BrushPlaced);
        Mode->SayStoryText(TEXT("week35.shop.nightmare"), TEXT("김도윤: 악몽인가."), ReturnLineSeconds);
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_HOME_WITHOUT_BRUSH"));
        return;
    case EPhase::BedReady:
        return;
    case EPhase::BrushPlaced:
        if (PhaseSeconds < ReturnLineSeconds) return;
        ChangePhase(EPhase::WantsToRest);
        Mode->SayStoryText(TEXT("week35.shop.lie_down"), TEXT("도윤: 좀 누워야겠다."), ReturnLineSeconds);
        return;
    case EPhase::WantsToRest:
        if (PhaseSeconds < ReturnLineSeconds) return;
        ChangePhase(EPhase::BedReady);
        Mode->QuestFlow->SetFact(TEXT("sun.home"), 1);
        SetGoal(*Mode, TEXT("week35.shop.sleep.goal"), TEXT("침대와 상호작용하기"));
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_BED_READY"));
        return;
    default:
        break;
    }

    const bool bCaught = Phase == EPhase::Caught;
    const float FadeStart = bCaught ? 2.05f : 0.f;
    if (PhaseSeconds < FadeStart + .35f)
    {
        if (bCaught && !bParcelViewActive && ParcelView)
        {
            Camera.StopCameraFade();
            Controller->SetViewTarget(ParcelView);
            bParcelViewActive = true;
            UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_PACKING_VIEW active=%d at=%s"),
                Controller->GetViewTarget() == ParcelView, *ParcelView->GetActorLocation().ToString());
        }
        if (PhaseSeconds >= FadeStart)
            Camera.SetManualCameraFade(FMath::Clamp((PhaseSeconds - FadeStart) / .35f, 0.f, 1.f), FLinearColor::Black, true);
        return;
    }
    Camera.SetManualCameraFade(1.f, FLinearColor::Black, true);
    Player.SetActorLocationAndRotation(WakePoint->GetActorLocation(), WakePoint->GetActorRotation(),
        false, nullptr, ETeleportType::TeleportPhysics);
    Controller->SetControlRotation(WakePoint->GetActorRotation());
    Controller->SetViewTarget(&Player);
    if (bCaught)
    {
        if (bCaughtByGuest)
            Mode->ShowDeath(TEXT("death.sun.guest"), TEXT("밤손님의 길을 막았다."),
                TEXT("death.sun.shop.respawn"), TEXT("21:18 · 숙소에서 다시 시작합니다."));
        else if (bCaughtLeavingRefuge)
            Mode->ShowDeath(TEXT("death.sun.threshold"), TEXT("문턱을 넘자마자 붙잡혔다."),
                TEXT("death.sun.threshold.respawn"), TEXT("숙소 안에서 다시 시작합니다."));
        else
            Mode->ShowDeath(TEXT("death.sun.shop"), TEXT("편의점 손님에게 붙잡혔다."),
                TEXT("death.sun.shop.respawn"), TEXT("21:18 · 숙소에서 다시 시작합니다."));
    }
    if (bCaught && bCaughtLeavingRefuge)
        RestoreRefuge(*Mode);
    else
    {
        ShowNight();
        ResetAttempt(*Mode, bCaught);
    }
    Camera.StartCameraFade(1.f, 0.f, .48f, FLinearColor::Black, true, false);
    LockInput(*Controller, false);
}

const AActor* AKMSundayShopInteraction::InteractionSurface() const
{
    if (ShopAction != EKMSundayShopAction::PutAway) return nullptr;
    const auto* Binding = FindComponentByClass<UKMSharedPlacementComponent>();
    return Binding ? Binding->BoundSource() : nullptr;
}

FString AKMSundayShopInteraction::EditablePrompt() const
{
    if (!Encounter || !Encounter->CanUse(ShopAction)) return {};
    const auto* Mode = GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if (!Mode || !QuestAllowsUse(Mode)) return {};
    const FName Keys[] = { TEXT("week35.shop.rest.use"), TEXT("week35.shop.pickup.use"),
        TEXT("week35.shop.pay.use"), TEXT("week35.shop.basin.use") };
    const int32 Index = static_cast<int32>(ShopAction);
    return Mode->GetStoryText(Index < UE_ARRAY_COUNT(Keys) ? Keys[Index] : NAME_None, InteractionText.ToString());
}

void AKMSundayShopInteraction::BeginPlay()
{
    Super::BeginPlay();
    Visual->SetVisibility(false);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

bool AKMSundayShopInteraction::UseIndependently(AKMStoryMode* Mode)
{
    return Encounter && Mode && QuestAllowsUse(Mode) && Encounter->Use(ShopAction, *Mode);
}
