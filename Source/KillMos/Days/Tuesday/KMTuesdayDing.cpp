#include "KMTuesdayDing.h"
#include "KMTuesdayRoomPressure.h"

#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Canvas.h"
#include "Engine/Texture2D.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "EngineUtils.h"
#include "Engine/SkeletalMesh.h"
#include "KMPhoneDocuments.h"
#include "KMStoryMessenger.h"
#include "KMSiteAuthoring.h"
#include "KMStoryCharacter.h"
#include "KMStorySave.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"
#include "Sound/SoundAttenuation.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    const FName Started(TEXT("ding.started"));
    const FName TuesdayDingFinishedFact(TEXT("ding.slept"));
    const FName TuesdayDingChoiceFact(TEXT("ding.answer"));
    const FName LatchFact(TEXT("ding.latched"));
    const FName DrinkDue(TEXT("ding.drink.owed"));
    const FName DrinkBought(TEXT("ding.drink.bought"));
    const FName TextReady(TEXT("ding.seoyun.compose"));
    const FName TextDone(TEXT("ding.seoyun.texted"));
    const FName SeoyunSafe(TEXT("ding.scream.safe"));
    constexpr float ScreamAt=2.25f;
    constexpr float StayInsideSeconds=12.f;
    constexpr float PanicOffsets[]={1.55f,3.50f,4.75f,8.95f};
    const TCHAR* PanicText[]={TEXT("week35.ding.scream.what"),TEXT("week35.ding.scream.wrong"),
        TEXT("week35.ding.scream.help"),TEXT("week35.ding.scream.failed")};
    constexpr float PanicSubtitleLengths[]={1.85f,1.12f,2.02f,2.90f};
    constexpr float DoorTurnDuration=.66f;
    constexpr float DoorCloseAt=.31f;
    constexpr float BreathAt=1.04f;
    constexpr float HandsMeetAt=4.63f;
    constexpr float BlackoutDuration=.25f;
    constexpr float CaptureRetryAt=5.12f;

    struct FCaptureFingerCrop
    {
        float Top;
        float Bottom;
        float Tip;
    };
    constexpr FCaptureFingerCrop FingerCrops[]={
        {0.f,.300f,.813f}, {.300f,.577f,.770f}, {.577f,.832f,.734f}, {.832f,1.f,.608f}
    };

    struct FCaptureFingerMotion
    {
        float EnterAt;
        float CurlAt;
        float SettleAt;
        float EdgeReach;
        float FinalReach;
        float EntryDegrees;
        float FinalDegrees;
        float EntryHeightOffset;
    };
    // The first hand hesitates at the edge. The second enters at a different
    // height and each fingertip closes its gap at a different moment.
    constexpr FCaptureFingerMotion LeftFingerMotion[]={
        {1.35f,2.36f,4.52f,.055f,.644f,-3.8f,-1.10f,-.017f},
        {1.03f,2.15f,4.46f,.105f,.636f, 5.1f, 1.85f, .025f},
        {1.48f,2.55f,4.36f,.066f,.583f,-5.0f,-.75f,.035f},
        {1.72f,2.77f,4.57f,.034f,.481f,-8.0f,-1.75f,.034f}
    };
    constexpr FCaptureFingerMotion RightFingerMotion[]={
        {2.06f,2.64f,4.32f,.071f,.629f, 5.3f,-1.55f,-.031f},
        {1.88f,2.48f,4.55f,.095f,.653f,-4.1f, 1.25f,-.018f},
        {2.26f,2.86f,4.60f,.046f,.589f, 6.8f,-.95f,.019f},
        {2.47f,3.01f,4.48f,.038f,.512f, 3.1f,.65f,.031f}
    };
    const TCHAR* KindKeys[]={TEXT("basket"),TEXT("bell"),TEXT("sujin"),TEXT("phone"),TEXT("seoyun"),TEXT("witness")};
    FName VisitorKey(int32 Index,const TCHAR* Part)
    {
        return FName(*FString::Printf(TEXT("week35.ding.visitor.%s.%s"),KindKeys[Index],Part));
    }
}

AKMTuesdayDing::AKMTuesdayDing()
{
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Night visits")));
    SleepingSujin=CreateDefaultSubobject<UPoseableMeshComponent>(TEXT("Sujin asleep"));
    SleepingSujin->SetupAttachment(RootComponent);
    SleepingSujin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    SleepingSujin->SetCanEverAffectNavigation(false);
    SleepingSujin->SetVisibility(false);
    static ConstructorHelpers::FObjectFinder<USoundBase> What(TEXT("/Game/Story/Week35/Tuesday/Ding/Audio/A_Ding_PanicWhat.A_Ding_PanicWhat"));
    static ConstructorHelpers::FObjectFinder<USoundBase> Wrong(TEXT("/Game/Story/Week35/Tuesday/Ding/Audio/A_Ding_PanicWrong.A_Ding_PanicWrong"));
    static ConstructorHelpers::FObjectFinder<USoundBase> Help(TEXT("/Game/Story/Week35/Tuesday/Ding/Audio/A_Ding_PanicHelp.A_Ding_PanicHelp"));
    static ConstructorHelpers::FObjectFinder<USoundBase> Failed(TEXT("/Game/Story/Week35/Tuesday/Ding/Audio/A_Ding_PanicFailed.A_Ding_PanicFailed"));
    PanicVoices={What.Object,Wrong.Object,Help.Object,Failed.Object};
    static ConstructorHelpers::FObjectFinder<USoundBase> ClosingLine(TEXT("/Game/Story/Week35/Tuesday/Ding/Audio/A_Ding_BedEnd.A_Ding_BedEnd"));
    BedEndVoice=ClosingLine.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> ClosedEyes(TEXT("/Game/Story/Art/PeopleSD/Emily/Expressions/M_EmilyEyesClosed.M_EmilyEyesClosed"));
    SleepingSDEyes=ClosedEyes.Object;
}
void AKMTuesdayDing::BeginPlay()
{
    Super::BeginPlay();
    Attenuation=NewObject<USoundAttenuation>(this);
    Attenuation->Attenuation.AttenuationShapeExtents=FVector(90.f,0.f,0.f);
    Attenuation->Attenuation.FalloffDistance=1050.f;
}

void AKMTuesdayDing::Cue(USoundBase* Sound,const FVector& Position,float Volume)
{
    if(Sound)UGameplayStatics::PlaySoundAtLocation(this,Sound,Position,Volume,1.f,0.f,Attenuation);
}

