#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "KMVisualEncounter.generated.h"

class AKMStoryMode;
class AKMStoryCharacter;
class USpotLightComponent;
class USoundBase;

UENUM(BlueprintType)
enum class EKMEncounterKind : uint8
{
 WorkLight, Visitor, RainWindow, Restaurant, Core
};

UCLASS()
class KILLMOS_API AKMVisualEncounter : public AActor
{
 GENERATED_BODY()

public:
 AKMVisualEncounter();
 UPROPERTY(EditAnywhere, BlueprintReadWrite) EKMEncounterKind Encounter=EKMEncounterKind::WorkLight;
 UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ActiveFact;
 UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ActionFact;
 UPROPERTY(EditAnywhere, BlueprintReadWrite) FName FinalFact;
 UPROPERTY(EditAnywhere, BlueprintReadWrite) FName ReadyFact;
 UPROPERTY(EditInstanceOnly, BlueprintReadWrite) TArray<TObjectPtr<AActor>> Pieces;
 UPROPERTY(EditInstanceOnly, BlueprintReadWrite) TObjectPtr<AActor> Recovery;
 UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector Alternate=FVector::ZeroVector;
 UPROPERTY(EditAnywhere, BlueprintReadWrite) TObjectPtr<USoundBase> Sound;

protected:
 virtual void BeginPlay() override;
 virtual void Tick(float Delta) override;

private:
 void WorkLight(AKMStoryCharacter& Player, bool bActed, bool bFinished, float Delta);
 void Visitor(AKMStoryCharacter& Player);
 void RainWindow(bool bClosed, float Delta);
 void Restaurant(AKMStoryCharacter& Player, bool bTaken, bool bDecoy, float Delta);
 void Core(AKMStoryMode& Mode, AKMStoryCharacter& Player, bool bSevered, bool bFinished, float Delta);
 void MovePiece(int32 Index, FVector Destination);
 void Show(int32 Index, bool bVisible, bool bSolid=false);
 void Retreat(AKMStoryCharacter& Player);

 UPROPERTY(Transient) TObjectPtr<USpotLightComponent> Light;
 TArray<FTransform> Origins;
 float Age=0;
 float Blend=0;
 float DecoyUntil=0;
 int32 LastBeat=INDEX_NONE;
 bool bWasActive=false;
};
