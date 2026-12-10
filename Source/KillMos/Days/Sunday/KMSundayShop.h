#pragma once

#include "CoreMinimal.h"
#include "KMStoryEditableProp.h"
#include "KMSundayShop.generated.h"

class ALight;
class AAmbientSound;
class ACameraActor;
class ASkeletalMeshActor;
class AKMSundayShopInteraction;
class UBoxComponent;
class UInstancedStaticMeshComponent;
class UKMSundayHomeThresholdComponent;
class UPostProcessComponent;
class USoundBase;

UENUM(BlueprintType)
enum class EKMSundayShopAction : uint8
{
    Rest, PickUp, Pay, PutAway
};

UCLASS()
class KILLMOS_API AKMSundayShop : public AActor
{
    GENERATED_BODY()

public:
    AKMSundayShop();
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    bool CanUse(EKMSundayShopAction Action) const;
    bool Use(EKMSundayShopAction Action, AKMStoryMode& Mode);
    /** Night guests (AKMSundayGuestFlow) walk only while the night shop is open: 21:18 until the toothbrush is paid for. */
    bool IsGuestHour() const { return Phase == EPhase::Shopping; }
    /** A night guest walked into the shopper. Uses the normal capture and 21:18 retry. */
    void CatchByGuest(APlayerController& Controller);
    UStaticMesh* GuestPrintMesh() const;
    UMaterialInterface* GuestPrintMaterial() const;
    USoundBase* GuestCheckoutSound() const;

    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> WakePoint;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMStoryEditableProp> HomeDoor;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Toothbrush;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> SinkToothbrush;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> FaceBox;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> FaceArt;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> ParcelView;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> DayClerk;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> NightClerk;
    UPROPERTY(EditInstanceOnly, Category="Shop Lighting") TObjectPtr<ALight> NightClerkLight;
    /** Position at which the invisible customer first leaves a footprint. */
    UPROPERTY(EditInstanceOnly, meta=(DisplayName="Visitor starting mark")) TObjectPtr<ASkeletalMeshActor> EntranceVisitor;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> NightSky;
    UPROPERTY(EditInstanceOnly) TObjectPtr<ALight> NeutralMoon;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> MoonShadows;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<ALight>> DayLights;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<ALight>> StreetLights;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<ALight>> StoreLights;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AAmbientSound>> DayAmbience;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> EntryChime;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> ScanSound;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UStaticMesh> PrintMesh;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UMaterialInterface> PrintMaterial;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UMaterialInterface> LatestPrintMaterial;
    UPROPERTY(EditInstanceOnly) FVector HomeExit;
    UPROPERTY(EditInstanceOnly) FVector StoreEntry;
    UPROPERTY(EditInstanceOnly) TArray<FVector> FootstepPath;
    UPROPERTY(EditInstanceOnly) TArray<FVector> ChaseCorners;
    UPROPERTY(EditInstanceOnly) FVector2D StoreSize = FVector2D(760, 720);
    /** The store front looks toward -Y (true since the 2026-12-02 move beside the villa) or +Y. */
    UPROPERTY(EditInstanceOnly) bool bStoreFacesNegativeY = false;
    /** +1 or -1: the sign of "out of the store" along Y. */
    double StoreOut() const { return bStoreFacesNegativeY ? -1.0 : 1.0; }
    UPROPERTY(EditInstanceOnly, meta=(DisplayName="Maximum Street Chase Speed", ClampMin="100", Units="cm/s")) float ChaseSpeed = 460.f;
    UPROPERTY(EditInstanceOnly, meta=(ClampMin="100", Units="cm/s")) float CheckoutChaseSpeed = 325.f;
    UPROPERTY(EditInstanceOnly) FLinearColor StreetRed = FLinearColor(1.f, .115f, .10f);
    UPROPERTY(EditInstanceOnly, Category="Shop Lighting", meta=(Units="EV"))
    float ShoppingExposureBias = -2.00f;
    UPROPERTY(EditInstanceOnly, Category="Shop Lighting", meta=(Units="EV"))
    float PursuitExposureBias = -2.20f;