void AKMTuesdayDing::SetPhase(EPhase Next)
{
    Phase=Next;
    Age=0.f;
}

FVector AKMTuesdayDing::DoorCenter() const
{
    return Door->GetActorTransform().TransformPosition(FVector(0,-Door->DoorWidth*.5f,0));
}

bool AKMTuesdayDing::IsSafeSide(const AKMStoryCharacter& Player) const
{
    return Door && (Player.GetActorLocation().Y-Door->GetActorLocation().Y)>=-12.f;
}

bool AKMTuesdayDing::NearDoor(const AKMStoryCharacter& Player) const
{
    return IsSafeSide(Player) && FVector::DistSquared2D(Player.GetActorLocation(),DoorCenter())<=FMath::Square(142.f);
}

FString AKMTuesdayDing::DoorControls(const AKMStoryCharacter& Player,const AKMStoryMode& Mode) const
{
    if(!NearDoor(Player) || Phase==EPhase::Day || Phase==EPhase::Caught || Phase==EPhase::Entering || Phase==EPhase::Asleep)
        return FString();
    FString Tip;
    if(CanTalk(Mode))Tip=Mode.GetStoryText(TEXT("week35.ding.answer.control"),TEXT("E · 문 안에서 응대하기"));
    if(Door->IsClosed())
    {
        if(!Tip.IsEmpty())Tip+=TEXT("\n");
        Tip+=Mode.GetStoryText(bLatched ? TEXT("week35.ding.unlock.control"):TEXT("week35.ding.latch.control"),FString());
    }
    return Tip;
}

bool AKMTuesdayDing::IsReal() const
{
    if(!Visitors.IsValidIndex(Visit))return false;
    const EVisitor V=Visitors[Visit];
    return (V==EVisitor::Seoyun && RealPerson==EPerson::SeoyunAndSujin) ||
           (V==EVisitor::Sujin && RealPerson!=EPerson::None);
}

void AKMTuesdayDing::Roll(int32 Seed)
{
    FRandomStream Random(Seed);
    const int32 Outcome=Random.RandRange(0,3);
    RealPerson=Outcome<2 ? EPerson::None:Outcome==2 ? EPerson::SeoyunAndSujin:EPerson::Sujin;
    const auto Shuffle=[&](auto& Items)
    {
        for(int32 I=Items.Num()-1;I>0;--I)Items.Swap(I,Random.RandRange(0,I));
    };
    TArray<EVisitor,TInlineAllocator<3>> Tail={
        EVisitor::Seoyun,EVisitor::Sujin,Random.RandRange(0,1)==0 ? EVisitor::Bell:EVisitor::Phone};
    const EVisitor Last=RealPerson==EPerson::Sujin ? EVisitor::Sujin:EVisitor::Seoyun;
    if(RealPerson!=EPerson::None)Tail.Remove(Last);
    Shuffle(Tail);
    Visitors={EVisitor::Basket};
    Visitors.Append(Tail);
    if(RealPerson!=EPerson::None)Visitors.Add(Last);
    Minutes={20,25,30,40};
    Shuffle(Minutes);
}

void AKMTuesdayDing::BeginNight(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    int32 Seed=FMath::Rand();
#if !UE_BUILD_SHIPPING
    if(FParse::Param(FCommandLine::Get(),TEXT("KMDingCheck")))
        FParse::Value(FCommandLine::Get(),TEXT("KMDingSeed="),Seed);
#endif
    Roll(Seed);
    Recovery=Player.GetActorTransform();
    if(PavementMovement){VisualOrigin=PavementMovement->GetActorLocation();PavementMovement->SetActorHiddenInGame(true);}
    if(Sujin)Sujin->SetActorHiddenInGame(true);
    if(SujinRest)
    {
        // The old marker is inside the furnished room's wardrobe.
        FVector Rest=SujinRest->GetActorLocation();
        if(Rest.Equals(FVector(9510,163,Rest.Z),2.f))
            SujinRest->SetActorLocation(FVector(9575,145,Rest.Z));
    }
    if(SujinShoes)SujinShoes->SetActorHiddenInGame(true);
    if(SujinSecondShoe)SujinSecondShoe->SetActorHiddenInGame(true);
    if(Door)Door->SetDoorState(false,true);
    if(Door && Bed && Window && !RoomPressure)
    {
        RoomPressure=GetWorld()->SpawnActor<AKMTuesdayRoomPressure>();
        if(RoomPressure)
        {
            const auto* Resident=Cast<AKMInspectionCompanion>(Sujin);
            RoomPressure->Prepare(Bed->GetActorLocation(),Window->GetActorLocation(),
                Resident ? Resident->GetMesh():nullptr,Resident ? Resident->IdleAnimation.Get():nullptr);
        }
    }
    Mode.QuestFlow->SetFact(TEXT("ding.clock"),Clock);
    SetPhase(EPhase::Waiting);
    FString Order;
    for(EVisitor V:Visitors)Order+=FString::Printf(TEXT("%d"),int32(V));
    UE_LOG(LogTemp,Display,TEXT("KM_DING_ROLL seed=%d outcome=%d order=%s"),Seed,int32(RealPerson),*Order);
}

void AKMTuesdayDing::StartVisit(AKMStoryMode& Mode)
{
    bCalled=bScream=bScreamed=bWindowTapped=bSawDoorOpen=bFoodLine=false;
    bSendingVisitorAway=false;
    PanicLine=0;
    TalkReadyAt=0.f;
    Mode.QuestFlow->SetFact(TuesdayDingChoiceFact,0);
    Mode.QuestFlow->SetFact(TextReady,Visitors[Visit]==EVisitor::Seoyun ? 1:0);
    Mode.QuestFlow->SetFact(TEXT("ding.visit.serial"),Visit+1);
    SetPhase(EPhase::Visitor);
    USoundBase* ArrivalSound=Knock;
    if(Visitors[Visit]==EVisitor::Bell)
        ArrivalSound=Bell;
    else if(Visit>0)
    {
        const int32 LastKnock=Visitors.Num()-(Visitors.Last()==EVisitor::Bell ? 2:1);
        if(Visit==LastKnock && UrgentKnock)ArrivalSound=UrgentKnock;
        else if(RepeatedKnock)ArrivalSound=RepeatedKnock;
    }
    ArrivalLineDelay=ArrivalSound ? FMath::Max(1.10f,ArrivalSound->GetDuration()+.12f):1.10f;
    Cue(ArrivalSound,DoorCenter()+FVector(0,-42,140),.78f);
    UE_LOG(LogTemp,Display,TEXT("KM_DING_VISIT index=%d kind=%d real=%d clock=%d cue=%s"),
        Visit+1,int32(Visitors[Visit]),IsReal(),Clock,*GetNameSafe(ArrivalSound));
}

