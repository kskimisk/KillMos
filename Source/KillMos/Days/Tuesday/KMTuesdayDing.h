#pragma once

#include "CoreMinimal.h"
#include "Camera/CameraTypes.h"
#include "KMEvasionAuthoring.h"
#include "KMQuestDaily.h"
#include "KMTuesdayDing.generated.h"

class AKMStoryCharacter;
class AKMTuesdayVisitChoice;
class AKMTuesdayRoomPressure;
class USoundBase;
class USoundAttenuation;
class UBoxComponent;
class UPostProcessComponent;
class UCanvas;
class UPoseableMeshComponent;
class UTexture2D;
class UMaterialInterface;

UCLASS()
class KILLMOS_API AKMTuesdayDing : public AActor
{
    GENERATED_BODY()
public:
    AKMTuesdayDing();
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMStoryEditableProp> Door;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMQuestMapExit> Morning;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Bed;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Window;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> PavementMovement;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> Sujin;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> SujinShoes;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> SujinSecondShoe;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AActor> SujinRest;
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMTuesdayVisitChoice> Conversation;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> Knock;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> RepeatedKnock;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> UrgentKnock;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> Bell;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> GlassTap;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> RecedingSteps;
    UPROPERTY(EditInstanceOnly) TObjectPtr<USoundBase> SeoyunScream;
    UPROPERTY(EditInstanceOnly) TObjectPtr<UTexture2D> CaptureFingers;
    // Same index as the visitor keys in StoryText.csv, with Sujin's real introduction last.
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<USoundBase>> DoorVoices;
    UPROPERTY(EditInstanceOnly) TArray<TObjectPtr<USoundBase>> AnswerVoices;
    void BeginPlay() override;

    bool IsSafeSide(const AKMStoryCharacter& Player) const;
    bool CanTalk(const AKMStoryMode& Mode) const;
    bool NearDoor(const AKMStoryCharacter& Player) const;
    FString DoorControls(const AKMStoryCharacter& Player,const AKMStoryMode& Mode) const;
    bool Latch(AKMStoryMode& Mode);
    bool Sleep(AKMStoryMode& Mode);
    bool CanRestAfterScream() const;
    bool ShouldSitBeforeRest() const;
    bool IsWaitingForBedEnding() const;
    void Tick(float Dt) override;
    void CalcCamera(float Dt,FMinimalViewInfo& View) override;
    void DrawCaptureHands(UCanvas& Canvas) const;
private:
    friend class AKMTuesdayVisitChoice;
    enum class EPhase : uint8 { Day, Waiting, Visitor, Leaving, Entering, Midnight, Caught, Asleep };
    enum class EVisitor : uint8 { Basket, Bell, Sujin, Phone, Seoyun };
    enum class EPerson : uint8 { None, SeoyunAndSujin, Sujin };
    EPhase Phase=EPhase::Day;
    bool bParcelNoticed=false;
    bool bAfternoonRestSuggested=false;
    EPerson RealPerson=EPerson::None;
    TArray<EVisitor,TInlineAllocator<4>> Visitors;
    TArray<int32,TInlineAllocator<4>> Minutes;
    int32 Visit=0;
    int32 SentAwayCount=0;
    int32 Clock=22*60+5;
    float Age=0;
    float VisualAge=-1;
    float TalkReadyAt=0.f;
    float ArrivalLineDelay=1.10f;
    FVector VisualOrigin=FVector::ZeroVector;
    FTransform Recovery;
    FMinimalViewInfo CaptureView;
    FVector CaptureDoorViewLocation;
    FVector SitStart;
    FVector SitEye;
    FVector SleepingFaceTarget=FVector::ZeroVector;
    float SitAge=-1.f;
    float BedLookTime=0.f;
    float BedLineUntil=-1.f;
    int32 PanicLine=0;
    FName CaptureOriginalCloseCue;
    bool bCapturePawnCollision=true;
    bool bCalled=false;
    bool bScream=false;
    bool bScreamed=false;
    bool bLatched=false;
    bool bWindowTapped=false;
    bool bSawDoorOpen=false;
    bool bFoodLine=false;
    bool bSujinWalking=false;
    bool bSendingVisitorAway=false;
    bool bSatAfterScream=false;
    int32 Footstep=0;
    UPROPERTY(Transient) TObjectPtr<USoundAttenuation> Attenuation;
    UPROPERTY(Transient) TObjectPtr<AKMTuesdayRoomPressure> RoomPressure;
    UPROPERTY() TArray<TObjectPtr<USoundBase>> PanicVoices;
    UPROPERTY() TObjectPtr<USoundBase> BedEndVoice;
    UPROPERTY() TObjectPtr<UPoseableMeshComponent> SleepingSujin;
    UPROPERTY() TObjectPtr<UMaterialInterface> SleepingSDEyes;
    void Cue(USoundBase* Sound,const FVector& Position,float Volume);
    void SetPhase(EPhase Next);
    void Roll(int32 Seed);
    void BeginNight(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void StartVisit(AKMStoryMode& Mode);
    void RecordDeparture(AKMStoryMode& Mode);
    void FinishVisit(AKMStoryMode& Mode);
    void Catch(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void UpdateCapture(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt);
    void RestartNight(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void Speak(AKMStoryMode& Mode,bool bAnswer);
    void UpdateFalseScream(AKMStoryMode& Mode,float Dt);
    void ShowSleepingSujin(AKMStoryMode& Mode);
    bool BeginBedSit(AKMStoryMode& Mode,AKMStoryCharacter& Player);
    void UpdateBedSit(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt);
    bool HasBedGuest() const;
    void SetSujinWalking(bool bWalking);
    bool IsReal() const;
    FVector DoorCenter() const;
};

UENUM()
enum class EKMTuesdayRoomOperation : uint8 { Latch, Sleep };

UCLASS()
class KILLMOS_API AKMTuesdayRoomUse : public AKMStoryEditableProp
{
    GENERATED_BODY()
public:
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMTuesdayDing> Scene;
    UPROPERTY(EditInstanceOnly) EKMTuesdayRoomOperation Operation=EKMTuesdayRoomOperation::Latch;
    void BeginPlay() override;
    FString EditablePrompt() const override;
    bool UseIndependently(AKMStoryMode* Mode) override;
};

UCLASS()
class KILLMOS_API AKMTuesdayVisitChoice : public AKMQuestChoice
{
    GENERATED_BODY()
public:
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMTuesdayDing> Scene;
    void BeginPlay() override;
    FString EditablePrompt() const override;
    bool UseIndependently(AKMStoryMode* Mode) override;
};

UCLASS()
class KILLMOS_API AKMTuesdayDrinkCheckout : public AKMStoryEditableProp
{
    GENERATED_BODY()
public:
    AKMTuesdayDrinkCheckout();
    UPROPERTY(EditInstanceOnly) TObjectPtr<AKMQuestShop> Checkout;
    UPROPERTY(EditInstanceOnly,meta=(ClampMin="1")) int32 Price=1500;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UBoxComponent> ExposureBounds;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UPostProcessComponent> ShopExposure;
    void BeginPlay() override;
    FString EditablePrompt() const override;
    bool UseIndependently(AKMStoryMode* Mode) override;
};
