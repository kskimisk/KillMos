#pragma once
#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "KMQuestFlow.h"
#include "KMStorySave.generated.h"

// In-memory state carried between the day maps of one play session. This is not a disk save.
UCLASS()
class KILLMOS_API UKMStorySession : public UGameInstanceSubsystem
{
    GENERATED_BODY()
public:
    // Explicitly authored travel evidence handed to the next day's map.
    UPROPERTY() FName PendingQuestTransferFact;
    UPROPERTY() TMap<FName,int32> PendingQuestTravelFacts;
    UPROPERTY() int32 Wallet=-1;
    UPROPERTY() TSet<FName> PaidPlacementFacts;
    UPROPERTY() TMap<FName,int32> ShopReceipts;
};
