#include "KMNeighborhoodHours.h"

#include "KMQuestFlow.h"
#include "KMSiteAuthoring.h"
#include "KMStoryCharacter.h"
#include "KMStoryMode.h"
#include "Animation/AnimSequence.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/CapsuleComponent.h"
#include "Components/LightComponent.h"
#include "Components/RectLightComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Light.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

AKMNeighborhoodHours::AKMNeighborhoodHours()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Neighborhood"));
    PrimaryActorTick.bCanEverTick = true;
    PrimaryActorTick.bStartWithTickEnabled = false;
}

void AKMNeighborhoodHours::BeginPlay()
{
    Super::BeginPlay();
    const FName Map(*UGameplayStatics::GetCurrentLevelName(this, true));
    const auto* MapRule = Rules.Find(Map);
    if (MapRule)
    {
        Rule = *MapRule;
    }
    WalkingPeople.SetNum(Walks.Num());
    for (int32 Index = 0; Index < Walks.Num(); ++Index)
    {
        const auto& Walk = Walks[Index];
        if (!IsValid(Walk.Group) || Walk.Stops.Num() < 2 || !Walk.WalkAnimation) continue;
        TInlineComponentArray<USkeletalMeshComponent*> Parts(Walk.Group);
        for (auto* Part : Parts)
        {
            if (Part->GetFName() != Walk.Visual) continue;
            WalkingPeople[Index].Visual = Part;
            Part->SetWorldLocation(Walk.Stops[0]);
            Part->SetWorldRotation((Walk.Stops[1] - Walk.Stops[0]).Rotation());
            Part->PlayAnimation(Walk.WalkAnimation, true);
            Part->SetPlayRate(Walk.Speed / 121.4f);
            break;
        }
    }
    UpdateStreet();
    if (!Rule.bStartsLate && (!Rule.EveningFact.IsNone() || !Rule.LateFact.IsNone() ||
        !Rule.ClockMinutesFact.IsNone() || !Rule.HumanNightFact.IsNone()))
    {
        GetWorldTimerManager().SetTimer(UpdateTimer, this, &AKMNeighborhoodHours::UpdateStreet, .5f, true);
    }
}

void AKMNeighborhoodHours::UpdateStreet()
{
    const auto* Mode = GetWorld()->GetAuthGameMode<AKMStoryMode>();
    const auto* Flow = Mode ? Mode->QuestFlow.Get() : nullptr;
    const auto IsSet = [Flow](FName Fact) { return Flow && !Fact.IsNone() && Flow->GetFact(Fact) > 0; };
    const int32 ClockMinutes = Flow && !Rule.ClockMinutesFact.IsNone() ? Flow->GetFact(Rule.ClockMinutesFact) : 0;
    const bool Late = Rule.bStartsLate || IsSet(Rule.LateFact) || ClockMinutes >= 22 * 60;
    const bool Evening = Late || IsSet(Rule.EveningFact) || ClockMinutes >= 18 * 60;
    const bool bHideResidents = Evening || IsSet(Rule.HumanNightFact);
    const int32 State = int32(bHideResidents) * 4 + int32(Late) * 2 + int32(Evening);
    if (State == PreviousState) return;
    PreviousState = State;
    for (AActor* Resident : Residents)
        if (IsValid(Resident)) Resident->SetActorHiddenInGame(bHideResidents);
    SetHumanNight(bHideResidents);
    UpdateShopPower(!bHideResidents);
    for (AActor* Scenery : EveningScenery)
        if (IsValid(Scenery)) Scenery->SetActorHiddenInGame(!Evening);
    const FLinearColor Color = Late ? FLinearColor(1.f, .065f, .055f) : FLinearColor(1.f, .88f, .72f);
    for (ALight* Lamp : StreetLamps)
    {
        if (IsValid(Lamp))
        {
            Lamp->SetActorHiddenInGame(!Evening);
            Lamp->GetLightComponent()->SetLightColor(Color, false);
        }
    }
    UE_LOG(LogTemp, Display, TEXT("KM_NEIGHBORHOOD_HOURS evening=%d late=%d residents=%d night_scenery=%d residents_hidden=%d"),
        Evening, Late, Residents.Num(), EveningScenery.Num(), bHideResidents);
    if (!StreetLamps.IsEmpty())
        UE_LOG(LogTemp, Display, TEXT("KM_STREET_LAMPS count=%d on=%d red=%d clock=%d"), StreetLamps.Num(), Evening, Late, ClockMinutes);
}

