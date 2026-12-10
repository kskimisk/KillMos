#pragma once
#include "CoreMinimal.h"
#include "KMQuestScenes.h"
#include "KMIdentityAuthoring.generated.h"

// A positioned, repeatable voice source. It does not impersonate a messenger account.
UCLASS(Blueprintable)
class KILLMOS_API AKMQuestConditionalVoice : public AActor
{
 GENERATED_BODY()
public:
 AKMQuestConditionalVoice();
 UPROPERTY(VisibleAnywhere,BlueprintReadOnly) TObjectPtr<class UAudioComponent> Audio;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMQuestRequirement> Conditions;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TObjectPtr<class USoundBase> Clip;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float IntervalSeconds=9;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) float Volume=.5f;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CaptionKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName PlayedFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) bool bRepeat=true;
 virtual void Tick(float Dt) override;
private:
 float Age=0;
 bool bPlayed=false,bEnabled=false;
};