    /** Played when the clerk's scanner beam lands on the shopper. Empty uses the checkout ScanSound. */
    UPROPERTY(EditInstanceOnly, Category="Night Clerk") TObjectPtr<USoundBase> ClerkScanSound;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk") TObjectPtr<UMaterialInterface> ClerkBeamMaterial;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="5", Units="deg/s")) float ClerkTurnSpeed = 75.f;
    /** The beam only "sees" what is this close to its line. */
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="1", ClampMax="45", Units="deg")) float ClerkSightHalfAngle = 9.f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="100", Units="cm")) float ClerkSightRange = 1400.f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="0", ClampMax="180", Units="deg")) float ClerkMaxTurn = 150.f;
    /** With nobody in the beam, it sweeps the store like a searchlight between these offsets. */
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="0", ClampMax="180", Units="deg")) float ClerkSweepHalfAngle = 70.f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="1", Units="deg/s")) float ClerkSweepSpeed = 32.f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="0", Units="s")) float ClerkLoseSightHold = .8f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(Units="cm")) float ClerkBeamHeight = 125.f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="0.2", Units="cm")) float ClerkBeamWidth = 1.2f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="0.3", Units="s")) float ClerkBellInterval = 1.6f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="1")) float ClerkAlertSpeedScale = 1.12f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="0", Units="s")) float ClerkAlertSeconds = 1.f;
    /** The bell only hurries a visitor that is still this far away; a close one is already on the shopper. */
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="0", Units="cm")) float ClerkAlertMinDistance = 300.f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(Units="cm")) float ClerkEyeHeight = 158.f;
    /** Where the clerk holds the toothbrush it took: forward toward the counter, side, up from its feet. */
    UPROPERTY(EditInstanceOnly, Category="Night Clerk") FVector ClerkHoldOffset = FVector(38.f, 0.f, 98.f);
    /** Seconds after the scan before the shopper speaks, then before the entrance chime. */
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="0", Units="s")) float RobotLineDelay = .7f;
    UPROPERTY(EditInstanceOnly, Category="Night Clerk", meta=(ClampMin="0", Units="s")) float ChimeAfterRobotLine = .95f;
    /** The footprints have no eyes: they only go where the scanner marked the shopper. */
    UPROPERTY(EditInstanceOnly, Category="Footprints") bool bVisitorIsBlind = true;
    /** After searching the last marked spot this long, the visitor walks back to guard the entrance. */
    UPROPERTY(EditInstanceOnly, Category="Footprints", meta=(ClampMin="0", Units="s")) float VisitorIdleBeforeGuard = 3.f;
    UPROPERTY(EditInstanceOnly, Category="Footprints", meta=(ClampMin="0.1")) float VisitorGuardSpeedScale = .55f;

protected:
    virtual void BeginPlay() override;