void AKMTuesdayDing::Speak(AKMStoryMode& Mode,bool bAnswer)
{
    const int32 Index=Visitors[Visit]==EVisitor::Sujin && IsReal() ? 5:int32(Visitors[Visit]);
    const auto& Clips=bAnswer ? AnswerVoices:DoorVoices;
    USoundBase* Clip=Clips.IsValidIndex(Index) ? Clips[Index].Get():nullptr;
    Cue(Clip,DoorCenter()+FVector(0,-48,150),.73f);
    const float Duration=Clip ? FMath::Clamp(Clip->GetDuration()+.15f,2.7f,12.f):2.7f;
    TalkReadyAt=GetWorld()->GetTimeSeconds()+Duration;
    Mode.SayStoryText(VisitorKey(Index,bAnswer ? TEXT("reply"):TEXT("arrival")),FString(),Duration);
}

bool AKMTuesdayDing::CanTalk(const AKMStoryMode& Mode) const
{
    const auto* Player=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
    return Phase==EPhase::Visitor && bCalled && Player && NearDoor(*Player) &&
           GetWorld()->GetTimeSeconds()>=TalkReadyAt;
}

void AKMTuesdayDing::RecordDeparture(AKMStoryMode& Mode)
{
    if(!bSendingVisitorAway)return;
    bSendingVisitorAway=false;
    ++SentAwayCount;
    Mode.QuestFlow->SetFact(TEXT("ding.visit.sent_away"),SentAwayCount);
}

void AKMTuesdayDing::FinishVisit(AKMStoryMode& Mode)
{
    if(Phase==EPhase::Leaving)RecordDeparture(Mode);
    Clock+=Minutes[Visit++];
    Mode.QuestFlow->SetFact(TEXT("ding.clock"),Clock);
    Mode.QuestFlow->SetFact(TEXT("ding.visit.closed"),Visit);
    Mode.QuestFlow->SetFact(TextReady,0);
    SetPhase(Visitors.IsValidIndex(Visit) ? EPhase::Waiting:EPhase::Midnight);
    UE_LOG(LogTemp,Display,TEXT("KM_DING_FINISHED index=%d clock=%d sent_away=%d"),Visit,Clock,SentAwayCount);
}

bool AKMTuesdayDing::Latch(AKMStoryMode& Mode)
{
    if(Phase==EPhase::Day || Phase==EPhase::Caught || Phase==EPhase::Entering ||
       Phase==EPhase::Asleep || Door->bDoorOpen || Door->IsMoving())return false;
    const auto* Player=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
    if(!Player || !NearDoor(*Player))return false;
    bLatched=!bLatched;
    Mode.QuestFlow->SetFact(LatchFact,bLatched ? 1:0);
    Mode.PlayCue(TEXT("DoorLatch"),DoorCenter(),.4f);
    return true;
}

bool AKMTuesdayDing::CanRestAfterScream() const
{
    return !bScream || (Phase==EPhase::Midnight && Age>=3.f);
}

bool AKMTuesdayDing::ShouldSitBeforeRest() const
{
    return (bScream && !bSatAfterScream) || (HasBedGuest() && SitAge<0.f && BedLineUntil<0.f);
}

bool AKMTuesdayDing::HasBedGuest() const
{
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    return Phase==EPhase::Midnight && Mode && Mode->QuestFlow->GetFact(TEXT("ding.sujin.stayed"))>0;
}

bool AKMTuesdayDing::IsWaitingForBedEnding() const
{
    return HasBedGuest() && SleepingSujin->IsVisible() && !ShouldSitBeforeRest();
}

bool AKMTuesdayDing::Sleep(AKMStoryMode& Mode)
{
    auto* Player=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
    if(!bLatched || !Door->IsClosed() || Phase==EPhase::Entering || Phase==EPhase::Caught ||
       Phase==EPhase::Asleep || !CanRestAfterScream() || !Morning || !Player || !IsSafeSide(*Player))return false;
    if(ShouldSitBeforeRest())return BeginBedSit(Mode,*Player);
    if(IsWaitingForBedEnding() && (BedLineUntil<0.f || GetWorld()->GetTimeSeconds()<BedLineUntil))return false;
    SetPhase(EPhase::Asleep);
    if(RoomPressure)RoomPressure->Reset();
    Mode.QuestFlow->SetFact(TextReady,0);
    Mode.QuestFlow->SetFact(TEXT("tue.home"),1);
    Mode.QuestFlow->SetFact(TuesdayDingFinishedFact,1);
    UE_LOG(LogTemp,Display,TEXT("KM_DING_SLEEP clock=%d visits=%d"),Clock,Visit);
    return Morning->UseIndependently(&Mode);
}

bool AKMTuesdayDing::BeginBedSit(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    if(!Bed || !Player.Camera)return false;
    SitStart=Player.GetActorLocation();
    SitEye=Player.Camera->GetComponentLocation();
    SitEye.X=FMath::Min(9675.,SitEye.X+38.);
    SitEye.Y=FMath::Clamp(SitEye.Y,205.,240.);
    SitEye.Z=111.;
    SitAge=0.f;
    BedLookTime=0.f;
    bSatAfterScream=true;
    Player.GetCharacterMovement()->StopMovementImmediately();
    ShowSleepingSujin(Mode);
    Mode.QuestFlow->SetFact(TEXT("ding.bed.sat"),1);
    UE_LOG(LogTemp,Display,TEXT("KM_DING_BED_SIT start=%s eye=%s"),*SitStart.ToCompactString(),*SitEye.ToCompactString());
    return true;
}

