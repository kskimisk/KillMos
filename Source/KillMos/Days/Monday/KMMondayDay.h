#pragma once

#include "CoreMinimal.h"
#include "KMQuestDaily.h"
#include "KMMondayDay.generated.h"

class AKMStoryCharacter;
class UMaterialInterface;
class USoundBase;
class UStaticMesh;

UCLASS()
class KILLMOS_API AKMMondayDayUse : public AKMStoryEditableProp
{
    GENERATED_BODY()
public:
    AKMMondayDayUse();
    virtual void BeginPlay() override;
    virtual FString EditablePrompt() const override;
};

UCLASS()
class KILLMOS_API AKMMondayDoorKnock : public AKMMondayDayUse
{
    GENERATED_BODY()
public:
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> KnockSound;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> SubjectDoor;
    virtual const AActor* InteractionSurface() const override { return SubjectDoor; }
    virtual bool UseIndependently(AKMStoryMode* Mode) override;
    virtual FString EditablePrompt() const override;
    virtual void Tick(float Dt) override;
private:
    float Remaining=0.f;
    bool bKnocked=false;
};

UCLASS()
class KILLMOS_API AKMMondayDoorNote : public AKMQuestConversation
{
    GENERATED_BODY()
public:
    AKMMondayDoorNote() { bKeepShortLineOnOnePage=true; }
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> SubjectDoor;
    virtual const AActor* InteractionSurface() const override { return SubjectDoor; }
    virtual bool UseIndependently(AKMStoryMode* Mode) override;
};

UCLASS()
class KILLMOS_API AKMMondayLunchCheckout : public AKMQuestConversation
{
    GENERATED_BODY()
public:
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMQuestShop> Checkout;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMQuestPortableItem> Meal;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> ScanSound;
    UPROPERTY(EditInstanceOnly) int32 Price=4500;
    // A cup ramen bought from the counter menu (its reply sets RamenFact) is also lunch:
    // the clerk scene then starts by itself, no charge, and the cup is handed over as the meal.
    UPROPERTY(EditInstanceOnly) FName RamenFact=TEXT("mon.day.lunch.ramen");
    UPROPERTY(EditInstanceOnly) TObjectPtr<UStaticMesh> RamenMesh;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UMaterialInterface> RamenMaterial;
    UPROPERTY(EditInstanceOnly) FVector RamenScale=FVector(.1f,.1f,.11f);
    virtual void BeginPlay() override;
    virtual bool UseIndependently(AKMStoryMode* Mode) override;
    virtual void Tick(float Dt) override;
private:
    bool bStarted=false;
    bool bReacted=false;
    bool bRamen=false;
    bool HasRamen(const AKMStoryMode* Mode) const;
};

UCLASS()
class KILLMOS_API AKMMondayMicrowave : public AKMMondayDayUse
{
    GENERATED_BODY()
public:
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMQuestPortableItem> Meal;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Tray;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> DoorPivot;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Light;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> DoneSound;
    virtual bool UseIndependently(AKMStoryMode* Mode) override;
    virtual FString EditablePrompt() const override;
    virtual void Tick(float Dt) override;
private:
    float Remaining=0.f;
    FRotator OpenRotation;
};

UCLASS()
class KILLMOS_API AKMMondayLunchSeat : public AKMMondayDayUse
{
    GENERATED_BODY()
public:
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMQuestPortableItem> Meal;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> TableTop;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Stool;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> RestaurantWindow;
    virtual bool UseIndependently(AKMStoryMode* Mode) override;
    virtual FString EditablePrompt() const override;
    virtual void Tick(float Dt) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
    enum class ESeatState { Empty, Seated, Eating, ReadyToStand, Done };
    ESeatState State=ESeatState::Empty;
    TWeakObjectPtr<AKMStoryCharacter> Diner;
    float Remaining=0.f;
    float WindowLightRemaining=0.f;
    bool bSawWindow=false;
    void Stand();
};
