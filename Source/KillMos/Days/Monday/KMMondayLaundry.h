#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraTypes.h"
#include "KMStoryEditableProp.h"
#include "KMMondayLaundry.generated.h"

class AKMStoryCharacter;
class AKMStoryMode;
class APlayerCameraManager;
class APlayerController;
class UAudioComponent;
class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;
class UMaterialInterface;
class USoundBase;
class UStaticMesh;
class AKMMondayLaundryAction;

UENUM()
enum class EKMLaundryAction : uint8 { StoppedDoor, TakeHandle, Valve, RunningDoor, MainDoor, RuleNote };

UCLASS()
class KILLMOS_API AKMMondayLaundry : public AActor
{
    GENERATED_BODY()

public:
    AKMMondayLaundry();
    virtual void Tick(float Dt) override;
    virtual void CalcCamera(float Dt, FMinimalViewInfo& View) override;
    bool Rest(AKMStoryMode& Mode);
    bool UseLaundryAction(EKMLaundryAction Action, AKMStoryMode& Mode);
    FString LaundryPrompt(EKMLaundryAction Action, const AKMStoryMode& Mode) const;
    void OnRuleNoteClosed(AKMStoryMode& Mode);

    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMStoryEditableProp> Door;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Recovery;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Pillow;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Water;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> ServiceWater;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> NightBackdrop;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> ValveHandle;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> ValveIndexMark;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> ValveSocket;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> LooseHandle;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Drum;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMMondayLaundryAction> ValveAction;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMMondayLaundryAction> MainWasherAction;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> StoppedDoor;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> DayWall;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> ExtensionWater;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> WaterJet;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> NightRoomActors;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> RunningDrums;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AKMMondayLaundryAction>> RunningDoors;
    UPROPERTY(EditInstanceOnly) TArray<FVector> WheelPullPath;
    UPROPERTY(EditInstanceOnly) TArray<FVector> PlayerPullRoute;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> WasherDrumView;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> CapturePorthole;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> CaptureDrumParts;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<AActor>> WasherFrontParts;
    UPROPERTY(EditInstanceOnly) FVector ExtensionDrain;
    UPROPERTY(EditInstanceOnly) FVector ExtensionPoolMin;
    UPROPERTY(EditInstanceOnly) FVector ExtensionPoolMax;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UMaterialInterface> Flesh;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> DrumLoop;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> Thump;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> Vibration;
    UPROPERTY(EditInstanceOnly) FVector PoolMin;
    UPROPERTY(EditInstanceOnly) FVector PoolMax;
    UPROPERTY(EditInstanceOnly) FVector Drain;
    UPROPERTY(EditInstanceOnly) FVector Glass;
    UPROPERTY(EditInstanceOnly) FVector RoomEntry;
    UPROPERTY(EditInstanceOnly) FVector ServicePoolMin;
    UPROPERTY(EditInstanceOnly) FVector ServicePoolMax;
    UPROPERTY(EditInstanceOnly) FVector ServiceDrain;
    UPROPERTY(EditInstanceOnly) TArray<FName> SharedPartsToHide;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UStaticMesh> OverlappingFacadeMesh;
    UPROPERTY(EditInstanceOnly) TArray<FVector> HandCorners;
    UPROPERTY(EditInstanceOnly) float RiseSeconds=44.f;

protected:
    virtual void BeginPlay() override;

private:
    struct FStreetTileState
    {
        TWeakObjectPtr<AActor> Actor;
        bool bHidden;
        bool bCollisionEnabled;
    };
    TArray<FStreetTileState> OverlappingStreetTiles;

    enum class EState : uint8 { Day, Nap, Ready, Flood, Draining, Released, Dragged, Caught, Complete };
    EState State=EState::Day;
    float Age=0.f;
    float MainWasherOpenedAt=-1.f;
    float ReachAge() const { return MainWasherOpenedAt<0.f ? -1.f : Age-MainWasherOpenedAt; }
    bool bBasketQuestionSpoken=false;
    bool bSaidGoodnight=false;
    bool bDoorReactionPending=false;
    bool bDoorNoticed=false;
    int32 FloodReaction=0;
    bool bReactedToGrip=false;
    bool bNoticedMissingHandle=false;
    bool bReactedToRuleAtNight=false;
    bool bReactedToExtension=false;
    bool bWaterVeil=false;
    bool bChaseLogged=false;
    bool bDeepChaseLogged=false;
    bool bWheelSank=false;
    float GoodnightUntil=0.f;
    float Surface=0.f;
    float FillProgress=0.f;
    float SubmergedTime=0.f;
    float NoiseUntil=0.f;
    float NextChaseSound=0.f;
    float WasherLashStart=-10.f;
    FVector WasherLashOrigin=FVector::ZeroVector;
    FVector WasherLashDirection=FVector::ForwardVector;
    float DrainFrom=0.f;
    float NextVisual=0.f;
    int32 Grips=0;
    int32 OpenedWashers=0;
    float ResistFor=0.f;
    float NextDragSound=0.f;
    float NextPullAim=0.f;
    int32 PullZone=INDEX_NONE;
    int32 LastPullPressure=0;
    FVector PullAim=FVector::ZeroVector;
    float ValveDegrees=0.f;
    float TurnInputSeconds=0.f;
    float FlowRate=1.f;
    float AttemptStarted=0.f;
    double AttemptRealStarted=0.;
    bool bMounted=false;
    bool bValveInputArmed=false;
    bool bTurning=false;
    bool bStoppedDoorOpen=false;
    FMinimalViewInfo RestStart;
    FMinimalViewInfo CatchView;
    FTransform WasherHandleTransform;
    FRotator ValveOpenRotation;
    FRotator DoorClosedRotation;
    FVector FullJetScale;
    FVector HandLocation=FVector::ZeroVector;
    FVector HandAim=FVector::ZeroVector;
    FRotator HandHeading=FRotator::ZeroRotator;
    float HandSpeed=0.f;
    float HandRepathIn=0.f;
    float GripUntil=0.f;
    float NextGripAt=0.f;
    int32 GrippingHand=INDEX_NONE;
    TArray<FVector,TFixedAllocator<28>> Tail;
    TArray<FVector> FleshVertices;
    TArray<FVector> FleshNormals;
    TArray<FLinearColor> FleshColors;
    TArray<int32> FleshTriangles;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Tendrils;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> FleshSurface;
    UPROPERTY() TObjectPtr<UAudioComponent> WasherAudio;
    UPROPERTY() TObjectPtr<UAudioComponent> LeakAudio;
    UPROPERTY() TObjectPtr<UAudioComponent> ValveAudio;