void AKMTuesdayDing::UpdateBedSit(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt)
{
    if(Phase==EPhase::Midnight && BedLineUntil>=0.f && GetWorld()->GetTimeSeconds()>=BedLineUntil)
    {
        Sleep(Mode);
        return;
    }
    if(SitAge<0.f)return;
    if(FVector::DistSquared2D(Player.GetActorLocation(),SitStart)>FMath::Square(17.))
    {
        Player.SetSeatedEyeLocation({});
        SitAge=-1.f;
        return;
    }
    if(SitAge<.19f && SitAge+Dt>=.19f)
        Mode.PlayCue(TEXT("Bed"),SitEye-FVector(0,0,52),.57f);
    SitAge+=Dt;
    const float Dip=6.f*FMath::Max(0.f,1.f-FMath::Abs(SitAge-.27f)/.20f);
    Player.SetSeatedEyeLocation(SitEye-FVector(0,0,Dip));
    if(!HasBedGuest() || !SleepingSujin->IsVisible() || BedLineUntil>=0.f || SitAge<.36f || !Player.Camera)return;
    const FVector ToHead=SleepingFaceTarget-Player.Camera->GetComponentLocation();
    const bool bLooking=!Player.IsPhoneVisible() && FVector::DotProduct(
        Player.Camera->GetForwardVector(),ToHead.GetSafeNormal())>.94f;
    BedLookTime=bLooking ? BedLookTime+Dt:0.f;
    if(BedLookTime<.26f)return;
    const float Length=BedEndVoice ? FMath::Max(2.1f,BedEndVoice->GetDuration()+.16f):2.1f;
    BedLineUntil=GetWorld()->GetTimeSeconds()+Length;
    Cue(BedEndVoice,Player.Camera->GetComponentLocation(),.66f);
    Mode.SayStoryText(TEXT("week35.ding.bed.end"),TEXT("하...진짜 잘 자네."),Length);
    UE_LOG(LogTemp,Display,TEXT("KM_DING_BED_END_LINE cue=%s seconds=%.2f"),*GetNameSafe(BedEndVoice),Length);
}

void AKMTuesdayDing::ShowSleepingSujin(AKMStoryMode& Mode)
{
    if(!Sujin || SleepingSujin->IsVisible() || Mode.QuestFlow->GetFact(TEXT("ding.sujin.stayed"))==0)return;
    auto* Resident=Sujin->FindComponentByClass<USkeletalMeshComponent>();
    if(!Resident || !Resident->GetSkeletalMeshAsset())return;
    SleepingSujin->SetSkinnedAssetAndUpdate(Resident->GetSkeletalMeshAsset());
    SleepingSujin->CopyPoseFromSkeletalComponent(Resident);
    SleepingSujin->RefreshBoneTransforms();
    for(int32 Slot=0;Slot<Resident->GetNumMaterials();++Slot)
        SleepingSujin->SetMaterial(Slot,Resident->GetMaterial(Slot));

    constexpr auto Space=EBoneSpaces::ComponentSpace;
    const bool bRocketbox=SleepingSujin->GetBoneIndex(TEXT("Bip01-Head"))!=INDEX_NONE;
    const FName Head=bRocketbox ? TEXT("Bip01-Head") : TEXT("Head");
    if(SleepingSujin->GetBoneIndex(Head)==INDEX_NONE)return;
    const FVector HeadPosition=SleepingSujin->GetBoneLocationByName(Head,Space);
    FVector Forward=FVector::RightVector;
    FVector PillowContact=HeadPosition;
    FVector Face=HeadPosition;
    if(bRocketbox)
    {
        const FVector Eyes=(SleepingSujin->GetBoneLocationByName(TEXT("Bip01-LEye"),Space)+
            SleepingSujin->GetBoneLocationByName(TEXT("Bip01-REye"),Space))*.5;
        Forward=(Eyes-HeadPosition).GetSafeNormal2D();
        if(Forward.IsNearlyZero())return;
        for(const FName Lid : {FName(TEXT("Bip01-LEyeBlinkTop")),FName(TEXT("Bip01-REyeBlinkTop"))})
            SleepingSujin->SetBoneLocationByName(Lid,SleepingSujin->GetBoneLocationByName(Lid,Space)-FVector(0,0,1.03),Space);
        for(const FName Lid : {FName(TEXT("Bip01-LEyeBlinkBottom")),FName(TEXT("Bip01-REyeBlinkBottom"))})
            SleepingSujin->SetBoneLocationByName(Lid,SleepingSujin->GetBoneLocationByName(Lid,Space)+FVector(0,0,.37),Space);
        SleepingSujin->RefreshBoneTransforms();
    }
    else
    {
        // The SD head joint is above the neck. Align the skull and gaze with the pillow and painted eyes.
        PillowContact+=Forward*7.f+FVector(0,0,15.f);
        Face+=Forward*17.f+FVector(0,0,17.f);
        const int32 EyeSlot=SleepingSujin->GetMaterialIndex(TEXT("M_SD_Eye"));
        if(SleepingSDEyes && EyeSlot!=INDEX_NONE)
            SleepingSujin->SetMaterial(EyeSlot,SleepingSDEyes);
    }

    const FQuat Standing=FRotationMatrix::MakeFromXZ(Forward,FVector::UpVector).ToQuat();
    const FQuat OnBack=FRotationMatrix::MakeFromZX(FVector(0,-1,.10),FVector(-.22,0,1)).ToQuat();
    const FQuat Rotation=OnBack*Standing.Inverse();
    const FVector Scale=Resident->GetComponentScale();
    const FVector Pillow(9741,182,64);
    const FTransform SleepingTransform(Rotation,Pillow-Rotation.RotateVector(PillowContact*Scale),Scale);
    SleepingSujin->SetWorldTransform(SleepingTransform);
    SleepingFaceTarget=SleepingTransform.TransformPosition(Face);
    SleepingSujin->SetVisibility(true);
    Sujin->SetActorHiddenInGame(true);
    UE_LOG(LogTemp,Display,TEXT("KM_DING_SUJIN_ASLEEP head=%s face=%s rig=%s closed_eyes=%d"),
        *Pillow.ToCompactString(),*SleepingFaceTarget.ToCompactString(),bRocketbox ? TEXT("Rocketbox") : TEXT("SD"),
        bRocketbox || (SleepingSDEyes && SleepingSujin->GetMaterialIndex(TEXT("M_SD_Eye"))!=INDEX_NONE));
}

