#include "KMSundayMoveInBeats.h"
#include "Camera/CameraComponent.h"
#include "Components/PoseableMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Core/KMStoryCharacter.h"
#include "Core/KMStoryMode.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Phone/KMPhoneDocuments.h"
#include "Phone/KMStoryMessenger.h"
#include "Quest/KMCommuteAuthoring.h"
#include "Quest/KMQuestFlow.h"

AKMSundayMoveInBeats::AKMSundayMoveInBeats()
{
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Scene"));
    PrimaryActorTick.bCanEverTick=true;
}

void AKMSundayMoveInBeats::StartView(EViewBeat Beat, AKMStoryCharacter& Player, APlayerController& Controller)
{
    ViewBeat=Beat;
    BeatAge=0;
    StartingEye=Player.Camera->GetComponentLocation();
    StartingLook=Controller.GetControlRotation();
    StartingFov=Player.Camera->FieldOfView;
    Controller.SetIgnoreMoveInput(true);
    Controller.SetIgnoreLookInput(true);
    Player.GetCharacterMovement()->StopMovementImmediately();
}

void AKMSundayMoveInBeats::FinishView(AKMStoryCharacter& Player, APlayerController& Controller)
{
    Player.Camera->SetFieldOfView(StartingFov);
    Controller.SetIgnoreMoveInput(false);
    Controller.SetIgnoreLookInput(false);
    ViewBeat=EViewBeat::None;
}

void AKMSundayMoveInBeats::PlayHit(AKMStoryMode& Mode, AKMStoryCharacter& Player, APlayerController& Controller)
{
    Player.Messenger->Close();
    Player.PhoneDocuments->Close();
    StartView(EViewBeat::Hit,Player,Controller);
    Mode.AuthoredEndingId=TEXT("segment.complete");
    Mode.AuthoredEndingTitleKey=TEXT("movein.milly.gameover");
    Mode.AuthoringRestartMap=TEXT("/Game/Story/Week35/L_Week35Sunday");
    Mode.PlayCue(TEXT("MetalDoorHit"),Player.GetActorLocation(),.85f);

    const FVector Behind=Player.GetActorLocation()-Player.GetActorForwardVector()*100.f;
    const FVector Facing=Player.GetActorLocation()-Behind;
    Milly->SetActorEnableCollision(false);
    Milly->SetActorLocationAndRotation(FVector(Behind.X,Behind.Y,GetActorLocation().Z),Facing.Rotation(),false,nullptr,ETeleportType::TeleportPhysics);
    auto* Body=Milly->GetMesh();
    const bool bRocketbox=Body->GetBoneIndex(TEXT("Bip01 R Hand"))!=INDEX_NONE;
    const bool bSD=Body->GetBoneIndex(TEXT("UpperArm_R"))!=INDEX_NONE;
    HandBone=bRocketbox ? TEXT("Bip01 R Hand") : TEXT("Hand_R");
    UpperArmBone=bRocketbox ? TEXT("Bip01 R UpperArm") : bSD ? TEXT("UpperArm_R") : TEXT("upperarm_r");
    const FName ElbowBone=bRocketbox ? TEXT("Bip01 R Forearm") : bSD ? TEXT("Forearm_R") : TEXT("lowerarm_r");
    if(Body->GetBoneIndex(HandBone)!=INDEX_NONE && Body->GetBoneIndex(UpperArmBone)!=INDEX_NONE &&
       Body->GetBoneIndex(ElbowBone)!=INDEX_NONE)
    {
        MillyLiftPose=NewObject<UPoseableMeshComponent>(Milly);
        MillyLiftPose->SetSkinnedAssetAndUpdate(Body->GetSkinnedAsset());
        MillyLiftPose->SetupAttachment(Milly->GetRootComponent());
        MillyLiftPose->SetRelativeTransform(Body->GetRelativeTransform());
        MillyLiftPose->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        MillyLiftPose->RegisterComponent();
        MillyLiftPose->CopyPoseFromSkeletalComponent(Body);
        ShoulderStart=Body->GetSocketQuaternion(UpperArmBone);
        const FVector Rest=(Body->GetSocketLocation(ElbowBone)-Body->GetSocketLocation(UpperArmBone)).GetSafeNormal();
        const FVector Raise=(Milly->GetActorForwardVector()*.85f+Milly->GetActorRightVector()*.22f-FVector(0,0,.36f)).GetSafeNormal();
        ShoulderLiftDelta=FQuat::FindBetweenNormals(Rest,Raise);
        Body->SetVisibility(false,false);
    }
    if(Extinguisher)
    {
        RaisedExtinguisher=NewObject<UStaticMeshComponent>(this);
        RaisedExtinguisher->SetStaticMesh(Extinguisher);
        RaisedExtinguisher->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        RaisedExtinguisher->SetupAttachment(RootComponent);
        RaisedExtinguisher->RegisterComponent();
    }
    UE_LOG(LogTemp,Display,TEXT("KM_SUNDAY_MILLY_HIT"));
}

