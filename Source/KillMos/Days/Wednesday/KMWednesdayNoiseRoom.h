#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KMWednesdayNoiseRoom.generated.h"

class AKMStoryCharacter;
class AKMStoryEditableProp;
class AKMStoryMode;
class UAnimSequence;
class UAudioComponent;
class UBoxComponent;
class UMaterialInterface;
class UMaterialInstanceDynamic;
class UPostProcessComponent;
class UPrimitiveComponent;
class UProceduralMeshComponent;
class USceneCaptureComponent2D;
class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class USoundBase;
class UTextureRenderTarget2D;

USTRUCT()
struct FKMNoiseMonitor
{
    GENERATED_BODY()

    UPROPERTY() TObjectPtr<USceneComponent> Cabinet;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> Body;
    UPROPERTY() TObjectPtr<UAnimSequence> Gait;
    FVector Rest=FVector::ZeroVector;
    float WakeTime=0.f;
    float RiseAge=-1.f;
    float Heading=0.f;
    float FloorHeight=32.f;
    float RestHeightRatio=1.f;
    float StrideYaw=0.f;
    float RushUntil=0.f;
    bool bTouching=false;
};

UCLASS()
class KILLMOS_API AKMWednesdayNoiseRoom : public AActor
{
    GENERATED_BODY()

public:
    AKMWednesdayNoiseRoom();
    virtual void Tick(float DeltaSeconds) override;
    void Advance(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt);
    bool CanPourWater(const AKMStoryCharacter& Player) const;
    bool TryPourWater(AKMStoryMode& Mode,AKMStoryCharacter& Player);

private:
    enum class EStage { Villa, Pull, Room, Capture, Pour, Return, VillaAgain };
    enum class EPicture { Color, Warning, Monochrome };
    inline static const FVector ExitPosition{-190,-635,0};
    inline static const FVector BroadcastHome{-1535,-240,420};
    static constexpr float EscapeWidth=135.f;
    static constexpr float EscapeHeight=250.f;
    static constexpr float EscapeThickness=10.f;
    UPROPERTY() TObjectPtr<AKMStoryEditableProp> Door;
    UPROPERTY() TObjectPtr<USceneComponent> Room;
    UPROPERTY() TObjectPtr<USceneComponent> CeilingMonitor;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CeilingGlass;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WaterDrops;
    FVector PourOrigin=FVector::ZeroVector;
    double WaterPromptAt=0.;
    bool bWaterHintShown=false;
    UPROPERTY() TObjectPtr<USceneComponent> CapturePlayer;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> CaptureCamera;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> CaptureTarget;
    UPROPERTY() TObjectPtr<UMaterialInterface> LiveScreenMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> LiveScreen;
    UPROPERTY() TObjectPtr<class AKMRuleDoor> EscapeDoor;
    // Frame, casing and fittings added around the escape door; removed when a capture resets the puzzle.
    UPROPERTY() TArray<TObjectPtr<UPrimitiveComponent>> EscapeDressing;
    // The opened escape door shows the real corridor outside 203 through a screen-space window.
    UPROPERTY() TObjectPtr<UStaticMeshComponent> CorridorWindow;
    UPROPERTY() TObjectPtr<USceneCaptureComponent2D> CorridorCapture;
    UPROPERTY() TObjectPtr<UTextureRenderTarget2D> CorridorTarget;
    UPROPERTY() TObjectPtr<UMaterialInterface> CorridorMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CorridorView;
    TWeakObjectPtr<AKMStoryCharacter> ViewingPlayer;
    UPROPERTY() TArray<TObjectPtr<UProceduralMeshComponent>> DoorPieces;
    UPROPERTY() TArray<TObjectPtr<USceneComponent>> CaptureLimbs;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Portal;
    UPROPERTY() TObjectPtr<UStaticMesh> Cube;
    UPROPERTY() TObjectPtr<UStaticMesh> Plane;
    UPROPERTY() TObjectPtr<UStaticMesh> Sphere;
    UPROPERTY() TObjectPtr<UStaticMesh> FlatTelevision;
    UPROPERTY() TObjectPtr<UStaticMesh> VintageTelevision;
    UPROPERTY() TObjectPtr<UStaticMesh> DesktopMonitor;
    UPROPERTY() TObjectPtr<UMaterialInterface> CRTMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> NoiseMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> ConcreteMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> InfectionMaterial;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> Noise;
    UPROPERTY() TObjectPtr<UPostProcessComponent> Post;
    UPROPERTY() TArray<TObjectPtr<USkeletalMesh>> BodyMeshes;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> Gaits;
    UPROPERTY() TObjectPtr<USoundBase> TVBehindDoor;
    UPROPERTY() TObjectPtr<USoundBase> TVClick;
    UPROPERTY() TObjectPtr<UAudioComponent> DoorTV;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Hand;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> HandMaterial;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> CaptureBodyMaterials;
    UPROPERTY() TArray<FKMNoiseMonitor> Stalkers;
    TArray<FVector> Piles;
    EStage Stage=EStage::Villa;
    EPicture Picture=EPicture::Color;
    float Age=0.f;
    float DoorLook=0.f;
    float SignalBucket=-1.f;
    float CaptureInterval=0.f;
    float AlignmentTime=0.f;
    FVector PreviousEscapePosition=FVector::ZeroVector;
    float CaptureWalkPhase=0.f;
    float PictureAge=0.f;
    float Infection=0.f;
    float StepQuiet=0.f;
    float ContactCooldown=0.f;
    float HandAge=-1.f;
    // Seconds spent with the whole view under noise; the capture waits for FullNoiseGrace.
    float FullNoiseAge=-1.f;
    float StillAge=0.f;
    int32 Blackouts=0;
    int32 HandShows=0;
    int32 MonochromeMoves=0;
    bool bEyesOnMonitor=false;
    bool bWorkIntroduced=false;
    bool bLogMentioned=false;
    bool bCleaningMentioned=false;
    bool bMopReturnMentioned=false;
    bool bNightReturnMentioned=false;
    bool bBroadcastDoorNoticed=false;
    bool bLookingDuringMonochrome=false;
    bool bMovedThisBlackout=false;
    bool bMovingInMonochrome=false;
    FVector PreviousFeet=FVector::ZeroVector;
    FVector2D BroadcastAim=FVector2D::ZeroVector;
    FRotator MonochromeStartedAim=FRotator::ZeroRotator;
    FVector PullStart=FVector::ZeroVector;
    FRotator PullAim=FRotator::ZeroRotator;