void AKMTuesdayDing::Catch(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    SetPhase(EPhase::Caught);
    if(RoomPressure)RoomPressure->Reset();
    Mode.ActiveConversation.Reset();
    Player.Messenger->Close();
    Player.PhoneDocuments->Close();
    auto* PC=CastChecked<APlayerController>(Player.GetController());
    Player.DisableInput(PC);
    Player.GetCharacterMovement()->StopMovementImmediately();
    Player.GetCharacterMovement()->DisableMovement();
    bCapturePawnCollision=Player.GetActorEnableCollision();
    Player.SetActorEnableCollision(false);
    CaptureOriginalCloseCue=Door->DoorCloseCue;
    Door->DoorCloseCue=TEXT("MetalDoorHit");
    Player.Camera->GetCameraView(0.f,CaptureView);
    CaptureDoorViewLocation=CaptureView.Location;
    // A short recoil gives the nearby door enough room to stay legible in first person.
    CaptureDoorViewLocation.Y=FMath::Min(CaptureView.Location.Y,DoorCenter().Y-203.);
    PC->SetViewTarget(this);
    UE_LOG(LogTemp,Display,TEXT("KM_DING_CAPTURE_HANDS_BEGIN texture=%s"),*GetNameSafe(CaptureFingers));
    Mode.QuestFlow->AddFact(TEXT("ding.caught"));
    UE_LOG(LogTemp,Display,TEXT("KM_DING_CAUGHT index=%d scream=%d"),Visit+1,bScreamed);
}

void AKMTuesdayDing::CalcCamera(float Dt,FMinimalViewInfo& View)
{
    if(Phase!=EPhase::Caught)
    {
        Super::CalcCamera(Dt,View);
        return;
    }
    View=CaptureView;
    const float Blend=FMath::SmoothStep(0.f,DoorTurnDuration,Age);
    View.Location=FMath::Lerp(CaptureView.Location,CaptureDoorViewLocation,Blend);
    const FVector DoorFocus=DoorCenter()+FVector(0,0,Door->DoorHeight*.57f);
    View.Rotation=FQuat::Slerp(CaptureView.Rotation.Quaternion(),(DoorFocus-View.Location).ToOrientationQuat(),Blend).Rotator();
}

void AKMTuesdayDing::DrawCaptureHands(UCanvas& Canvas) const
{
    if(Phase!=EPhase::Caught)return;
    const double Width=Canvas.ClipX;
    const double Height=Canvas.ClipY;
    if(CaptureFingers)
    {
        constexpr float CropLeft=.102f;
        constexpr float CropRight=.847f;
        constexpr float CropWidth=CropRight-CropLeft;
        // Keep the cut bases beyond the frame even when the fingertips overlap.
        const double SourceWidth=Width*1.055;
        const double TileWidth=SourceWidth*CropWidth;
        for(int32 Side=0;Side<2;++Side)
        {
            const bool bRight=Side==1;
            const auto& Motions=bRight ? RightFingerMotion:LeftFingerMotion;
            const float HeightScale=bRight ? 1.06f:1.08f;
            const float BaseY=bRight ? .017f:-.131f;
            const FLinearColor Shadow=bRight ? FLinearColor(.085f,.125f,.169f):FLinearColor(.103f,.141f,.178f);
            for(int32 Index=0;Index<UE_ARRAY_COUNT(FingerCrops);++Index)
            {
                const auto& Crop=FingerCrops[Index];
                const auto& Motion=Motions[Index];
                if(Age<=Motion.EnterAt)continue;
                const float Enter=FMath::SmoothStep(Motion.EnterAt,Motion.EnterAt+.59f,Age);
                const float Curl=FMath::SmoothStep(Motion.CurlAt,Motion.SettleAt,Age);
                const float AtEdge=FMath::Lerp(-.025f,Motion.EdgeReach,Enter);
                const float Reach=FMath::Lerp(AtEdge,Motion.FinalReach,Curl);
                const double Tip=SourceWidth*(Crop.Tip-CropLeft);
                const double LeftX=Width*Reach-Tip;
                const float Drift=FMath::Sin(Age*4.f+Index*1.7f+Side)*.006f*(1.f-Curl);
                const float Y=BaseY+Crop.Top*HeightScale+Motion.EntryHeightOffset*(1.f-Curl)+Drift;
                const float Shade=1.f-.14f*Curl+.15f*FMath::Sin(PI*Curl);
                const FLinearColor Tint(Shadow.R*Shade,Shadow.G*Shade,Shadow.B*Shade,1.f);
                Canvas.K2_DrawTexture(CaptureFingers,
                    FVector2D(bRight ? Width-LeftX-TileWidth:LeftX,Height*Y),
                    FVector2D(TileWidth,Height*HeightScale*(Crop.Bottom-Crop.Top)),
                    FVector2D(bRight ? CropRight:CropLeft,Crop.Top),FVector2D(bRight ? -CropWidth:CropWidth,Crop.Bottom-Crop.Top),
                    Tint,BLEND_Translucent,FMath::Lerp(Motion.EntryDegrees,Motion.FinalDegrees,Curl),FVector2D(bRight ? 1.:0.,.5));
            }
        }
    }
    const float Black=FMath::SmoothStep(HandsMeetAt,HandsMeetAt+BlackoutDuration,Age);
    if(Black>0.f)
        Canvas.K2_DrawTexture(nullptr,FVector2D::ZeroVector,FVector2D(Width,Height),FVector2D::ZeroVector,
            FVector2D(1,1),FLinearColor(0,0,0,Black),BLEND_Translucent,0.f,FVector2D::ZeroVector);
}

void AKMTuesdayDing::UpdateCapture(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt)
{
    if(Age>=DoorCloseAt && Age-Dt<DoorCloseAt)
        Door->SetDoorState(false,false);
    if(Age>=BreathAt && Age-Dt<BreathAt)
    {
        Mode.PlayCue(TEXT("InnerBreath"),CaptureDoorViewLocation,.54f,true);
        UE_LOG(LogTemp,Display,TEXT("KM_DING_CAPTURE_BREATH door_target_closed=%d"),!Door->bDoorOpen);
    }
    if(Age>=HandsMeetAt && Age-Dt<HandsMeetAt)
        UE_LOG(LogTemp,Display,TEXT("KM_DING_CAPTURE_HANDS_MEET door_closed=%d"),Door->IsClosed());
    if(Age>=CaptureRetryAt)RestartNight(Mode,Player);
}