void AKMNeighborhoodHours::SetSundayShopLighting(bool bPursuit)
{
    SundayShopPursuit = bPursuit;
    UpdateShopPower(false);
}

void AKMNeighborhoodHours::UpdateShopPower(bool bDay)
{
    const FName PoweredTube(TEXT("KM.Store.PoweredTube"));
    const bool bSundayNight = SundayShopPursuit.IsSet();
    const bool bPursuit = SundayShopPursuit.Get(false);
    int32 NightFixtures = 0;
    for (AActor* Fixture : DayShopPower)
    {
        if (!IsValid(Fixture)) continue;
        TInlineComponentArray<UStaticMeshComponent*> Parts(Fixture);
        const bool bFluorescent = Parts.ContainsByPredicate(
            [PoweredTube](const auto* Part) { return Part->ComponentHasTag(PoweredTube); });
        const bool bNightFixture = bSundayNight && bFluorescent;
        const bool bPowered = bNightFixture || (!bSundayNight && bDay);
        TInlineComponentArray<ULightComponent*> Lights(Fixture);
        for (auto* Light : Lights)
        {
            if (auto* Rect = Cast<URectLightComponent>(Light); Rect && bNightFixture)
            {
                // The fixture over the self-checkout carries this tag (set when the store moved beside the villa).
                const bool bCheckout = Fixture->ActorHasTag(TEXT("KM.Store.CheckoutFixture"));
                Rect->SetIntensityUnits(ELightUnits::Lumens);
                Rect->SetIntensity((bCheckout ? 210.f : 105.f) * (bPursuit ? .83f : 1.f));
                Rect->SetAttenuationRadius(445.f);
                Rect->SetLightColor(bPursuit ? FLinearColor(1.f, .43f, .34f) : FLinearColor(.87f, .95f, 1.f));
                ++NightFixtures;
            }
            Light->SetVisibility(bPowered);
        }
        for (auto* Part : Parts)
            if (Part->ComponentHasTag(PoweredTube)) Part->SetVisibility(bPowered);
    }
    if (bSundayNight)
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHOP_FIXTURES pursuit=%d physical_rects=%d"), bPursuit, NightFixtures);

    // Picture cards on the back walls of the neighbourhood shop windows: lit while shops are open.
    const float Glow = (!bSundayNight && bDay) ? FakeInteriorDayGlow : FakeInteriorNightGlow;
    const bool bGlassNight = Glow < 1.f;
    const bool bRegisterGlassCrowds = bGlassNight && !bGlassCrowdsActive;
    if (!bGlassNight || bRegisterGlassCrowds) GlassCrowds.Reset();
    int32 Cards = 0;
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        if (!It->ActorHasTag(TEXT("KM.FakeInterior"))) continue;
        TInlineComponentArray<UStaticMeshComponent*> Parts(*It);
        for (auto* Part : Parts)
            if (auto* Material = Part->CreateDynamicMaterialInstance(0))
            {
                Material->SetScalarParameterValue(TEXT("Glow"), Glow);
                ++Cards;
                if (!bRegisterGlassCrowds) continue;
                const float Spacing = Material->K2_GetScalarParameterValue(TEXT("CrowdGroupSpacing"));
                if (Spacing <= 0.f) continue;
                const FLinearColor Footprint = Material->K2_GetVectorParameterValue(TEXT("Footprint"));
                const FLinearColor Origin = Material->K2_GetVectorParameterValue(TEXT("RoomOrigin"));
                auto& Crowd = GlassCrowds.AddDefaulted_GetRef();
                Crowd.Material = Material;
                Crowd.Centre = FVector2D(Origin.R, Origin.G);
                Crowd.Outward = FVector2D(Footprint.R, Footprint.G);
                Crowd.Width = Footprint.B;
                Crowd.Offset = Material->K2_GetScalarParameterValue(TEXT("CrowdAlongOffset"));
                Crowd.GroupSpacing = Spacing;
                Crowd.GroupCount = FMath::Clamp(FMath::CeilToInt((Crowd.Width + Crowd.Offset) / Spacing), 0, int32(UE_ARRAY_COUNT(Crowd.Rush)));
                Material->SetVectorParameterValue(TEXT("GlassRushA"), FLinearColor(0, 0, 0, 0));
                Material->SetVectorParameterValue(TEXT("GlassRushB"), FLinearColor(0, 0, 0, 0));
            }
    }
    bGlassCrowdsActive = bGlassNight && !GlassCrowds.IsEmpty();
    SetActorTickEnabled(bGlassCrowdsActive || (!bGlassNight && !Walks.IsEmpty()));
    UE_LOG(LogTemp, Display, TEXT("KM_FAKE_INTERIORS cards=%d glow=%.2f"), Cards, Glow);
}

