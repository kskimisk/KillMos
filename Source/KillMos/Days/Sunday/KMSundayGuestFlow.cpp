#include "KMSundayGuestFlow.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "KMQuestFlow.h"
#include "KMStoryCharacter.h"
#include "KMStoryMode.h"
#include "KMSundayShop.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

AKMSundayGuestFlow::AKMSundayGuestFlow()
{
    PrimaryActorTick.bCanEverTick = true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Guest flow")));
}

void AKMSundayGuestFlow::BeginPlay()
{
    Super::BeginPlay();
    // Older review routes predate the guests and cannot step aside; they pass this flag.
    bDisabled = FParse::Param(FCommandLine::Get(), TEXT("KMNoNightGuests"));
    BuildLengths();
    Prints = NewObject<UInstancedStaticMeshComponent>(this);
    Prints->SetupAttachment(RootComponent);
    Prints->SetUsingAbsoluteLocation(true);
    Prints->SetUsingAbsoluteRotation(true);
    Prints->SetUsingAbsoluteScale(true);
    Prints->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Prints->SetCastShadow(false);
    if (Shop)
    {
        Prints->SetStaticMesh(Shop->GuestPrintMesh());
        if (UMaterialInterface* Material = Shop->GuestPrintMaterial()) Prints->SetMaterial(0, Material);
        if (!CheckoutSound) CheckoutSound = Shop->GuestCheckoutSound();
    }
    Prints->RegisterComponent();
    Prints->SetWorldTransform(FTransform::Identity);
    UE_LOG(LogTemp, Display, TEXT("KM_GUESTS_READY points=%d length=%.0f disabled=%d"),
        Path.Num(), Lengths.IsEmpty() ? 0.f : Lengths.Last(), bDisabled);
}

void AKMSundayGuestFlow::BuildLengths()
{
    Lengths.Reset();
    float Sum = 0.f;
    for (int32 I = 0; I < Path.Num(); ++I)
    {
        if (I > 0) Sum += FVector::Dist2D(Path[I - 1], Path[I]);
        Lengths.Add(Sum);
    }
}

FVector AKMSundayGuestFlow::PointAt(float Distance, FVector* OutDirection) const
{
    if (Path.Num() < 2) return GetActorLocation();
    int32 Segment = 0;
    while (Segment + 2 < Path.Num() && Distance > Lengths[Segment + 1]) ++Segment;
    const float Span = FMath::Max(1.f, Lengths[Segment + 1] - Lengths[Segment]);
    const float Alpha = FMath::Clamp((Distance - Lengths[Segment]) / Span, 0.f, 1.f);
    if (OutDirection) *OutDirection = (Path[Segment + 1] - Path[Segment]).GetSafeNormal2D();
    return FMath::Lerp(Path[Segment], Path[Segment + 1], Alpha);
}

void AKMSundayGuestFlow::Activate(bool bOn)
{
    bActive = bOn;
    ActiveAge = 0.f;
    SpawnClock = SpawnInterval - FirstGuestDelay;
    Guests.Reset();
    if (Prints) Prints->ClearInstances();
    UE_LOG(LogTemp, Display, TEXT("KM_GUESTS_ACTIVE %d"), bOn);
}

void AKMSundayGuestFlow::LeavePrint(const FVector& At, const FVector& Direction, int32 Step)
{
    if (!Prints) return;
    const float Side = (Step % 2 == 0) ? -1.f : 1.f;
    FVector Foot = At + Side * 8.5f * FVector::CrossProduct(FVector::UpVector, Direction);
    FHitResult Floor;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(SundayGuestFoot), false, this);
    Query.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this, 0));
    if (GetWorld()->LineTraceSingleByChannel(Floor, Foot + FVector(0, 0, 40.f), Foot - FVector(0, 0, 60.f), ECC_Visibility, Query))
        Foot.Z = Floor.ImpactPoint.Z + .2f;
    Prints->AddInstance(FTransform(Direction.Rotation() + FRotator(0, Side * 5.f, 0), Foot, FVector(1.18f, Side * 1.22f, 1.f)), true);
    while (Prints->GetInstanceCount() > PrintsKept) Prints->RemoveInstance(0);
}