void AKMTuesdayDing::RestartNight(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    Door->SetDoorState(false,true);
    Door->DoorCloseCue=CaptureOriginalCloseCue;
    Player.SetActorTransform(Recovery,false,nullptr,ETeleportType::TeleportPhysics);
    Player.SetActorEnableCollision(bCapturePawnCollision);
    Player.GetCharacterMovement()->SetDefaultMovementMode();
    auto* PC=CastChecked<APlayerController>(Player.GetController());
    PC->SetControlRotation(Recovery.Rotator());
    PC->PlayerCameraManager->StartCameraFade(1,0,.35f,FLinearColor::Black,false,false);
    PC->SetViewTarget(&Player);
    Player.EnableInput(PC);
    Mode.ShowDeath(TEXT("death.tue.ding"),TEXT("문밖의 손에 끌려 나갔다."),
        TEXT("death.tue.ding.respawn"),TEXT("22:05부터 다시 시작합니다."));
    Visit=0; SentAwayCount=0; Clock=22*60+5;
    bSendingVisitorAway=false;
    bScream=bScreamed=false;
    bSatAfterScream=false;
    SitAge=-1.f;
    BedLineUntil=-1.f;
    BedLookTime=0.f;
    Player.SetSeatedEyeLocation({});
    SleepingSujin->SetVisibility(false);
    bLatched=false;
    VisualAge=-1.f;
    if(PavementMovement)PavementMovement->SetActorHiddenInGame(true);
    if(Sujin)Sujin->SetActorHiddenInGame(true);
    if(SujinShoes)SujinShoes->SetActorHiddenInGame(true);
    if(SujinSecondShoe)SujinSecondShoe->SetActorHiddenInGame(true);
    for(FName Fact:{TuesdayDingChoiceFact,LatchFact,TextReady,DrinkDue,SeoyunSafe,FName(TEXT("ding.sujin.stayed")),FName(TEXT("ding.bed.sat")),
                    FName(TEXT("ding.visit.closed")),FName(TEXT("ding.visit.sent_away")),FName(TEXT("ding.visit.serial"))})
        Mode.QuestFlow->SetFact(Fact,0);
    Mode.QuestFlow->SetFact(TEXT("ding.clock"),Clock);
    Mode.QuestFlow->AddFact(TEXT("ding.retries"));
    SetPhase(EPhase::Waiting);
    UE_LOG(LogTemp,Display,TEXT("KM_DING_RETRY same_order=1"));
}