void AKMNeighborhoodHours::UpdateGlassCrowds(float DeltaSeconds)
{
    const APawn* Player = UGameplayStatics::GetPlayerPawn(this, 0);
    for (auto& Crowd : GlassCrowds)
    {
        auto* Material = Crowd.Material.Get();
        if (!Material) continue;
        const FVector2D Delta = Player ? FVector2D(Player->GetActorLocation()) - Crowd.Centre : FVector2D::ZeroVector;
        const double Front = FVector2D::DotProduct(Delta, Crowd.Outward);
        const double Along = FVector2D::DotProduct(Delta, FVector2D(Crowd.Outward.Y, -Crowd.Outward.X));
        const bool bInFront = Player && Front > 0. && Front < 275.;
        FLinearColor Packed[2] = {FLinearColor(0, 0, 0, 0), FLinearColor(0, 0, 0, 0)};
        bool bChanged[2] = {};
        for (int32 Index = 0; Index < Crowd.GroupCount; ++Index)
        {
            const double GroupCentre = (Index + .5) * Crowd.GroupSpacing - Crowd.Width * .5 - Crowd.Offset;
            const bool bNear = bInFront && FMath::Square(Front / 275.) + FMath::Square((Along - GroupCentre) / 207.) < 1.;
            float& Delay = Crowd.ReleaseDelay[Index];
            Delay = bNear ? .34f : FMath::Max(0.f, Delay - DeltaSeconds);
            float& Rush = Crowd.Rush[Index];
            const float Rate = Delay > 0.f ? 1.f / (.73f + .058f * (Index % 3)) : 1.36f;
            const float Next = FMath::FInterpConstantTo(Rush, Delay > 0.f ? 1.f : 0.f, DeltaSeconds, Rate);
            const int32 Block = Index / 4;
            bChanged[Block] |= Next != Rush;
            Rush = Next;
            Packed[Block].Component(Index % 4) = Rush;
        }
        if (bChanged[0]) Material->SetVectorParameterValue(TEXT("GlassRushA"), Packed[0]);
        if (bChanged[1]) Material->SetVectorParameterValue(TEXT("GlassRushB"), Packed[1]);
    }
}

void AKMNeighborhoodHours::SetHumanNight(bool bNight)
{
    if (!bNight)
    {
        for (const auto& Part : HiddenHumanParts)
            if (Part.IsValid()) Part->SetVisibility(true);
        for (const auto& Pair : IgnoredHumanCapsules)
            if (Pair.Key.IsValid()) Pair.Key->SetCollisionResponseToChannel(ECC_Pawn, Pair.Value);
        HiddenHumanParts.Reset();
        IgnoredHumanCapsules.Reset();
        return;
    }
    // Hide the presentation while letting offstage story actions and arrival facts resolve.
    for (TActorIterator<AActor> It(GetWorld()); It; ++It)
    {
        AActor* Person = *It;
        auto* Companion = Cast<AKMInspectionCompanion>(Person);
        if (!Companion && !Person->ActorHasTag(TEXT("KM.Neighborhood.Human"))) continue;
        TInlineComponentArray<UPrimitiveComponent*> Parts(Person);
        for (auto* Part : Parts)
        {
            const bool bBody = Part->IsA<USkeletalMeshComponent>() ||
                Part->ComponentHasTag(TEXT("KM.Neighborhood.HumanBody")) || (Companion && Part == Companion->Shape.Get());
            if (Part->IsVisible() && bBody)
            {
                HiddenHumanParts.Add(Part);
                Part->SetVisibility(false);
            }
        }
        if (Companion)
        {
            auto* Capsule = Companion->GetCapsuleComponent();
            if (!IgnoredHumanCapsules.Contains(Capsule))
                IgnoredHumanCapsules.Add(Capsule, Capsule->GetCollisionResponseToChannel(ECC_Pawn));
            Capsule->SetCollisionResponseToChannel(ECC_Pawn, ECR_Ignore);
        }
    }
}