void AKMSundayGuestFlow::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if (bDisabled || !Shop || Path.Num() < 2) return;
    auto* Mode = GetWorld()->GetAuthGameMode<AKMStoryMode>();
    auto* Player = Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this, 0));
    auto* Controller = Player ? Cast<APlayerController>(Player->GetController()) : nullptr;
    if (!Mode || !Player || !Controller) return;

    const bool bShould = Shop->IsGuestHour();
    if (bShould != bActive) Activate(bShould);
    if (!bActive) return;

    ActiveAge += DeltaSeconds;
    SpawnClock += DeltaSeconds;
    if (SpawnClock >= SpawnInterval && Guests.Num() < MaxGuests)
    {
        SpawnClock = 0.f;
        Guests.AddDefaulted();
        Mode->QuestFlow->AddFact(TEXT("sun.guest.spawned"));
        UE_LOG(LogTemp, Display, TEXT("KM_GUEST_OUT age=%.1f active=%d"), ActiveAge, Guests.Num());
    }

    const float Total = Lengths.Last();
    const float PayAt = Lengths[FMath::Clamp(CheckoutPoint, 0, Lengths.Num() - 1)];
    const FVector Feet = Player->GetActorLocation() - FVector(0, 0, 88.f);
    for (int32 Index = Guests.Num() - 1; Index >= 0; --Index)
    {
        FGuest& Guest = Guests[Index];
        if (Guest.PauseLeft > 0.f)
        {
            Guest.PauseLeft -= DeltaSeconds;
        }
        else
        {
            const float Before = Guest.Distance;
            Guest.Distance += WalkSpeed * DeltaSeconds;
            if (Guest.PaidAt < 0.f && Before < PayAt && Guest.Distance >= PayAt)
            {
                Guest.Distance = PayAt;
                Guest.PaidAt = ActiveAge;
                Guest.PauseLeft = CheckoutSeconds;
                const FVector Till = PointAt(PayAt);
                if (CheckoutSound) UGameplayStatics::PlaySoundAtLocation(this, CheckoutSound, Till + FVector(0, 0, 100.f), .7f);
                Mode->QuestFlow->AddFact(TEXT("sun.guest.paid"));
                UE_LOG(LogTemp, Display, TEXT("KM_GUEST_PAID at=%s"), *Till.ToCompactString());
            }
            while ((Guest.Steps + 1) * StepLength <= Guest.Distance && (Guest.Steps + 1) * StepLength <= Total)
            {
                ++Guest.Steps;
                FVector Direction;
                const FVector Step = PointAt(Guest.Steps * StepLength, &Direction);
                LeavePrint(Step, Direction, Guest.Steps);
                Mode->PlayCue(TEXT("ShopStep"), Step + FVector(0, 0, 12.f), .38f);
            }
            if (Guest.Distance >= Total)
            {
                Guests.RemoveAt(Index);
                Mode->QuestFlow->AddFact(TEXT("sun.guest.left"));
                UE_LOG(LogTemp, Display, TEXT("KM_GUEST_LEFT"));
                continue;
            }
        }
        FVector Heading;
        const FVector Here = PointAt(Guest.Distance, &Heading);
        const float Gap = FVector::Dist2D(Here, Feet);
        // Only a walking guest stepping into the player counts; following it or waiting beside the till is safe.
        const bool bInItsWay = Guest.PauseLeft <= 0.f && FVector::DotProduct(Feet - Here, Heading) > -BlockRadius * .3f;
        if (!bHinted && Guest.Steps > 2 && Gap < 900.f)
        {
            bHinted = true;
            Mode->SayStoryText(TEXT("week35.guest.first"), TEXT("김도윤: …발자국이 저절로 찍힌다. 편의점 쪽으로 가는 건가?"), 3.4f);
        }
        if (ActiveAge > StartGrace && Player->CanAct() && bInItsWay && Gap < BlockRadius && FMath::Abs(Here.Z - Feet.Z) < 120.f)
        {
            Mode->QuestFlow->AddFact(TEXT("sun.guest.caught"));
            UE_LOG(LogTemp, Display, TEXT("KM_GUEST_BLOCKED at=%s player=%s"), *Here.ToCompactString(), *Feet.ToCompactString());
            Shop->CatchByGuest(*Controller);
            return;
        }
    }
}