void AKMTuesdayDing::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    auto* Player=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
    if(!Door || !Mode || !Player || !Mode->UsesQuestDefinition() || Phase==EPhase::Asleep)return;
    if(Phase==EPhase::Day)
    {
        if(Mode->QuestFlow->GetFact(Started)>0 && IsSafeSide(*Player) && !Mode->ActiveConversation.IsValid())
        {
            BeginNight(*Mode,*Player);
            return;
        }
        if(!Player->CanControlStoryWorld() || Player->IsPhoneVisible() ||
            Mode->ActiveConversation.IsValid() || Mode->SubtitleUntil>GetWorld()->GetTimeSeconds())return;
        if(!bParcelNoticed && IsSafeSide(*Player) && Mode->QuestFlow->IsQuestActive(TEXT("ding.day.pick")))
        {
            bParcelNoticed=true;
            Mode->PlayCue(TEXT("DoorKnock"),DoorCenter()+FVector(0,0,95),.48f);
            Mode->SayStoryText(TEXT("week35.ding.day.parcel.notice"),TEXT("택배 왔나?"),2.f);
        }
        else if(!bAfternoonRestSuggested && Mode->QuestFlow->IsQuestActive(TEXT("ding.evening")))
        {
            bAfternoonRestSuggested=true;
            Mode->SayStoryText(TEXT("week35.ding.day.rest.line"),TEXT("오늘 일은 끝났고… 좀 누워 있자."),2.6f);
        }
        return;
    }
    Age+=Dt;
    if(Phase==EPhase::Caught)
    {
        UpdateCapture(*Mode,*Player,Dt);
        return;
    }
    UpdateBedSit(*Mode,*Player,Dt);
    if(Phase==EPhase::Asleep)return;

    if((Phase==EPhase::Visitor && !IsReal()) || (Phase==EPhase::Leaving && bScream))
    {
        if(!IsSafeSide(*Player)){Catch(*Mode,*Player);return;}
    }
    if(RoomPressure && Player->Camera)
    {
        RoomPressure->Advance(Dt,SentAwayCount,IsSafeSide(*Player),
            Player->IsPhoneVisible() || Mode->ActiveConversation.IsValid() ||
                Phase==EPhase::Entering || (Phase==EPhase::Visitor && (!bCalled || GetWorld()->GetTimeSeconds()<TalkReadyAt)),
            Player->GetActorLocation()-FVector(0,0,Player->GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),
            Player->Camera->GetComponentLocation(),Player->Camera->GetForwardVector());
        if(Phase==EPhase::Midnight && Age>=6.f)
        {
            RoomPressure->SettleWhenReady(SentAwayCount);
            ShowSleepingSujin(*Mode);
        }
    }
    if(VisualAge>=0.f && PavementMovement)
    {
        VisualAge+=Dt;
        if(VisualAge>=1.8f){VisualAge=-1.f;PavementMovement->SetActorHiddenInGame(true);}
        else PavementMovement->SetActorLocation(VisualOrigin+FVector(-135.f*VisualAge,12.f*VisualAge,FMath::Sin(VisualAge*9.f)*4.f));
    }

    if(Phase==EPhase::Waiting && Age>=(Visit==0 ? 1.4f:2.35f) && IsSafeSide(*Player))
    {
        StartVisit(*Mode);
        return;
    }
    if(Phase==EPhase::Leaving)
    {
        if(Footstep<3 && Age>=.53f*Footstep)
        {
            const float Distance=65.f+float(Footstep)*98.f;
            Cue(RecedingSteps,DoorCenter()+FVector(Distance,-76,8),.72f-.1f*Footstep);
            ++Footstep;
        }
        if(bScream)UpdateFalseScream(*Mode,Dt);
        else if(Age>=1.65f && IsSafeSide(*Player))FinishVisit(*Mode);
        return;
    }
    if(Phase==EPhase::Entering)
    {
        if(!Sujin || !SujinRest || (Door->IsClosed() && Age<.55f))
        {
            SetSujinWalking(false);
            FinishVisit(*Mode);
            return;
        }
        const FVector Rest=SujinRest->GetActorLocation();
        FVector From=DoorCenter()+FVector(0,-64,0);
        FVector Inside=DoorCenter()+FVector(0,47,0);
        From.Z=Inside.Z=Rest.Z;
        constexpr float AtMat=1.05f, OffMat=1.72f, InsideRoom=3.25f;
        const FVector Pos=Age<AtMat ? FMath::Lerp(From,Inside,Age/AtMat):
            FMath::Lerp(Inside,Rest,FMath::Clamp((Age-OffMat)/(InsideRoom-OffMat),0.f,1.f));
        SetSujinWalking(Age<AtMat || (Age>=OffMat && Age<InsideRoom));
        Sujin->SetActorLocation(Pos);
        Sujin->SetActorRotation((Age<OffMat ? Inside-From:Rest-Inside).Rotation());
        Sujin->SetActorHiddenInGame(Pos.Y<=Door->GetActorLocation().Y);
        if(Age>=1.18f && SujinShoes)SujinShoes->SetActorHiddenInGame(false);
        if(Age>=1.46f && SujinSecondShoe)SujinSecondShoe->SetActorHiddenInGame(false);
        if(Age>=InsideRoom)
        {
            Mode->QuestFlow->SetFact(TEXT("ding.sujin.stayed"),1);
            UE_LOG(LogTemp,Display,TEXT("KM_DING_SUJIN_INSIDE"));
            FinishVisit(*Mode);
        }
        return;
    }
    if(Phase!=EPhase::Visitor)return;
    if(!bSawDoorOpen && Door->bDoorOpen)
    {
        bSawDoorOpen=true;
        UE_LOG(LogTemp,Display,TEXT("KM_DING_DOOR_OPEN same_visit=%d"),Visit+1);
    }
    if(!bCalled && Age>=ArrivalLineDelay && !Mode->ActiveConversation.IsValid() && !Player->IsPhoneVisible())
    {bCalled=true;Speak(*Mode,false);}
    if(bCalled && Visitors[Visit]==EVisitor::Seoyun && !bFoodLine && !Player->IsPhoneVisible() &&
       !Mode->ActiveConversation.IsValid() && Mode->SubtitleUntil<=GetWorld()->GetTimeSeconds() &&
       Mode->QuestFlow->GetFact(TextDone)>0)
    {
        bFoodLine=true;
        Mode->PlayCue(TEXT("VisitorBag"),DoorCenter()+FVector(0,-48,126),.39f);
        Speak(*Mode,true);
        Mode->QuestFlow->SetFact(TEXT("ding.seoyun.spoke"),1);
    }
    if(!bWindowTapped && Window && IsSafeSide(*Player) && !Player->IsPhoneVisible() &&
       FVector::DistSquared2D(Player->GetActorLocation(),Window->GetActorLocation())<FMath::Square(120.f) &&
       FVector::DotProduct(Player->Camera->GetForwardVector(),
           (Window->GetActorLocation()-Player->Camera->GetComponentLocation()).GetSafeNormal())>.74f)
    {
        bWindowTapped=true;
        if(Visit%2==1)Cue(GlassTap,Window->GetActorLocation(),.44f);
        if(PavementMovement){PavementMovement->SetActorLocation(VisualOrigin);PavementMovement->SetActorHiddenInGame(false);VisualAge=0.f;}
        Mode->QuestFlow->AddFact(TEXT("ding.window.looked"));
    }

    if(Mode->ActiveConversation.IsValid())return;
    const int32 Answer=Mode->QuestFlow->GetFact(TuesdayDingChoiceFact);
    if(Answer==0)return;
    Mode->QuestFlow->SetFact(TuesdayDingChoiceFact,0);
    if(Answer==1){Speak(*Mode,false);return;}
    if(Answer==2)
    {
        if(Visitors[Visit]==EVisitor::Seoyun)
        {
            if(Mode->QuestFlow->GetFact(TextDone)>0)Speak(*Mode,true);
            else Mode->SayStoryText(TEXT("week35.ding.visitor.seoyun.wait"),FString(),1.5f);
        }
        else if(Visitors[Visit]!=EVisitor::Sujin)Speak(*Mode,true);
        else if(IsReal())Mode->QuestFlow->SetFact(TEXT("ding.sujin.explained"),1);
        return;
    }
    if(Answer==3)
    {
        if(!Door->bDoorOpen)return;
        if(!IsReal())return; // An invitation alone cannot break the physical boundary.
        if(Visitors[Visit]==EVisitor::Sujin)
        {
            SetPhase(EPhase::Entering);
            return;
        }
    }
    bSendingVisitorAway=Answer==4 || Answer==5;
    bScream=bSendingVisitorAway && IsReal() && Visitors[Visit]==EVisitor::Seoyun;
    if(bScream)Mode->QuestFlow->SetFact(DrinkDue,1);
    Footstep=0;
    if(PavementMovement){PavementMovement->SetActorLocation(VisualOrigin);PavementMovement->SetActorHiddenInGame(false);VisualAge=0.f;}
    SetPhase(EPhase::Leaving);
}

void AKMTuesdayDing::UpdateFalseScream(AKMStoryMode& Mode,float Dt)
{
    if(Age<ScreamAt)return;
    const FVector FarVoice=DoorCenter()+FVector(-420,140,155);
    if(!bScreamed)
    {
        bScreamed=true;
        RecordDeparture(Mode);
        Cue(SeoyunScream,FarVoice,.86f);
        Mode.SayStoryText(TEXT("week35.ding.scream"),FString(),1.55f);
        Mode.QuestFlow->AddFact(TEXT("ding.scream.heard"));
        UE_LOG(LogTemp,Display,TEXT("KM_DING_SCREAM"));
    }
    const float Elapsed=Age-ScreamAt;
    if(Elapsed>=6.86f && Elapsed-Dt<6.86f && RoomPressure)RoomPressure->PauseEffects();
    if(PanicLine<UE_ARRAY_COUNT(PanicOffsets) && Elapsed>=PanicOffsets[PanicLine])
    {
        const int32 Line=PanicLine++;
        const bool bNearDoor=Line==3;
        Cue(PanicVoices[Line],bNearDoor ? DoorCenter()+FVector(0,-35,145):FarVoice,bNearDoor ? .53f:.84f);
        Mode.SayStoryText(PanicText[Line],FString(),PanicSubtitleLengths[Line]);
        UE_LOG(LogTemp,Display,TEXT("KM_DING_PANIC_LINE number=%d cue=%s"),Line+1,*GetNameSafe(PanicVoices[Line]));
    }
    if(Elapsed<StayInsideSeconds)return;
    Mode.QuestFlow->SetFact(SeoyunSafe,1);
    Mode.SayStoryText(TEXT("week35.ding.scream.confirm"),TEXT("서윤 문자: 무슨 일인데?"),3.2f);
    if(RoomPressure)RoomPressure->BeginSettling();
    ShowSleepingSujin(Mode);
    UE_LOG(LogTemp,Display,TEXT("KM_DING_SCREAM_SURVIVED seconds=%.2f"),Elapsed);
    FinishVisit(Mode);
}