void AKMSundayMoveInBeats::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    auto* Player=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
    auto* Controller=Player ? Cast<APlayerController>(Player->GetController()):nullptr;
    if(!Mode || !Mode->QuestFlow || !Controller || !Player->Camera || Mode->bAuthoredEndingComplete)return;

    if(ViewBeat!=EViewBeat::None)
    {
        BeatAge+=Dt;
        if(ViewBeat==EViewBeat::Hit)
        {
            const float Fall=FMath::SmoothStep(0.f,.75f,BeatAge);
            Player->SetSeatedEyeLocation(StartingEye-FVector(0,0,118.f*Fall));
            const FVector Eye=StartingEye-FVector(0,0,118.f*Fall);
            const FRotator Facing=(Milly->GetActorLocation()+FVector(0,0,23)-Eye).Rotation();
            FRotator Fallen=FQuat::Slerp(StartingLook.Quaternion(),Facing.Quaternion(),Fall).Rotator();
            Fallen.Roll=33.f*Fall;
            Controller->SetControlRotation(Fallen);
            if(RaisedExtinguisher)
            {
                const float Lift=FMath::SmoothStep(.22f,.92f,BeatAge);
                if(MillyLiftPose)
                {
                    const FQuat Rot=FQuat::Slerp(FQuat::Identity,ShoulderLiftDelta,Lift)*ShoulderStart;
                    MillyLiftPose->SetBoneRotationByName(UpperArmBone,Rot.Rotator(),EBoneSpaces::WorldSpace);
                }
                const FVector NearHand=MillyLiftPose ? MillyLiftPose->GetSocketLocation(HandBone):Milly->GetMesh()->GetSocketLocation(HandBone);
                const FVector LiftStart=Milly->GetActorLocation()+Milly->GetActorRightVector()*30.f-FVector(0,0,64);
                RaisedExtinguisher->SetWorldLocation(FMath::Lerp(LiftStart,NearHand-FVector(0,0,19),Lift));
            }
            if(!bScreamShown && BeatAge>=.92f)
            {
                bScreamShown=true;
                Mode->SayStoryText(TEXT("movein.milly.scream"),FString(),1.15f);
            }
            if(BeatAge>=1.28f && Controller->PlayerCameraManager)
                Controller->PlayerCameraManager->SetManualCameraFade(FMath::Clamp((BeatAge-1.28f)/.75f,0.f,1.f),FLinearColor::Black,false);
            if(BeatAge>=2.15f)
            {
                FinishView(*Player,*Controller);
                Mode->bAuthoredEndingComplete=true;
                SetActorTickEnabled(false);
                UE_LOG(LogTemp,Display,TEXT("KM_SUNDAY_MILLY_GAME_OVER"));
            }
            return;
        }
        const bool bDoor=ViewBeat==EViewBeat::Door;
        const FVector Target=bDoor ? Milly->GetActorLocation()+FVector(0,0,64):VillaLookTarget->GetActorLocation();
        const float Turn=FMath::SmoothStep(0.f,bDoor?.55f:.40f,BeatAge);
        const FRotator Facing=(Target-Player->Camera->GetComponentLocation()).Rotation();
        Controller->SetControlRotation(FQuat::Slerp(StartingLook.Quaternion(),Facing.Quaternion(),Turn).Rotator());
        if(bDoor)
        {
            const float Return=1.f-FMath::SmoothStep(.88f,1.35f,BeatAge);
            const float CloseFov=FMath::Max(29.f,StartingFov*.49f);
            Player->Camera->SetFieldOfView(FMath::Lerp(StartingFov,CloseFov,Turn*Return));
        }
        if(BeatAge>=(bDoor?1.35f:.68f))FinishView(*Player,*Controller);
        return;
    }

    auto& Quest=*Mode->QuestFlow;
    const bool bReady=Player->CanControlStoryWorld() && !Mode->ActiveConversation.IsValid();
    if(!bReady)return;
    const bool bQuiet=Mode->SubtitleUntil<=GetWorld()->GetTimeSeconds();
    if(!bVillaShown && VillaLookTarget && Quest.IsQuestComplete(TEXT("sun.friend.guide")))
    {
        bVillaShown=true;
        Mode->SayStoryText(TEXT("movein.els.straight"),FString(),1.55f);
        StartView(EViewBeat::Villa,*Player,*Controller);
        return;
    }
    if(Quest.IsQuestComplete(TEXT("a.tour.jeongho.leave")) && bQuiet && Quest.GetFact(TEXT("sun.movein.ryan.reacted"))==0)
    {
        if(!bRyanLineStarted)
        {
            bRyanLineStarted=true;
            Mode->SayStoryText(TEXT("movein.els.strange"),FString(),1.5f);
        }
        else if(!bUnpackLineStarted)
        {
            bUnpackLineStarted=true;
            Mode->SayStoryText(TEXT("movein.els.unpack"),FString(),1.1f);
        }
        else Quest.SetFact(TEXT("sun.movein.ryan.reacted"),1);
        return;
    }
    if(!Milly || !Quest.GetFact(TEXT("a.extinguisher.place3")))return;
    if(Quest.GetFact(TEXT("a.tour.sujin"))!=0)
    {
        if(!bQuiet)return;
        Mode->SayStoryText(TEXT("movein.els.rest"),TEXT("오늘 일은 끝났네. 잠깐만 눕자."),2.6f);
        SetActorTickEnabled(false);
        return;
    }
    if(!bMillyIntroduced && !Milly->IsHidden())
    {
        bMillyIntroduced=true;
        const FRotator LookAtPlayer=(Player->GetActorLocation()-Milly->GetActorLocation()).Rotation();
        Milly->SetActorRotation(FRotator(0,LookAtPlayer.Yaw,0));
        Mode->SayStoryText(TEXT("movein.milly.1"),FString(),2.7f);
        StartView(EViewBeat::Door,*Player,*Controller);
        Quest.SetFact(TEXT("sun.milly.look_ready"),1);
        UE_LOG(LogTemp,Display,TEXT("KM_SUNDAY_MILLY_DOOR_LOOK"));
        return;
    }
    const FVector ToMilly=Milly->GetActorLocation()-Player->GetActorLocation();
    if(bMillyIntroduced && !bMillyGreetingStarted && bQuiet && !Player->IsPhoneVisible() &&
        !Milly->IsHidden() && Quest.GetFact(TEXT("sun.milly.in_doorway"))>0 &&
        ToMilly.SizeSquared2D()<FMath::Square(185.) && FMath::Abs(ToMilly.Z)<100.)
    {
        // The partly open door can occlude the stock proximity trace to the greeting anchor.
        // Milly's doorway pose and the same-floor approach already identify this conversation.
        for(TActorIterator<AKMQuestConversation> Greeting(GetWorld());Greeting;++Greeting)
        {
            if(Greeting->RequiredQuest==TEXT("a.tour.sujin") && Greeting->UseIndependently(Mode))
            {
                bMillyGreetingStarted=true;
                UE_LOG(LogTemp,Display,TEXT("KM_SUNDAY_MILLY_GREET_FROM_DOOR"));
                return;
            }
        }
    }
    if(TopStairTrigger && FBox::BuildAABB(TopStairTrigger->GetActorLocation(),StairExtent).IsInside(Player->GetActorLocation()))
        PlayHit(*Mode,*Player,*Controller);
}