    void Find203();
    void UpdateVilla(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt);
    void StartPull(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void EnterRoom(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void BuildRoom();
    void ResetRoom(AKMStoryCharacter& Player);
    void SetupLiveMonitor();
    void SetupProjectedDoor();
    bool ProjectedDoorMatches(float& PixelError) const;
    void ShowRebuiltDoor();
    bool CrossedEscapeDoor(const FVector& Relative);
    void SetupHand(AKMStoryCharacter& Player);
    void UpdateRoom(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt);
    bool AimingAtCeilingTV(const AKMStoryCharacter& Player,double HorizontalRange) const;
    void UpdatePour(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void StartReturn(AKMStoryCharacter& Player);
    void UpdatePicture(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt);
    void UpdateInfection(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt);
    bool CheckStalkers(AKMStoryMode& Mode,AKMStoryCharacter& Player,const FVector& Relative,float Dt);
    void AddInfection(AKMStoryMode& Mode,float Amount,const TCHAR* Source);
    void FinishHand();
    void UpdateMonitor(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt);
    void SpawnEscapeDoor(AKMStoryMode& Mode,const AKMStoryCharacter& Player);
    void RemoveEscapeDoor(AKMStoryMode& Mode);
    void RespawnAt203(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void DressDoorLeaf(USceneComponent& Parent,const FVector& Origin,double Width,double Height,double Thickness,
        double MinY,double MaxY,bool bCaptureOnly,UMaterialInterface* Leaf,TArray<TObjectPtr<UPrimitiveComponent>>* Track);
    void SetupCorridorWindow();
    void UpdateCorridorWindow(AKMStoryCharacter& Player);
    void LeaveRoom(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void UpdateStalker(FKMNoiseMonitor& Stalker,const FVector& Player,float Dt);
    UStaticMeshComponent* Part(USceneComponent& Parent,UStaticMesh* Mesh,const FVector& At,
        const FVector& Scale,int32 Pattern,const FLinearColor& Tint,int32 Seed=0);
    USceneComponent* Monitor(const FVector& At,const FRotator& Rotation,float Scale,int32 Pattern,int32 Seed,
        UStaticMeshComponent** OutGlass=nullptr,int32 BodyStyle=INDEX_NONE);
};