void AKMNeighborhoodHours::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bGlassCrowdsActive)
    {
        UpdateGlassCrowds(DeltaSeconds);
        return;
    }
    for (int32 Index = 0; Index < WalkingPeople.Num(); ++Index)
    {
        auto& Walker = WalkingPeople[Index];
        auto* Visual = Walker.Visual.Get();
        if (!Visual) continue;
        const auto& Walk = Walks[Index];
        const FVector Current = Visual->GetComponentLocation();
        const FVector Stop = Walk.Stops[Walker.NextStop];
        const FVector Next = FMath::VInterpConstantTo(Current, Stop, DeltaSeconds, Walk.Speed);
        if (FVector::DistSquared2D(Current, Stop) > 1.f)
        {
            const FRotator Facing(0.f, (Stop - Current).Rotation().Yaw, 0.f);
            Visual->SetWorldRotation(FMath::RInterpConstantTo(Visual->GetComponentRotation(), Facing, DeltaSeconds, 300.f));
        }
        Visual->SetWorldLocation(Next);
        if (FVector::DistSquared(Next, Stop) > 1.f) continue;
        if (Walker.NextStop == 0 || Walker.NextStop == Walk.Stops.Num() - 1)
            Walker.Direction *= -1;
        Walker.NextStop += Walker.Direction;
    }
}

void AKMNeighborhoodHours::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(UpdateTimer);
    Super::EndPlay(Reason);
}

AKMSundayArrivalCut::AKMSundayArrivalCut()
{
    RootComponent = CreateDefaultSubobject<USceneComponent>(TEXT("Departure"));
    PrimaryActorTick.bCanEverTick = true;
}

void AKMSundayArrivalCut::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    auto* Mode = GetWorld()->GetAuthGameMode<AKMStoryMode>();
    auto* Player = Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    auto* PC = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
    if (!Mode || !Mode->QuestFlow || !PC || !PC->PlayerCameraManager) return;
    auto& Camera = *PC->PlayerCameraManager;
    if (FadeRemaining <= 0.f)
    {
        if (!Mode->QuestFlow->IsQuestActive(TEXT("a.move.alley"))) return;
        if (FVector::DistSquared2D(Player->GetActorLocation(), GetActorLocation()) > FMath::Square(900.f))
        {
            SetActorTickEnabled(false);
            return;
        }
        if (Mode->QuestFlow->GetFact(TEXT("sun.friend.inside")) <= 0 ||
            Mode->ActiveConversation.IsValid() || !Player->CanControlStoryWorld()) return;
        FadeRemaining = .37f;
        Camera.StartCameraFade(0.f, 1.f, FadeRemaining, FLinearColor::Black, false, true);
        return;
    }
    FadeRemaining -= DeltaSeconds;
    if (FadeRemaining > 0.f) return;
    const FRotator Facing(0.f, ArrivalYaw, 0.f);
    Player->GetCharacterMovement()->StopMovementImmediately();
    if (Player->TeleportTo(Arrival, Facing))
    {
        PC->SetControlRotation(Facing);
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_SHORT_ARRIVAL %s"), *Player->GetActorLocation().ToString());
    }
    else
    {
        UE_LOG(LogTemp, Warning, TEXT("KM_SUNDAY_SHORT_ARRIVAL_BLOCKED %s"), *Arrival.ToString());
    }
    Camera.StartCameraFade(1.f, 0.f, .45f, FLinearColor::Black, false, false);
    SetActorTickEnabled(false);
}
