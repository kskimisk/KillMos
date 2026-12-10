#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KMSundayMoveInBeats.generated.h"

class ACharacter;
class AKMStoryCharacter;
class AKMStoryMode;
class UStaticMesh;
class UStaticMeshComponent;
class UPoseableMeshComponent;

UCLASS()
class KILLMOS_API AKMSundayMoveInBeats : public AActor
{
    GENERATED_BODY()
public:
    AKMSundayMoveInBeats();
    void Tick(float DeltaSeconds) override;

    UPROPERTY(EditAnywhere, Category="Move-in") TObjectPtr<AActor> VillaLookTarget;
    UPROPERTY(EditAnywhere, Category="Move-in") TObjectPtr<ACharacter> Milly;
    UPROPERTY(EditAnywhere, Category="Move-in") TObjectPtr<AActor> TopStairTrigger;
    UPROPERTY(EditAnywhere, Category="Move-in") FVector StairExtent=FVector(65,100,80);
    UPROPERTY(EditAnywhere, Category="Move-in") TObjectPtr<UStaticMesh> Extinguisher;
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RaisedExtinguisher;
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> MillyLiftPose;
    enum class EViewBeat { None, Villa, Door, Hit };
    EViewBeat ViewBeat=EViewBeat::None;
    bool bVillaShown=false;
    bool bRyanLineStarted=false;
    bool bUnpackLineStarted=false;
    bool bMillyIntroduced=false;
    bool bMillyGreetingStarted=false;
    bool bScreamShown=false;
    float BeatAge=0;
    float StartingFov=90;
    FVector StartingEye;
    FRotator StartingLook;
    FQuat ShoulderStart;
    FQuat ShoulderLiftDelta;
    FName HandBone;
    FName UpperArmBone;

    void StartView(EViewBeat Beat, AKMStoryCharacter& Player, APlayerController& Controller);
    void FinishView(AKMStoryCharacter& Player, APlayerController& Controller);
    void PlayHit(AKMStoryMode& Mode, AKMStoryCharacter& Player, APlayerController& Controller);
};