void AKMTuesdayDing::SetSujinWalking(bool bWalking)
{
    if(bSujinWalking==bWalking)return;
    bSujinWalking=bWalking;
    if(auto* Resident=Cast<AKMInspectionCompanion>(Sujin))
        if(UAnimSequence* Animation=bWalking ? Resident->WalkAnimation.Get():Resident->IdleAnimation.Get())
            Resident->GetMesh()->PlayAnimation(Animation,true);
}

void AKMTuesdayRoomUse::BeginPlay()
{
    Super::BeginPlay();
    Visual->SetVisibility(false);
    SetActorEnableCollision(false);
}

FString AKMTuesdayRoomUse::EditablePrompt() const
{
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(!Scene || !Mode || !QuestAllowsUse(Mode))return FString();
    if(Operation==EKMTuesdayRoomOperation::Latch && (!Scene->Door || !Scene->Door->IsClosed()))return FString();
    if(Operation==EKMTuesdayRoomOperation::Sleep &&
       (Mode->QuestFlow->GetFact(LatchFact)==0 || !Scene->CanRestAfterScream()))return FString();
    if(Operation==EKMTuesdayRoomOperation::Sleep && Scene->ShouldSitBeforeRest())
        return Mode->GetStoryText(TEXT("week35.ding.bed.sit"),TEXT("침대에 앉기"));
    if(Operation==EKMTuesdayRoomOperation::Sleep && Scene->IsWaitingForBedEnding())return FString();
    const FName Key=Operation==EKMTuesdayRoomOperation::Latch && Mode->QuestFlow->GetFact(LatchFact)>0 ?
        FName(TEXT("week35.ding.unlock.use")):InteractionTextKey;
    return Mode->GetStoryText(Key,InteractionText.ToString());
}

bool AKMTuesdayRoomUse::UseIndependently(AKMStoryMode* Mode)
{
    if(!Mode || EditablePrompt().IsEmpty())return false;
    return Operation==EKMTuesdayRoomOperation::Latch ? Scene->Latch(*Mode):Scene->Sleep(*Mode);
}

FString AKMTuesdayVisitChoice::EditablePrompt() const
{
    return FString();
}
void AKMTuesdayVisitChoice::BeginPlay()
{
    Super::BeginPlay();
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

bool AKMTuesdayVisitChoice::UseIndependently(AKMStoryMode* Mode)
{
    if(!Mode || !Scene || !Scene->CanTalk(*Mode))return false;
    if(Mode->ActiveConversation.Get()!=this)
    {
        Replies.Reset();
        const auto Add=[&](int32 Answer,const TCHAR* Label)
        {
            FKMQuestReply& R=Replies.AddDefaulted_GetRef();
            R.LabelKey=FName(Label); R.Fact=TuesdayDingChoiceFact; R.Value=Answer;
        };
        Add(1,TEXT("week35.ding.choice.respond"));
        Add(2,TEXT("week35.ding.choice.question"));
        if(Scene->Visitors[Scene->Visit]==AKMTuesdayDing::EVisitor::Sujin)
        {
            Replies.Last().LabelKey=TEXT("week35.ding.choice.stairs");
            const int32 VoiceIndex=Scene->IsReal()?5:2;
            const int32 Count=Scene->IsReal()?6:2;
            for(int32 I=1;I<=Count;++I)
                Replies.Last().ReplyKeys.Add(VisitorKey(VoiceIndex,*FString::Printf(TEXT("stairs.%d"),I)));
        }
        if(Scene->Door->bDoorOpen)Add(3,TEXT("week35.ding.choice.invite"));
        Add(4,TEXT("week35.ding.choice.refuse"));
        Add(5,TEXT("week35.ding.choice.ignore"));
    }
    return Super::UseIndependently(Mode);
}

AKMTuesdayDrinkCheckout::AKMTuesdayDrinkCheckout()
{
    ExposureBounds=CreateDefaultSubobject<UBoxComponent>(TEXT("ShopExposureBounds"));
    ExposureBounds->SetupAttachment(RootComponent);
    ExposureBounds->SetBoxExtent(FVector(650,405,230));
    ExposureBounds->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    ShopExposure=CreateDefaultSubobject<UPostProcessComponent>(TEXT("ShopExposure"));
    ShopExposure->SetupAttachment(ExposureBounds);
    ShopExposure->bUnbound=false;
    ShopExposure->BlendRadius=96;
    ShopExposure->Priority=10.f;
    ShopExposure->Settings.bOverride_AutoExposureBias=true;
    ShopExposure->Settings.AutoExposureBias=-3.f;
}

void AKMTuesdayDrinkCheckout::BeginPlay()
{
    Super::BeginPlay();
    Visual->SetVisibility(false);
    SetActorEnableCollision(false);
}

FString AKMTuesdayDrinkCheckout::EditablePrompt() const
{
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    return bCompleted || !QuestAllowsUse(Mode) ? FString():Super::EditablePrompt();
}

bool AKMTuesdayDrinkCheckout::UseIndependently(AKMStoryMode* Mode)
{
    if(!Mode || !Checkout || !QuestAllowsUse(Mode) || bCompleted)return false;
    if(!Checkout->RecordPurchase(TEXT("seoyun.drink"),Price).IsSet())
    {
        Mode->SayStoryText(TEXT("week35.ding.drink.short"),FString(),2.5f);
        UE_LOG(LogTemp,Display,TEXT("KM_DING_DRINK_DEFERRED"));
        return true;
    }
    bCompleted=true;
    Mode->QuestFlow->SetFact(DrinkBought,1);
    UE_LOG(LogTemp,Display,TEXT("KM_DING_DRINK_BOUGHT price=%d"),Price);
    return true;
}
