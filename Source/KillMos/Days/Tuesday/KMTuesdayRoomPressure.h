#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KMTuesdayRoomPressure.generated.h"

class UAnimSequence;
class USkeletalMeshComponent;
class UStaticMesh;
class UStaticMeshComponent;
class ULightComponent;
class UMaterialInterface;
class UPointLightComponent;
class UPrimitiveComponent;
class USpotLightComponent;
class USoundAttenuation;
class USoundBase;

UCLASS(NotPlaceable)
class AKMTuesdayRoomPressure : public AActor
{
    GENERATED_BODY()

public:
    AKMTuesdayRoomPressure();
    void Prepare(const FVector& Bed, const FVector& Window, USkeletalMeshComponent* Silhouette, UAnimSequence* IdlePose);
    void Advance(float DeltaSeconds, int32 SentAwayCount, bool bInside, bool bOccupied, const FVector& Player,
        const FVector& ViewLocation, const FVector& ViewForward);
    void BeginSettling();
    void PauseEffects() { bEffectsPaused=true; }
    void SettleWhenReady(int32 SentAwayCount);
    void Reset();

private:
    struct FRoomLight
    {
        TWeakObjectPtr<ULightComponent> Component;
        float Intensity;
    };
    struct FEye
    {
        UStaticMeshComponent* Surface;
        float Height;
        float Offset;
        bool bVoid;
    };

    FVector BedPosition;
    FVector TrailCursor;
    FVector PreviousBearing = FVector::ZeroVector;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> RoomShell;
    TArray<FRoomLight> RoomLights;
    TArray<FEye> Eyes;
    TArray<UStaticMeshComponent*> VoidSurfaces;
    TArray<UStaticMeshComponent*> Footprints;
    TArray<UStaticMeshComponent*> Handprints;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> Glimpse;
    UPROPERTY() TObjectPtr<UPointLightComponent> MoonBounce;
    UPROPERTY() TObjectPtr<USpotLightComponent> MoonWindow;
    UPROPERTY() TObjectPtr<UStaticMesh> Plane;
    UPROPERTY() TObjectPtr<UMaterialInterface> EyeMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> FootMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> HandMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> VoidMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> DeepFloorMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> GhostMaterial;
    UPROPERTY() TObjectPtr<USoundBase> Thump;
    UPROPERTY() TObjectPtr<USoundBase> Scratch;
    UPROPERTY() TObjectPtr<USoundBase> Arc;
    UPROPERTY() TObjectPtr<USoundBase> PowerDrop;
    UPROPERTY() TObjectPtr<USoundBase> GlimpseRustle;
    UPROPERTY() TObjectPtr<USoundBase> WallHush;
    UPROPERTY() TObjectPtr<USoundBase> BareStep;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> RoomAttenuation;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> TrailAttenuation;
    float PhaseTime = 0.f;
    float TrailTime = -1.f;
    float NextPrint = 0.f;
    float LastPrintAt = 0.f;
    float TrailEndAt = -1.f;
    float GlimpseUntil = 0.f;
    float GlimpseReadyAt = 0.f;
    float SilhouetteYaw = 0.f;
    float InspectPrevious = -1.f;
    float LampFactor = 1.f;
    float SettlingFrom = 1.f;
    float SettlingTime = -1.f;
    int32 Stage = 0;
    int32 StampedCount = 0;
    bool bTrailReached = false;
    bool bTrailShown = false;
    bool bEffectsPaused = false;
    bool bReducedFlash = false;

    UStaticMeshComponent* Surface(UMaterialInterface* Material, const FVector& Position, const FRotator& Rotation,
        float Width, float Height);
    void SetLamp(float Factor);
    void PlayRoomCue(USoundBase* Sound, const FVector& Position, float Volume, float Pitch=1.f);
    void UpdateEyes(bool bVoid, float StartDelay=0.f);
    void UpdateGlimpse(const FVector& Player, const FVector& ViewLocation, const FVector& ViewForward, bool bOccupied);
    void UpdateTrail(float DeltaSeconds, const FVector& Player);
    void SetVoidVisible(bool bVisible);
    void ClearTrail();
};
