#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Character.h"
#include "Components/ActorComponent.h"
#include "GameFramework/HUD.h"
#include "KMStoryCharacter.generated.h"

class UCameraComponent;
class UAudioComponent;
class UStaticMeshComponent;
class AKMStoryPropActor;
class AKMMondayLaundry;

UENUM()
enum class EKMToolPhase : uint8 { Start, Maintain, Cancel, Complete };

// Hold-F repair on an editable prop (tape over a gap).
UCLASS(ClassGroup=(KillMos))
class KILLMOS_API UKMStoryToolComponent : public UActorComponent
{
    GENERATED_BODY()
public:
    UKMStoryToolComponent();
    virtual void BeginPlay() override;
    virtual void TickComponent(float Dt, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;
    void StartRepair(AKMStoryPropActor* Prop);
    void Cancel(bool Immediate=true);
    bool IsActive() const { return bActive; }
    bool IsRepairing() const { return bActive && RepairTarget.IsValid(); }
    float RepairProgress() const { return RepairTarget.IsValid() ? FMath::Clamp(Elapsed / RepairDuration, 0.f, 1.f) : 0.f; }
    EKMToolPhase Phase = EKMToolPhase::Cancel;
private:
    bool bActive = false;
    float Elapsed = 0.f;
    float RepairDuration = 2.5f;
    TWeakObjectPtr<AKMStoryPropActor> RepairTarget;
    UPROPERTY() TObjectPtr<UAudioComponent> Loop;
};

UCLASS()
class KILLMOS_API AKMStoryCharacter : public ACharacter
{
    GENERATED_BODY()
public:
    AKMStoryCharacter();
    virtual void BeginPlay() override;
    virtual void Tick(float Dt) override;
    virtual void SetupPlayerInputComponent(UInputComponent* Input) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> Camera;
    UPROPERTY(VisibleAnywhere) TObjectPtr<UKMStoryToolComponent> Tool;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="KillMos|Messenger") TObjectPtr<class UKMStoryMessengerComponent> Messenger;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="KillMos|Phone") TObjectPtr<class UKMPhoneDocumentsComponent> PhoneDocuments;
    // Shown in hand while a repair is held.
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HeldTool;
    enum class EInventoryItem { Empty, Extinguisher, WaterBucket, EmptyBucket };
    static constexpr int32 InventorySlotCount=4;
    EInventoryItem InventoryItem(int32 Index) const;
    bool IsInventorySlotSelected(int32 Index) const { return SelectedInventorySlot==Index; }
    bool HasWaterBucket() const { return InventoryItem(0)==EInventoryItem::WaterBucket; }
    bool HasEquippedWaterBucket() const { return HasWaterBucket() && IsInventorySlotSelected(0); }
    void PoseHeldBucket(float PourAlpha);
    float LaundryMovementScale=1.f;
    bool bLaundryWetFeet=false;
    uint8 WetFootstepIndex=0;
    float NextStep = 0.f;
    bool CanAct() const;
    bool CanControlStoryWorld() const;
    bool IsHoldingWorldInteract() const { return bHoldingWorldInteract; }
    bool IsPhoneVisible() const;
    bool IsPhoneCursorActive() const { return bPhoneCursor; }
    void RefreshPhoneInput();
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Movement",meta=(ClampMin="60")) float WalkSpeed=180;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Movement",meta=(ClampMin="60")) float SprintSpeed=340;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Movement",meta=(ClampMin="60")) float CarrySprintSpeed=240;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Movement") float WalkStepInterval=.65f;
    UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="KillMos|Movement") float SprintStepInterval=.4f;
    UPROPERTY(VisibleAnywhere,BlueprintReadOnly,Category="KillMos|Movement") bool bSprinting=false;
    bool CanReach(const AActor* Target, float Range, float MinDot) const;
    AKMStoryPropActor* FocusedProp() const;
    void ClosePauseMenu();
    bool HasPauseMenu() const { return PauseMenu.IsValid(); }
    bool OpenLaundryRuleNote(AKMMondayLaundry& Source);
    bool HasLaundryRuleNote() const { return LaundryRuleNote.IsValid(); }
    void SetSeatedEyeLocation(TOptional<FVector> Location) { SeatedEyeLocation=Location; }
private:
    UPROPERTY() TObjectPtr<UStaticMeshComponent> HeldBucket;
    int32 SelectedInventorySlot=INDEX_NONE;
    float AppliedFieldOfView=-1.f;
    TOptional<FVector> SeatedEyeLocation;
    bool bPhoneCursor=false;
    TSharedPtr<class IInputProcessor> PhoneInput;
    TSharedPtr<class SWidget> PauseMenu;
    TWeakObjectPtr<AKMMondayLaundry> LaundryRuleNote;
    bool CloseLaundryRuleNote();
    bool bDialogueMovementFrozen=false;
    uint8 MovementBeforeDialogue=1;
    uint8 CustomMovementBeforeDialogue=0;
    bool bHoldingWorldInteract=false;
    void DropPortable();
    void ToggleMessenger();
    void OpenPhone();
    void Forward(float Value);
    void Right(float Value);
    void Turn(float Value);
    void Look(float Value);
    void Interact();
    void ReleaseInteract();
    void Fire();
    void ReleaseFire();
    void SelectChoice(int32 Index);
    void SelectChoice1() { SelectChoice(0); }
    void SelectChoice2() { SelectChoice(1); }
    void SelectChoice3() { SelectChoice(2); }
    void SelectChoice4() { SelectChoice(3); }
    void SelectChoice5() { SelectChoice(4); }
    void Pause();
    void QuitStory();
    void RestoreCheckpoint();
    void LatchTuesdayDoor();
    void AnswerTuesdayDoor();
    void RestartStory();
    void ReloadStoryStageSettings();
};

UCLASS()
class KILLMOS_API AKMStoryHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
private:

    UPROPERTY(Transient) TObjectPtr<class UFont> CanvasRuntimeFont;
    float HudScale=1.f;
    double WeekdayHeaderLastFrame=-1.;
    float WeekdayHeaderAge=0.f;
    FName WeekdayHeaderMap;
    void DrawWeekdayHeader(const FString& Stamp,float W,float H,bool bIntro);
    void DrawChoices(const FString& Question,TConstArrayView<FString> Options,float W,float H);
    void DrawStoryHUD();
    void DrawDeathCard(const class AKMStoryMode& Mode,float Opacity);
    FVector2D Measure(const FString& Value,int Size,bool bHeading=false);
    float LineHeight(int Size,bool bHeading=false);
    TArray<FString> Wrap(const FString& Value,int Size,float Width,bool bHeading=false);
    float WrappedText(const FString& Value,FVector2D Pos,int Size,float Width,FLinearColor Color,bool bHeading=false);
    void Panel(FLinearColor Color,float X,float Y,float W,float H);
    void Text(const FString& Value,FVector2D Pos,int Size,FLinearColor Color,bool bHeading=false,bool bShadow=true);
};