    void SetState(EState Next);
    void SetWater(float Level);
    void ResetFloodAttempt(AKMStoryMode& Mode);
    void ResetHand();
    void UpdateMissingWheel(AKMStoryMode& Mode);
    void NoticeMissingWheel(AKMStoryMode& Mode);
    void NoticeLockedDoor();
    void HideBlockedParts();
    int32 GripPressure() const;
    FVector FindPullAim(const AKMStoryCharacter& Player) const;
    float ApplyGripPull(AKMStoryCharacter& Player, AKMStoryMode& Mode, float Dt);
    void BeginWasherCapture(AKMStoryCharacter& Player, AKMStoryMode& Mode, APlayerController& Controller);
    void ShowWasherInterior(bool bShow);
    FVector GripPalm(const AKMStoryCharacter& Player, int32 Index) const;
    void UpdateSubmersion(AKMStoryCharacter& Player, AKMStoryMode& Mode, APlayerCameraManager& Camera, float Dt);
    void SetExtensionOpen(bool bOpen);
    void SetStreetOverlapHidden(bool bHide);
    void SetLeakRate(float Rate);
    void LogLaundryPhase(const TCHAR* Phase) const;
    void TurnValve(AKMStoryCharacter& Player, AKMStoryMode& Mode, float Dt);
    float WaterSurfaceAt(const FVector& Position) const;
    float WaterAtFeet(const AKMStoryCharacter& Player) const;
    bool HasWetFootstep(const AKMStoryCharacter& Player) const;
    bool IsSafeRaised(const AKMStoryCharacter& Player) const;
    bool HandPathOpen(const FVector& Start, const FVector& End) const;
    FVector FindHandAim(const FVector& Destination) const;
    FVector ShortHandTip(int32 Side) const;
    void TryGrip(int32 Hand, const FVector& Tip, const AKMStoryCharacter& Player, AKMStoryMode& Mode);
    void MoveHand(AKMStoryCharacter& Player, AKMStoryMode& Mode, float Dt);
    void ReactToFlood(AKMStoryCharacter& Player, AKMStoryMode& Mode);
    void UpdateTendrils(const AKMStoryCharacter& Player);
    void AppendFleshTube(TConstArrayView<FVector> Controls, double BaseRadius, double TipRadius, double Phase=0.);
    void AppendFleshStrand(const FVector& From, const FVector& To, double Radius);
    void AppendWasherHand();
    void AddFleshFace(int32 A, int32 B, int32 C);

    friend class AKMMondayLaundryAction;
    bool OpenRunningWasher(const FVector& Mouth, const FVector& Direction, AKMStoryMode& Mode);
    FVector WasherLashTip() const;
};

UCLASS()
class KILLMOS_API AKMMondayLaundryAction : public AKMStoryEditableProp
{
    GENERATED_BODY()
public:
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMMondayLaundry> Laundry;
    UPROPERTY(EditInstanceOnly) EKMLaundryAction LaundryAction=EKMLaundryAction::StoppedDoor;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> WasherDoor;
    virtual bool UseIndependently(AKMStoryMode* Mode) override;
    virtual FString EditablePrompt() const override;
    virtual void BeginPlay() override;
    void ResetWasherDoor();

private:
    FRotator ClosedRotation;
    bool bOpened=false;
};

UCLASS()
class KILLMOS_API AKMMondayRest : public AKMStoryEditableProp
{
    GENERATED_BODY()
public:
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMMondayLaundry> Laundry;
    virtual bool UseIndependently(AKMStoryMode* Mode) override;
    virtual FString EditablePrompt() const override;
protected:
    virtual void BeginPlay() override;
};