private:
    enum class EPhase : uint8
    {
        Day, FallingAsleep, Shopping, Paid, FootprintSequence, Chase, Caught,
        DoorClosed, BrushPlaced, WantsToRest, BedReady, Finished
    };
    EPhase Phase = EPhase::Day;
    float PhaseSeconds = 0.f;
    struct FShopLine
    {
        const TCHAR* Key;
        const TCHAR* Fallback;
        float Duration;
    };
    TArray<FShopLine> PendingLines;
    int32 PrintedSteps = 0;
    int32 PackingTake = 0;
    FVector CustomerLocation;
    FVector CustomerFacing;
    FVector ChaseTarget;
    FVector LastKnownPosition;
    FVector LastSeenDirection;
    FVector AisleSearchEnd;
    bool bHasSight = false;
    bool bSearchingAisle = false;
    float RepathIn = 0.f;
    FVector LastFootstep;
    double NextFootstepSoundAt = 0.0;
    TArray<TArray<float>> CornerDistances;
    TArray<FVector> PursuitCorners;
    bool bCarryingBrush = false;
    bool bCommentedAtDoor = false;
    bool bCommentedInside = false;
    bool bFoundBrush = false;
    bool bAddressedCounter = false;
    bool bOutsideChase = false;
    bool bDoorPatrol = false;
    bool bCaughtLeavingRefuge = false;
    bool bCaughtByGuest = false;
    bool bInputLocked = false;
    bool bParcelViewActive = false;
    int32 PatrolIndex = 0;
    bool bSaidRobot = false;
    bool bClerkSeesPlayer = false;
    bool bVisitorGuarding = false;
    float ClerkSweepDirection = 1.f;
    double ClerkLastSawAt = -100.0;
    double SearchArrivedAt = -1.0;
    UPROPERTY(VisibleAnywhere, Category="Night Clerk") TObjectPtr<UStaticMeshComponent> ScannerBeam;
    UPROPERTY(VisibleAnywhere, Category="Night Clerk") TObjectPtr<UStaticMeshComponent> ScannerDot;
    float ClerkYawOffset = 0.f;
    float ClerkBaseYaw = 0.f;
    float ClerkAlertLeft = 0.f;
    double NextClerkBellAt = 0.0;
    FRotator ClerkOriginalRotation;
    TWeakObjectPtr<AKMSundayShopInteraction> PayPoint;
    FRotator CheckoutViewRotation;
    float CheckoutViewFov = 80.f;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> Prints;
    UPROPERTY(Transient) TObjectPtr<UInstancedStaticMeshComponent> CurrentPrints;
    UPROPERTY(VisibleAnywhere, Category="Return home") TObjectPtr<UKMSundayHomeThresholdComponent> ReturnDoor;
    UPROPERTY(VisibleAnywhere, Category="Shop Lighting") TObjectPtr<UBoxComponent> StoreExposureBounds;
    UPROPERTY(VisibleAnywhere, Category="Shop Lighting") TObjectPtr<UPostProcessComponent> StoreExposure;
    TArray<float> OriginalAmbienceVolumes;
    FTransform BrushOnShelf;

    void ChangePhase(EPhase Next);
    void ShowNight();
    void SetNightStreetLights();
    void OnNightLevelAdded(ULevel* AddedLevel, UWorld* World);
    FDelegateHandle NightLevelAdded;
    void ResetAttempt(AKMStoryMode& Mode, bool bRetry);
    void SetStoreLighting(bool bPursuit);
    void PlaceVisitorAtEntrance();
    void UpdateShopping(const APawn& Player, const AKMStoryMode& Mode);
    void QueueBrushFound();
    void QueueCounterGreeting();
    void ShowPendingLine(AKMStoryMode& Mode);
    void BeginFootprintSequence(APlayerController& Controller, AKMStoryMode& Mode);
    void UpdateFootprintSequence(APawn& Player, APlayerController& Controller, AKMStoryMode& Mode);
    void UpdateChase(APawn& Player, APlayerController& Controller, AKMStoryMode& Mode, float DeltaSeconds);
    void UpdateClerkWatch(const APawn& Player, AKMStoryMode& Mode, float DeltaSeconds);
    bool ClerkCanSee(const APawn& Player) const;
    FVector ScannerOrigin() const;
    FVector ScannerDirection() const;
    void UpdateScannerBeam(const APawn& Player, bool bVisible);
    void ClerkTakesBrush();
    void ResetClerk();
    void RestoreRefuge(AKMStoryMode& Mode);
    void CatchPlayer(APlayerController& Controller, const TCHAR* Stage);
    void RevealBox();
    void LockInput(APlayerController& Controller, bool bLock);
    void ClearFootprints();
    void LeaveFootstep(AKMStoryMode& Mode, const FVector& At, const FVector& Direction, float Volume);
    bool ClearChaseSegment(const FVector& Start, const FVector& End, const APawn& Player) const;
    void UpdatePursuitTarget(const APawn& Player, const FVector& PlayerFloor);
    void BuildChaseGraph(const APawn& Player);
    FVector FindChaseTarget(const FVector& Destination, const APawn& Player) const;
};

UCLASS()
class KILLMOS_API AKMSundayShopInteraction : public AKMStoryEditableProp
{
    GENERATED_BODY()

public:
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMSundayShop> Encounter;
    UPROPERTY(EditInstanceOnly) EKMSundayShopAction ShopAction = EKMSundayShopAction::Rest;

    virtual FString EditablePrompt() const override;
    virtual const AActor* InteractionSurface() const override;
    virtual bool UseIndependently(AKMStoryMode* Mode) override;
    virtual void BeginPlay() override;
};
