#include "KMSundayHomeThresholdComponent.h"

#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "KMSundayShop.h"
#include "UObject/ConstructorHelpers.h"

UKMSundayHomeThresholdComponent::UKMSundayHomeThresholdComponent()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Sole(
        TEXT("/Game/Story/Week35/SundayShop/SM_ReturnShoeprint.SM_ReturnShoeprint"));
    if (Sole.Succeeded()) SetStaticMesh(Sole.Object);
    SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SetCanEverAffectNavigation(false);
    SetCastShadow(false);
}

void UKMSundayHomeThresholdComponent::Arm(AKMSundayShop& Shop)
{
    auto* Door = Shop.HomeDoor.Get();
    if (!Door || !Shop.WakePoint) return;

    const FVector Hinge = Door->GetActorLocation();
    Inward = Door->GetActorForwardVector().GetSafeNormal2D();
    if (FVector::DotProduct(Shop.WakePoint->GetActorLocation() - Hinge, Inward) < 0.0)
        Inward *= -1.0;
    DoorHalfWidth = Door->DoorWidth * FMath::Abs(Door->GetActorScale3D().Y) * .5f;
    DoorCenter = Hinge - Door->GetActorRightVector().GetSafeNormal2D() * DoorHalfWidth;
    bEntered = false;
    bClosingFromInside = false;
    bLatched = false;
    Door->OnCompleted.AddUniqueDynamic(this, &UKMSundayHomeThresholdComponent::OnDoorUsed);
}

double UKMSundayHomeThresholdComponent::DepthOf(const APawn& Player) const
{
    return FVector::DotProduct(Player.GetActorLocation() - DoorCenter, Inward);
}

FVector UKMSundayHomeThresholdComponent::PatrolPoint(int32 Index) const
{
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Inward);
    const double Lateral[] = {0.0, -75.0, 0.0, 75.0};
    return DoorCenter - Inward * 115.0 + Across * Lateral[Index % UE_ARRAY_COUNT(Lateral)];
}

bool UKMSundayHomeThresholdComponent::HasSteppedBackOutside(const APawn& Player) const
{
    return bEntered && !bLatched && DepthOf(Player) < -18.0;
}

void UKMSundayHomeThresholdComponent::RestoreDoorAfterCapture(AKMStoryEditableProp& Door)
{
    bClosingFromInside = false;
    Door.SetDoorState(true, true);
}

void UKMSundayHomeThresholdComponent::OnDoorUsed(AKMStoryEditableProp* Door)
{
    const auto* PC = GetWorld()->GetFirstPlayerController();
    const APawn* Player = PC ? PC->GetPawn() : nullptr;
    if (!Door || !Player || bLatched) return;

    bClosingFromInside = !Door->bDoorOpen && DepthOf(*Player) > 0.0;
    if (bClosingFromInside)
    {
        bEntered = true;
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_RETURN_CLOSE_INPUT player=%s leaf_degrees=%.1f"),
            *Player->GetActorLocation().ToString(), Door->DoorAngle);
    }
}

void UKMSundayHomeThresholdComponent::Observe(const AKMStoryEditableProp& Door, const APawn& Player)
{
    if (bLatched || Inward.IsNearlyZero()) return;

    const FVector Offset = Player.GetActorLocation() - DoorCenter;
    const FVector Across = FVector::CrossProduct(FVector::UpVector, Inward);
    const double Depth = DepthOf(Player);
    if (!bEntered && Depth > 12.0 && Depth < 195.0 &&
        FMath::Abs(FVector::DotProduct(Offset, Across)) < DoorHalfWidth + 28.0 &&
        Offset.Z > 22.0 && Offset.Z < Door.DoorHeight)
    {
        bEntered = true;
        UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_RETURN_INSIDE player=%s"), *Player.GetActorLocation().ToString());
    }

    if (!bClosingFromInside || !Door.IsClosed()) return;
    bClosingFromInside = false;
    if (Depth <= 0.0) return;

    bLatched = true;
    UE_LOG(LogTemp, Display, TEXT("KM_SUNDAY_RETURN_LATCHED"));
}
