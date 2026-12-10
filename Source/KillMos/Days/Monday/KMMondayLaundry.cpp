#include "KMMondayLaundry.h"

#include "Algo/Reverse.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GeomTools.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "KMPhoneDocuments.h"
#include "KMSharedLayout.h"
#include "KMStoryCharacter.h"
#include "KMStoryMessenger.h"
#include "KMStoryMode.h"
#include "KMStorySettings.h"
#include "Kismet/GameplayStatics.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundBase.h"

namespace
{
    const FName LaundryNightFact(TEXT("mon.laundry.night"));
    const FName Locked(TEXT("mon.laundry.locked"));
    const FName Valve(TEXT("mon.laundry.valve"));
    const FName LaundryHandleFact(TEXT("mon.laundry.handle"));
    const FName Escape(TEXT("mon.escape"));
    constexpr float MaxDepth=216.f;
    constexpr float HandLaunchAt=2.15f;
    constexpr float FirstReachAt=.16f;
    constexpr float SecondReachAt=.64f;
    constexpr float WheelPullSeconds=4.8f;
    constexpr int32 FloodGrip=4;
    constexpr float WasherCaptureRadius=46.f;

    void PlaceWater(AActor* Water, const FVector& Min, const FVector& Max, float Level, double Reach)
    {
        if(!Water)return;
        const auto* SurfaceActor=Cast<AStaticMeshActor>(Water);
        const UStaticMesh* Mesh=SurfaceActor ? SurfaceActor->GetStaticMeshComponent()->GetStaticMesh() : nullptr;
        const bool bFlatSurface=Mesh && Mesh->GetBounds().BoxExtent.Z<.1;
        Water->SetActorHiddenInGame(Level<=.4f);
        const double Height=bFlatSurface ? Level : Level*.5;
        const double Thickness=bFlatSurface ? 1.0 : FMath::Max(Level,.05f)/100.f;
        Water->SetActorLocation(FVector((Min.X+Max.X)*.5,(Min.Y+Reach)*.5,Min.Z+Height));
        Water->SetActorScale3D(FVector((Max.X-Min.X)/100.,(Reach-Min.Y)/100.,Thickness));
    }
}

AKMMondayLaundry::AKMMondayLaundry()
{
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Laundry")));
    Tendrils=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Tendrils"));
    Tendrils->SetupAttachment(RootComponent);
    Tendrils->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Tendrils->SetCanEverAffectNavigation(false);
    Tendrils->SetCastShadow(false);
    FleshSurface=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("FleshSurface"));
    FleshSurface->SetupAttachment(RootComponent);
    FleshSurface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    FleshSurface->SetCanEverAffectNavigation(false);
    FleshSurface->SetCastShadow(false);
    WasherAudio=CreateDefaultSubobject<UAudioComponent>(TEXT("Washer motor"));
    WasherAudio->SetupAttachment(RootComponent);
    WasherAudio->bAutoActivate=false;
    WasherAudio->bOverrideAttenuation=true;
    WasherAudio->AttenuationOverrides.AttenuationShapeExtents=FVector(70);
    WasherAudio->AttenuationOverrides.FalloffDistance=620;
    WasherAudio->AttenuationOverrides.bEnableOcclusion=true;
    WasherAudio->AttenuationOverrides.OcclusionVolumeAttenuation=.48f;
    auto CreateLocalAudio=[this](FName Name,float Radius)
    {
        auto* Audio=CreateDefaultSubobject<UAudioComponent>(Name);
        Audio->SetupAttachment(RootComponent);
        Audio->bAutoActivate=false;
        Audio->bOverrideAttenuation=true;
        Audio->AttenuationOverrides.AttenuationShapeExtents=FVector(70);
        Audio->AttenuationOverrides.FalloffDistance=Radius;
        Audio->AttenuationOverrides.bEnableOcclusion=true;
        return Audio;
    };
    LeakAudio=CreateLocalAudio(TEXT("Leaking pipe audio"),690.f);
    ValveAudio=CreateLocalAudio(TEXT("Turning valve audio"),290.f);
}

void AKMMondayLaundry::BeginPlay()
{
    Super::BeginPlay();
    FleshSurface->SetVisibility(Tendrils->IsVisible());
    Tendrils->SetVisibility(false);
    UMaterialInterface* SurfaceMaterial=Flesh ? Flesh.Get() :
        LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Story/Week35/Monday/Laundry/M_LaundryChasingFlesh.M_LaundryChasingFlesh"));
    UMaterialInterface* TendrilMaterial=LoadObject<UMaterialInterface>(nullptr,
        TEXT("/Game/Story/Week35/Monday/Laundry/M_LaundryTendrilSkin.M_LaundryTendrilSkin"));
    FleshSurface->SetMaterial(0,TendrilMaterial ? TendrilMaterial : SurfaceMaterial);
    if(ValveHandle)
    {
        ValveOpenRotation=ValveHandle->GetActorRotation();
        if(LooseHandle)ValveHandle->SetActorHiddenInGame(true);
    }
    if(LooseHandle)
    {
        WasherHandleTransform=LooseHandle->GetActorTransform();
        LooseHandle->SetActorHiddenInGame(true);
    }
    if(ValveIndexMark)ValveIndexMark->SetActorHiddenInGame(true);
    if(NightBackdrop)NightBackdrop->SetActorHiddenInGame(true);
    if(StoppedDoor)DoorClosedRotation=StoppedDoor->GetActorRotation();
    if(Door)Door->OnBlocked.AddUObject(this,&AKMMondayLaundry::NoticeLockedDoor);
    if(WaterJet)FullJetScale=WaterJet->GetActorScale3D();
    SetExtensionOpen(false);
    SetLeakRate(0.f);
    HideBlockedParts();
    ShowWasherInterior(false);
    FleshVertices.Reserve(3200);
    FleshNormals.Reserve(3200);
    FleshColors.Reserve(3200);
    FleshTriangles.Reserve(18000);
    WasherAudio->SetWorldLocation(Glass);
    WasherAudio->SetSound(DrumLoop);
    WasherAudio->SetVolumeMultiplier(.57f);
    LeakAudio->SetWorldLocation(WaterJet ? WaterJet->GetActorLocation() : Glass);
    ValveAudio->SetWorldLocation(ValveHandle ? ValveHandle->GetActorLocation() : Glass);
    LeakAudio->SetSound(LoadObject<USoundBase>(nullptr,TEXT("/Game/Story/A_StoryLaundryLeak.A_StoryLaundryLeak")));
    ValveAudio->SetSound(LoadObject<USoundBase>(nullptr,TEXT("/Game/Story/A_StoryLaundryTurn.A_StoryLaundryTurn")));
    ValveAudio->SetVolumeMultiplier(.50f);
    if(auto* Settings=UKMStorySettingsSubsystem::Get(this))
    {
        Settings->AttachAudio(LeakAudio);
        Settings->AttachAudio(ValveAudio);
    }
    SetWater(0);
}

bool AKMMondayRest::UseIndependently(AKMStoryMode* Mode)
{
    return Mode && Laundry && QuestAllowsUse(Mode) && Laundry->Rest(*Mode);
}

void AKMMondayRest::BeginPlay()
{
    Super::BeginPlay();
    Visual->SetVisibility(false);
    Visual->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}

FString AKMMondayRest::EditablePrompt() const
{
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    return QuestAllowsUse(Mode)?Super::EditablePrompt():FString();
}

void AKMMondayLaundryAction::BeginPlay()
{
    Super::BeginPlay();
    SetActorEnableCollision(false);
    TInlineComponentArray<UPrimitiveComponent*> Parts(this);
    for(auto* Part:Parts)
    {
        Part->SetVisibility(false);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    if(WasherDoor)ClosedRotation=WasherDoor->GetActorRotation();
}

bool AKMMondayLaundryAction::UseIndependently(AKMStoryMode* Mode)
{
    if(LaundryAction==EKMLaundryAction::MainDoor)
    {
        if(!Mode || !Laundry || !WasherDoor || bOpened || !Laundry->UseLaundryAction(LaundryAction,*Mode))return false;
        bOpened=true;
        WasherDoor->SetActorRotation(ClosedRotation+FRotator(0,103,0));
        return true;
    }
    if(LaundryAction==EKMLaundryAction::RunningDoor)
    {
        if(!Mode || !Laundry || !WasherDoor || bOpened ||
           !Laundry->OpenRunningWasher(GetActorLocation(),GetActorForwardVector(),*Mode))return false;
        bOpened=true;
        const double HingeSide=WasherDoor->GetActorLocation().Y-GetActorLocation().Y;
        const double Outward=GetActorForwardVector().X>0 ? 1. : -1.;
        WasherDoor->SetActorRotation(ClosedRotation+FRotator(0,(HingeSide>=0 ? 103. : -103.)*Outward,0));
        return true;
    }
    return Mode && Laundry && Laundry->UseLaundryAction(LaundryAction,*Mode);
}

FString AKMMondayLaundryAction::EditablePrompt() const
{
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(bOpened)return {};
    return Mode && Laundry ? Laundry->LaundryPrompt(LaundryAction,*Mode):FString();
}

void AKMMondayLaundryAction::ResetWasherDoor()
{
    if(!bOpened)return;
    bOpened=false;
    if(WasherDoor)WasherDoor->SetActorRotation(ClosedRotation);
}

FString AKMMondayLaundry::LaundryPrompt(EKMLaundryAction Action, const AKMStoryMode& Mode) const
{
    if(Action==EKMLaundryAction::RuleNote)return TEXT("F · 선반 위 쪽지 읽기");
    if(State!=EState::Flood)return {};
    const bool bHasHandle=Mode.QuestFlow->GetFact(LaundryHandleFact)>0;
    switch(Action)
    {
    case EKMLaundryAction::MainDoor:
        return MainWasherOpenedAt<0.f ? TEXT("F · 세탁기 문 열기"):FString();
    case EKMLaundryAction::RunningDoor:
        return Mode.GetStoryText(TEXT("week35.mon.laundry.running.open"),TEXT("F · 돌아가는 세탁기 문 열기"));
    case EKMLaundryAction::StoppedDoor:
        return !bStoppedDoorOpen ? TEXT("F · 세탁기 문 열기"):FString();
    case EKMLaundryAction::TakeHandle:
        return bStoppedDoorOpen && bWheelSank && !bHasHandle && !bMounted ? TEXT("F · 밸브 손잡이 꺼내기"):FString();
    case EKMLaundryAction::Valve:
        if(bMounted)
            return GripPressure()>1 ? TEXT("손에 끌려 밸브를 돌릴 수 없다"):FString::Printf(TEXT("F 유지 · 밸브 잠그기 (%d/3)"),FMath::FloorToInt(ValveDegrees/360.f));
        if(bHasHandle)return TEXT("F · 손잡이 끼우기");
        return bNoticedMissingHandle || Age<.35f ? FString():TEXT("F · 밸브 확인");
    }
    return {};
}

bool AKMMondayLaundry::UseLaundryAction(EKMLaundryAction Action, AKMStoryMode& Mode)
{
    if(LaundryPrompt(Action,Mode).IsEmpty())return false;
    if(Action==EKMLaundryAction::RuleNote)
    {
        auto* PC=GetWorld()->GetFirstPlayerController();
        auto* Player=PC ? Cast<AKMStoryCharacter>(PC->GetPawn()) : nullptr;
        if(!Player || !Player->OpenLaundryRuleNote(*this))return false;
        Mode.QuestFlow->SetFact(TEXT("mon.laundry.shelf_note_read"),1);
        UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_RULE_OPEN flood=%d"),State==EState::Flood);
        return true;
    }
    if(Action==EKMLaundryAction::MainDoor)
    {
        MainWasherOpenedAt=Age;
        Mode.QuestFlow->SetFact(TEXT("mon.laundry.main_open"),1);
        Mode.PlayCue(TEXT("LaundryWasherCreak"),Glass,.73f);
        LogLaundryPhase(TEXT("main_washer_open"));
        return true;
    }
    if(Action==EKMLaundryAction::StoppedDoor)
    {
        bStoppedDoorOpen=true;
        Mode.QuestFlow->SetFact(TEXT("mon.laundry.stopped_open"),1);
        if(StoppedDoor)StoppedDoor->SetActorRotation(DoorClosedRotation+FRotator(0,-108,0));
        if(LooseHandle && bWheelSank && !bMounted)LooseHandle->SetActorHiddenInGame(false);
        Mode.PlayCue(TEXT("LaundryWasherCreak"),StoppedDoor ? StoppedDoor->GetActorLocation() : Glass,.57f);
        LogLaundryPhase(TEXT("washer_open"));
        return true;
    }
    if(Action==EKMLaundryAction::TakeHandle)
    {
        Mode.QuestFlow->SetFact(LaundryHandleFact,1);
        LogLaundryPhase(TEXT("acquired"));
        return true;
    }
    if(!bMounted && Mode.QuestFlow->GetFact(LaundryHandleFact)==0)
    {
        NoticeMissingWheel(Mode);
        return true;
    }
    if(GripPressure()>1)return false;
    if(!bMounted)
    {
        bMounted=true;
        if(ValveHandle)ValveHandle->SetActorHiddenInGame(false);
        if(ValveIndexMark)ValveIndexMark->SetActorHiddenInGame(false);
        if(LooseHandle)
        {
            LooseHandle->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
            LooseHandle->SetActorHiddenInGame(true);
        }
        Mode.QuestFlow->SetFact(LaundryHandleFact,0);
        Mode.QuestFlow->SetFact(TEXT("mon.laundry.mounted"),1);
        Mode.PlayCue(TEXT("LaundryMount"),ValveAudio->GetComponentLocation(),.66f);
        LogLaundryPhase(TEXT("mounted"));
    }
    else bValveInputArmed=true;
    return true;
}

void AKMMondayLaundry::OnRuleNoteClosed(AKMStoryMode& Mode)
{
    UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_RULE_CLOSE flood=%d"),State==EState::Flood);
    if(State!=EState::Flood || bReactedToRuleAtNight)return;
    bReactedToRuleAtNight=true;
    if(bNoticedMissingHandle)
        Mode.SayStoryText(TEXT("week35.mon.laundry.rule_close_handle"),TEXT("예비 손잡이가 안쪽 세탁기에 있다고?"),1.8f);
    else
        Mode.SayStoryText(TEXT("week35.mon.laundry.rule_close_valve"),TEXT("밸브를 찾으라고? 어디서?"),1.8f);
}

bool AKMMondayLaundry::OpenRunningWasher(const FVector& Mouth, const FVector& Direction, AKMStoryMode& Mode)
{
    if(State!=EState::Flood)return false;
    WasherLashOrigin=Mouth;
    WasherLashDirection=Direction;
    WasherLashStart=Age;
    NoiseUntil=Age+3.6f;
    const float Previous=FillProgress;
    FillProgress=FMath::Min(1.f,FillProgress+.085f);
    Mode.QuestFlow->AddFact(TEXT("mon.laundry.wrong_washers"));
    ++OpenedWashers;
    Mode.PlayCue(TEXT("LaundrySpill"),Mouth,.92f);
    UGameplayStatics::PlaySoundAtLocation(this,Thump,Mouth,1.f);
    UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_WRONG_WASHER fill_before=%.3f fill_after=%.3f origin=%s"),Previous,FillProgress,*Mouth.ToString());
    return true;
}

FVector AKMMondayLaundry::WasherLashTip() const
{
    const float Elapsed=Age-WasherLashStart;
    const float Reach=FMath::Clamp(1.f-FMath::Abs(Elapsed-.42f)/.57f,0.f,1.f);
    return WasherLashOrigin+WasherLashDirection*(24.f+132.f*Reach)+FVector(0,0,28.f*Reach);
}

void AKMMondayLaundry::SetExtensionOpen(bool bOpen)
{
    SetStreetOverlapHidden(bOpen);
    if(bOpen)HideBlockedParts();
    if(DayWall)
    {
        DayWall->SetActorHiddenInGame(bOpen);
        DayWall->SetActorEnableCollision(!bOpen);
    }
    for(AActor* Actor:NightRoomActors)
        if(Actor && Actor!=DayWall)
        {
            Actor->SetActorHiddenInGame(!bOpen);
            Actor->SetActorEnableCollision(bOpen && !Actor->IsA<AKMMondayLaundryAction>());
        }
}

void AKMMondayLaundry::HideBlockedParts()
{
    TSet<FName> SourceIds;
    for(const FName Tag:SharedPartsToHide)SourceIds.Add(FName(*Tag.ToString().RightChop(9)));
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        AActor* Part=*It;
        const auto* Binding=Part->FindComponentByClass<UKMSharedPlacementComponent>();
        if((Binding && SourceIds.Contains(Binding->SourceId)) ||
           SharedPartsToHide.ContainsByPredicate([Part](FName Tag){return Part->ActorHasTag(Tag);}))
        {
            Part->SetActorHiddenInGame(true);
            Part->SetActorEnableCollision(false);
        }
    }
}

void AKMMondayLaundry::SetStreetOverlapHidden(bool bHide)
{
    if (!bHide)
    {
        for (const FStreetTileState& Previous : OverlappingStreetTiles)
        {
            if (AActor* Actor = Previous.Actor.Get())
            {
                Actor->SetActorHiddenInGame(Previous.bHidden);
                Actor->SetActorEnableCollision(Previous.bCollisionEnabled);
            }
        }
        OverlappingStreetTiles.Reset();
        return;
    }

    // The expanded room temporarily occupies the same space as the neighbourhood.
    // Keep its own shelves, raised walkway and encounter collision active.
    if (!OverlappingStreetTiles.IsEmpty() || !ExtensionWater) return;
    FVector RoomTop = ExtensionPoolMax;
    RoomTop.Z = ExtensionPoolMin.Z + 230.0;
    const FBox Room(ExtensionPoolMin, RoomTop);
    const FBox Service(ServicePoolMin,FVector(ServicePoolMax.X,ServicePoolMax.Y,ServicePoolMin.Z+230.));
    for (TActorIterator<AStaticMeshActor> It(GetWorld()); It; ++It)
    {
        AActor* Tile = *It;
        // The merged ground-floor finish has no collision, but its back panel covers
        // the laundry doorway when looking back from the night extension.
        const bool bFacade = OverlappingFacadeMesh && It->GetStaticMeshComponent()->GetStaticMesh() == OverlappingFacadeMesh;
        if (!bFacade && !Tile->ActorHasTag(TEXT("Hillside.Tile")))continue;
        const FBox Bounds=Tile->GetComponentsBoundingBox(true);
        const FBox ServiceBounds=bFacade ? Service.ExpandBy(24.) : Service;
        if(!Room.Intersect(Bounds) && (!ServiceWater || !ServiceBounds.Intersect(Bounds)))continue;

        OverlappingStreetTiles.Add({Tile, Tile->IsHidden(), Tile->GetActorEnableCollision()});
        Tile->SetActorHiddenInGame(true);
        Tile->SetActorEnableCollision(false);
    }
}

void AKMMondayLaundry::SetLeakRate(float Rate)
{
    FlowRate=Rate;
    if(WaterJet)
    {
        WaterJet->SetActorHiddenInGame(Rate<=0.f);
        WaterJet->SetActorScale3D(FullJetScale*FVector(Rate,Rate,Rate));
    }
    if(Rate>0.f && LeakAudio->Sound)
    {
        LeakAudio->SetVolumeMultiplier(.62f*Rate);
        if(!LeakAudio->IsPlaying())LeakAudio->Play();
    }
    else if(LeakAudio->IsPlaying())LeakAudio->FadeOut(.12f,0.f);
}

void AKMMondayLaundry::LogLaundryPhase(const TCHAR* Phase) const
{
    UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_TIMING phase=%s game=%.3f real=%.3f angle=%.2f input=%.3f grips=%d"),
        Phase,GetWorld()->GetTimeSeconds()-AttemptStarted,FPlatformTime::Seconds()-AttemptRealStarted,ValveDegrees,TurnInputSeconds,Grips);
}

void AKMMondayLaundry::TurnValve(AKMStoryCharacter& Player, AKMStoryMode& Mode, float Dt)
{
    if(!bMounted || !ValveAction)return;
    if(GripPressure()>1 || !Player.IsHoldingWorldInteract() || Player.IsPhoneVisible() || !Player.CanControlStoryWorld() || !Player.CanReach(ValveAction,140.f,.87f))
        bValveInputArmed=false;
    if(bTurning!=bValveInputArmed)
    {
        bTurning=bValveInputArmed;
        if(bTurning && ValveAudio->Sound)ValveAudio->Play();
        else ValveAudio->Stop();
        LogLaundryPhase(bTurning ? TEXT("turn_resume"):(Grips ? TEXT("turn_grip"):TEXT("turn_pause")));
    }
    if(!bTurning)return;

    constexpr float DegreesPerSecond=240.f;
    const float Previous=ValveDegrees;
    ValveDegrees=FMath::Min(1080.f,Previous+DegreesPerSecond*(Grips ? .55f:1.f)*Dt);
    TurnInputSeconds+=(ValveDegrees-Previous)/DegreesPerSecond;
    if(ValveHandle)ValveHandle->SetActorRotation(ValveOpenRotation.Quaternion()*FQuat(FVector::UpVector,FMath::DegreesToRadians(ValveDegrees)));
    const int32 Turns=FMath::FloorToInt(ValveDegrees/360.f);
    if(Turns<=FMath::FloorToInt(Previous/360.f))return;
    const TCHAR* Phases[]={TEXT(""),TEXT("turn_1"),TEXT("turn_2"),TEXT("turn_3")};
    SetLeakRate(float(3-Turns)/3.f);
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.turns"),Turns);
    LogLaundryPhase(Phases[Turns]);
    if(Turns==3)
    {
        Mode.PlayCue(TEXT("LaundryValveStop"),ValveAction->GetActorLocation(),.65f);
        Mode.QuestFlow->SetFact(Valve,1);
    }
}

float AKMMondayLaundry::WaterSurfaceAt(const FVector& Position) const
{
    const auto Height=[&](const AActor* Mesh,const FVector& Min,const FVector& Max,float Level,double Reach)
    {
        return Mesh && Level>.4f && Position.X>=Min.X && Position.X<=Max.X &&
            Position.Y>=Min.Y && Position.Y<=Reach ? float(Min.Z)+Level : 0.f;
    };
    const float Spread=FMath::Lerp(.27f,1.f,FMath::Clamp(Surface/28.f,0.f,1.f));
    return FMath::Max3(Height(Water,PoolMin,PoolMax,Surface,FMath::Lerp(PoolMin.Y,PoolMax.Y,Spread)),
        Height(ServiceWater,ServicePoolMin,ServicePoolMax,Surface-7.f,ServicePoolMax.Y),
        Height(ExtensionWater,ExtensionPoolMin,ExtensionPoolMax,Surface-10.f,ExtensionPoolMax.Y));
}

float AKMMondayLaundry::WaterAtFeet(const AKMStoryCharacter& Player) const
{
    const FVector Position=Player.GetActorLocation();
    const float Foot=Position.Z-Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    return FMath::Max(0.f,WaterSurfaceAt(Position)-Foot);
}

bool AKMMondayLaundry::HasWetFootstep(const AKMStoryCharacter& Player) const
{
    return (State==EState::Flood || State==EState::Draining) && WaterAtFeet(Player)>1.5f;
}

bool AKMMondayLaundry::IsSafeRaised(const AKMStoryCharacter& Player) const
{
    const float Foot=Player.GetActorLocation().Z-Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight();
    return Player.GetCharacterMovement()->IsMovingOnGround() && Foot>=19.f && WaterAtFeet(Player)<4.f;
}

bool AKMMondayLaundry::Rest(AKMStoryMode& Mode)
{
    if(State!=EState::Day || !Pillow || !bSaidGoodnight || GetWorld()->GetTimeSeconds()<GoodnightUntil ||
        !Mode.QuestFlow->IsQuestComplete(TEXT("mon.laundry.evening")))return false;
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* P=PC?Cast<AKMStoryCharacter>(PC->GetPawn()):nullptr;
    if(!P || !PC->PlayerCameraManager)return false;
    P->PhoneDocuments->Close();
    P->Messenger->Close();
    P->GetCharacterMovement()->StopMovementImmediately();
    P->DisableInput(PC);
    P->Camera->GetCameraView(0,RestStart);
    PC->SetViewTarget(this);
    SetState(EState::Nap);
    UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_NAP"));
    return true;
}

void AKMMondayLaundry::CalcCamera(float Dt,FMinimalViewInfo& View)
{
    if(State==EState::Caught && WasherDrumView)
    {
        View=CatchView;
        const float T=FMath::SmoothStep(0.f,1.f,FMath::Clamp(Age/.43f,0.f,1.f));
        View.Location=FMath::Lerp(CatchView.Location,WasherDrumView->GetActorLocation(),T);
        View.Rotation=FQuat::Slerp(CatchView.Rotation.Quaternion(),WasherDrumView->GetActorQuat(),T).Rotator();
        View.FOV=FMath::Lerp(CatchView.FOV,92.f,T);
        return;
    }
    if(State!=EState::Nap || !Pillow){Super::CalcCamera(Dt,View);return;}
    View=RestStart;
    const float T=FMath::SmoothStep(0.f,1.f,FMath::Clamp(Age/1.4f,0.f,1.f));
    View.Location=FMath::Lerp(RestStart.Location,Pillow->GetActorLocation(),T);
    View.Rotation=FQuat::Slerp(RestStart.Rotation.Quaternion(),Pillow->GetActorQuat(),T).Rotator();
}

void AKMMondayLaundry::SetState(EState Next)
{
    if(State==EState::Flood && Next!=EState::Flood)
    {
        ValveAudio->Stop();
        if(LeakAudio->IsPlaying() && FlowRate>0.f)LeakAudio->FadeOut(.16f,0.f);
    }
    State=Next;
    Age=0.f;
}

void AKMMondayLaundry::SetWater(float Level)
{
    Surface=Level;
    const float Spread=FMath::Lerp(.27f,1.f,FMath::Clamp(Level/28.f,0.f,1.f));
    const float Reach=FMath::Lerp(PoolMin.Y,PoolMax.Y,Spread);
    PlaceWater(Water,PoolMin,PoolMax,Level,Reach);
    PlaceWater(ServiceWater,ServicePoolMin,ServicePoolMax,FMath::Max(0.f,Level-7.f),ServicePoolMax.Y);
    PlaceWater(ExtensionWater,ExtensionPoolMin,ExtensionPoolMax,FMath::Max(0.f,Level-10.f),ExtensionPoolMax.Y);
}

void AKMMondayLaundry::ResetFloodAttempt(AKMStoryMode& Mode)
{
    bMounted=false;
    bStoppedDoorOpen=false;
    MainWasherOpenedAt=-1.f;
    FloodReaction=0;
    bValveInputArmed=false;
    bTurning=false;
    ValveDegrees=0.f;
    TurnInputSeconds=0.f;
    Grips=0;
    OpenedWashers=0;
    ResistFor=0.f;
    NextPullAim=0.f;
    PullZone=INDEX_NONE;
    ShowWasherInterior(false);
    if(StoppedDoor)StoppedDoor->SetActorRotation(DoorClosedRotation);
    if(ValveHandle)
    {
        ValveHandle->SetActorRotation(ValveOpenRotation);
        ValveHandle->SetActorHiddenInGame(true);
    }
    if(ValveIndexMark)ValveIndexMark->SetActorHiddenInGame(true);
    if(LooseHandle)
    {
        LooseHandle->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
        LooseHandle->SetActorTransform(WasherHandleTransform,false,nullptr,ETeleportType::TeleportPhysics);
        LooseHandle->SetActorHiddenInGame(true);
    }

    Mode.QuestFlow->SetFact(LaundryHandleFact,0);
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.mounted"),0);
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.stopped_open"),0);
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.main_open"),0);
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.turns"),0);
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.grips"),0);
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.gripped_handle"),0);
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.wrong_washers"),0);
    for(AKMMondayLaundryAction* Washer:RunningDoors)
        if(Washer)Washer->ResetWasherDoor();
    if(MainWasherAction)MainWasherAction->ResetWasherDoor();
    SetLeakRate(0.f);
    SetWater(0.f);
    FleshSurface->ClearAllMeshSections();
}

void AKMMondayLaundry::AddFleshFace(int32 A,int32 B,int32 C)
{
    const FVector Face=FVector::CrossProduct(FleshVertices[B]-FleshVertices[A],FleshVertices[C]-FleshVertices[A]);
    if(FVector::DotProduct(Face,FleshNormals[A]+FleshNormals[B]+FleshNormals[C])>0)Swap(B,C);
    FleshTriangles.Append({A,B,C});
}

void AKMMondayLaundry::AppendFleshTube(TConstArrayView<FVector> Controls,double BaseRadius,double TipRadius,double Phase)
{
    TArray<FVector,TInlineAllocator<32>> Path;
    for(const FVector& P:Controls)
        if(Path.IsEmpty() || !P.Equals(Path.Last(),2.0))Path.Add(P);
    if(Path.Num()<2)return;
    constexpr int32 Sides=20;
    TArray<FVector,TInlineAllocator<192>> Samples;
    for(int32 I=0;I+1<Path.Num();++I)
    {
        const FVector& A=Path[I];
        const FVector& B=Path[I+1];
        const FVector In=(B-Path[FMath::Max(I-1,0)])*.42;
        const FVector Out=(Path[FMath::Min(I+2,Path.Num()-1)]-A)*.42;
        const int32 Segments=FMath::Clamp(FMath::CeilToInt(FVector::Distance(A,B)/4.),4,28);
        for(int32 J=0;J<Segments;++J)Samples.Add(FMath::CubicInterp(A,In,B,Out,double(J)/Segments));
    }
    Samples.Add(Path.Last());
    TArray<double,TInlineAllocator<192>> Lengths;
    Lengths.Add(0.);
    for(int32 I=1;I<Samples.Num();++I)
        Lengths.Add(Lengths.Last()+FVector::Distance(Samples[I-1],Samples[I]));
    const FVector Offset=GetActorLocation();
    const int32 Start=FleshVertices.Num();
    FVector Right=FVector::ZeroVector;
    const FVector TipAxis=(Samples.Last()-Samples[Samples.Num()-2]).GetSafeNormal();
    TipRadius*=1.25;
    constexpr int32 TipRings=3;
    const int32 RingCount=Samples.Num()+TipRings;
    for(int32 I=0;I<RingCount;++I)
    {
        const bool bRoundingTip=I>=Samples.Num();
        const double Distance=Lengths[FMath::Min(I,Lengths.Num()-1)];
        const double Progress=Distance/Lengths.Last();
        const double Profile=FMath::SmoothStep(0.,1.,Progress);
        const double Detail=1.-FMath::SmoothStep(.76,1.,Progress);
        const double Swell=.26*FMath::Exp(-FMath::Square((Progress-.27)/.16))
            -.18*FMath::Exp(-FMath::Square((Progress-.53)/.105));
        const double Thickness=Swell+.27*FMath::PerlinNoise1D(Distance/34.+Phase);
        const double EndAngle=bRoundingTip ? (I-Samples.Num()+1)*PI/(2.*(TipRings+1)) : 0.;
        const FVector Axis=bRoundingTip ? TipAxis :
            (Samples[FMath::Min(I+1,Samples.Num()-1)]-Samples[FMath::Max(I-1,0)]).GetSafeNormal();
        const FVector Center=bRoundingTip ? Samples.Last()+TipAxis*TipRadius*FMath::Sin(EndAngle) : Samples[I];
        Right=FVector::VectorPlaneProject(Right,Axis).GetSafeNormal();
        if(Right.IsNearlyZero())
            Right=FVector::CrossProduct(FMath::Abs(Axis.Z)>.90 ? FVector::RightVector : FVector::UpVector,Axis).GetSafeNormal();
        const FVector Up=FVector::CrossProduct(Axis,Right);
        const double Radius=bRoundingTip ? TipRadius*FMath::Cos(EndAngle) :
            FMath::Lerp(BaseRadius,TipRadius,Profile)*(1.+Detail*Thickness);
        for(int32 Side=0;Side<Sides;++Side)
        {
            const double Angle=2.*PI*Side/Sides;
            const FVector Normal=Right*FMath::Cos(Angle)+Up*FMath::Sin(Angle);
            const double Twist=Angle+Distance*.019+Phase;
            const double Ridge=FMath::Sin(Twist*3.+.6*FMath::Sin(Distance*.079));
            const double Asymmetry=.13*FMath::Cos(Twist*2.)+.068*Ridge;
            const double Grain=FMath::PerlinNoise3D(FVector(FMath::Cos(Angle)*2.3,
                FMath::Sin(Angle)*2.3,Distance/12.+Phase));
            FleshVertices.Add(Center-Offset+Normal*(Radius*(1.+Detail*(Asymmetry+.09*Grain))));
            FleshNormals.Add(Normal*FMath::Cos(EndAngle)+Axis*FMath::Sin(EndAngle));
            const float Pigment=FMath::Clamp(.50+.45*Grain+.15*Ridge,0.,1.);
            const double TipAccent=FMath::SmoothStep(.76,.98,Progress)*(.57+.34*Grain+.08*Ridge);
            FleshColors.Emplace(Pigment,FMath::Clamp(.53+.55*Grain-.16*Ridge,0.,1.),TipAccent,1.);
        }
    }
    for(int32 I=0;I<RingCount;++I)
    {
        for(int32 Side=0;Side<Sides;++Side)
        {
            const int32 At=Start+I*Sides+Side;
            const FVector Across=FleshVertices[Start+I*Sides+(Side+1)%Sides]
                -FleshVertices[Start+I*Sides+(Side+Sides-1)%Sides];
            const FVector Along=FleshVertices[Start+FMath::Min(I+1,RingCount-1)*Sides+Side]
                -FleshVertices[Start+FMath::Max(I-1,0)*Sides+Side];
            const FVector SurfaceNormal=FVector::CrossProduct(Across,Along).GetSafeNormal();
            if(FVector::DotProduct(SurfaceNormal,FleshNormals[At])>.1)FleshNormals[At]=SurfaceNormal;
            if(I==0)continue;
            const int32 A=Start+(I-1)*Sides+Side;
            const int32 B=Start+(I-1)*Sides+(Side+1)%Sides;
            AddFleshFace(A,B,B+Sides);
            AddFleshFace(A,B+Sides,A+Sides);
        }
    }
    const int32 Base=FleshVertices.Add(Samples[0]-Offset);
    FleshNormals.Add((Samples[0]-Samples[1]).GetSafeNormal());
    const FLinearColor BaseColor=FleshColors[Start];
    FleshColors.Add(BaseColor);
    const int32 Tip=FleshVertices.Add(Samples.Last()-Offset+TipAxis*TipRadius);
    FleshNormals.Add(TipAxis);
    const int32 LastRing=Start+(RingCount-1)*Sides;
    const FLinearColor TipColor=FleshColors[LastRing];
    FleshColors.Add(TipColor);
    for(int32 Side=0;Side<Sides;++Side)
    {
        const int32 Next=(Side+1)%Sides;
        AddFleshFace(Base,Start+Side,Start+Next);
        AddFleshFace(Tip,LastRing+Side,LastRing+Next);
    }
}

void AKMMondayLaundry::AppendFleshStrand(const FVector& From,const FVector& To,double Radius)
{
    const FVector Side=FVector::CrossProduct((To-From).GetSafeNormal(),FVector::UpVector);
    const FVector Controls[]={From,FMath::Lerp(From,To,.55)+Side*Radius*.7+FVector(0,0,Radius*.85),To};
    AppendFleshTube(Controls,Radius,Radius*.18);
}

void AKMMondayLaundry::AppendWasherHand()
{
    // Y/Z outline of one palm. Finger motion stays behind the closed glass.
    const FVector2D Outline[]={{-5,-24},{-3,-16},{-7,-11},{-9,-5},
        {-14,6},{-13,11},{-10,12},{-7,8},{-4,4},
        {-3,10},{-4,20},{-2,24},{1,24},{3,20},{3,7},
        {7,14},{11,18},{14,17},{15,14},{12,7},{9,0},{8,-8},{4,-13},{2,-24}};
    TArray<FVector2D> Rim;
    const double Reveal=FMath::SmoothStep(.50,.99,double(Age));
    const double Fan=FMath::Sin((Age-.50)*6.7);
    const auto Pose=[Reveal,Fan](const FVector2D& P)
    {
        const double Finger=FMath::SmoothStep(0.,19.,P.Y);
        const double Outer=FMath::Clamp(FMath::Abs(P.X)/13.,0.,1.);
        return FVector2D(P.X*(1.+Finger*(.25*Reveal+.08*Fan)),
            P.Y+Finger*(5.0*Reveal-4.6+Fan*(1.6-2.6*Outer)));
    };
    constexpr int32 Count=UE_ARRAY_COUNT(Outline);
    for(int32 I=0;I<Count;++I)
    {
        const FVector2D A=Outline[I], B=Outline[(I+1)%Count];
        const FVector2D In=(B-Outline[(I+Count-1)%Count])*.32;
        const FVector2D Out=(Outline[(I+2)%Count]-A)*.32;
        for(int32 Sub=0;Sub<3;++Sub)Rim.Add(Pose(FMath::CubicInterp(A,In,B,Out,double(Sub)/3.)));
    }
    const FVector Center=Glass-GetActorLocation()+FVector(-8.5,FMath::Sin(Age*4.)*1.5,Reveal*3.0-2.7);
    const auto Point=[&](double X,const FVector2D& P){return Center+FVector(X,P.X,P.Y);};
    const auto Color=[](const FVector2D& P)
    {
        const double Grain=FMath::PerlinNoise3D(FVector(P.X/5.,P.Y/8.,2.4));
        const double FingerAccent=FMath::SmoothStep(0.,17.,P.Y)*(.64+.21*Grain);
        return FLinearColor(.56+.37*Grain,.57+.42*Grain,FingerAccent,1.);
    };
    const int32 Start=FleshVertices.Num(), Ring=Rim.Num();
    for(int32 Layer=0;Layer<3;++Layer)
    {
        const double Depth=(Layer-1)*1.65;
        for(int32 I=0;I<Ring;++I)
        {
            const FVector2D Along=(Rim[(I+1)%Ring]-Rim[(I+Ring-1)%Ring]).GetSafeNormal();
            const FVector2D Outward(-Along.Y,Along.X);
            FleshVertices.Add(Point(Depth,Rim[I]-Outward*(Layer==1 ? 0. : .61)));
            FleshNormals.Add(FVector(Layer-1,Outward.X,Outward.Y).GetSafeNormal());
            FleshColors.Add(Color(Rim[I]));
        }
        if(!Layer)continue;
        for(int32 I=0;I<Ring;++I)
        {
            const int32 A=Start+(Layer-1)*Ring+I, B=Start+(Layer-1)*Ring+(I+1)%Ring;
            AddFleshFace(A,B,B+Ring);
            AddFleshFace(A,B+Ring,A+Ring);
        }
    }
    TArray<FVector2D> CapRim;
    for(int32 I=0;I<Ring;++I)
    {
        const FVector P=FleshVertices[Start+I]-Center;
        CapRim.Emplace(P.Y,P.Z);
    }
    Algo::Reverse(CapRim);
    TArray<FVector2D> Faces;
    if(!FGeomTools2D::TriangulatePoly(Faces,CapRim))return;
    for(int32 Side:{-1,1})
    {
        for(int32 I=0;I<Faces.Num();I+=3)
        {
            const int32 A=FleshVertices.Num();
            for(int32 J=0;J<3;++J)
            {
                FleshVertices.Add(Point(Side*1.65,Faces[I+J]));
                FleshNormals.Emplace(Side,0,0);
                FleshColors.Add(Color(Faces[I+J]));
            }
            AddFleshFace(A,A+1,A+2);
        }
    }
}

void AKMMondayLaundry::ResetHand()
{
    HandLocation=Glass+FVector(24,0,-13);
    HandAim=HandLocation;
    HandHeading=FRotator::ZeroRotator;
    HandSpeed=0.f;
    HandRepathIn=0.f;
    NextGripAt=0.f;
    GripUntil=0.f;
    ResistFor=0.f;
    NextDragSound=0.f;
    NextPullAim=0.f;
    PullZone=INDEX_NONE;
    GrippingHand=INDEX_NONE;
    bChaseLogged=false;
    bDeepChaseLogged=false;
    SubmergedTime=0.f;
    NoiseUntil=0.f;
    NextChaseSound=0.f;
    WasherLashStart=-10.f;
    bWheelSank=false;
    Tail.Reset();
    Tail.Add(Glass);
}

void AKMMondayLaundry::UpdateMissingWheel(AKMStoryMode& Mode)
{
    if(!LooseHandle || bWheelSank)return;
    if(WheelPullPath.Num()<2 || Age>=WheelPullSeconds)
    {
        LooseHandle->SetActorTransform(WasherHandleTransform,false,nullptr,ETeleportType::TeleportPhysics);
        bWheelSank=true;
        LooseHandle->SetActorHiddenInGame(!bStoppedDoorOpen);
        if(WheelPullPath.Num()>=2)Mode.PlayCue(TEXT("LaundryMount"),LooseHandle->GetActorLocation(),.68f);
        UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_WHEEL_IN_WASHER"));
        return;
    }
    const float Segment=FMath::Clamp(Age/WheelPullSeconds,0.f,1.f)*float(WheelPullPath.Num()-1);
    const int32 Index=FMath::Min(FMath::FloorToInt(Segment),WheelPullPath.Num()-2);
    LooseHandle->SetActorLocation(FMath::Lerp(WheelPullPath[Index],WheelPullPath[Index+1],Segment-Index));
    LooseHandle->SetActorRotation(FRotator(72,Index*41.f,Age*355.f));
}

void AKMMondayLaundry::NoticeMissingWheel(AKMStoryMode& Mode)
{
    if(bNoticedMissingHandle)return;
    bNoticedMissingHandle=true;
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.socket_seen"),1);
    Mode.SayStoryText(TEXT("week35.mon.laundry.missing_handle"),TEXT("밸브 어딨어!"),1.45f);
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.find_valve"),1);
    LogLaundryPhase(TEXT("find_valve"));
    UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_EMPTY_SOCKET_SEEN"));
    LogLaundryPhase(TEXT("react_socket"));
}

void AKMMondayLaundry::NoticeLockedDoor()
{
    if(State!=EState::Flood || bDoorNoticed)return;
    bDoorNoticed=true;
    bDoorReactionPending=true;
    if(auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>())Mode->QuestFlow->SetFact(TEXT("mon.laundry.door_noticed"),1);
}

int32 AKMMondayLaundry::GripPressure() const
{
    return Grips ? Grips+FMath::Min(OpenedWashers,3):0;
}

FVector AKMMondayLaundry::FindPullAim(const AKMStoryCharacter& Player) const
{
    const FVector Position=Player.GetActorLocation();
    if(PlayerPullRoute.Num()<2)return FVector(Glass.X+50.,Glass.Y,Position.Z);
    const auto AtHeight=[&](FVector Point){Point.Z=Position.Z;return Point;};
    FCollisionQueryParams Query(SCENE_QUERY_STAT(MondayPlayerPull),false,&Player);
    const auto Clear=[&](const FVector& Point)
    {
        return !GetWorld()->SweepTestByChannel(Position,Point,FQuat::Identity,ECC_Pawn,
            FCollisionShape::MakeSphere(24.f),Query);
    };
    double BestDistance=TNumericLimits<double>::Max();
    FVector BestPoint=Position;
    for(int32 Segment=1;Segment<PlayerPullRoute.Num();++Segment)
    {
        const FVector Near=AtHeight(PlayerPullRoute[Segment-1]);
        const FVector Far=AtHeight(PlayerPullRoute[Segment]);
        const FVector OnRoute=FMath::ClosestPointOnSegment(Position,Near,Far);
        const double Distance=FVector::DistSquared2D(Position,OnRoute);
        if(Distance>=BestDistance || (Distance>FMath::Square(4.) && !Clear(OnRoute)))continue;

        int32 Previous=Segment-1;
        FVector Ahead=OnRoute;
        double LookAhead=82.;
        for(;Previous>=0;--Previous)
        {
            const FVector Corner=AtHeight(PlayerPullRoute[Previous]);
            const double Length=FVector::Dist2D(Ahead,Corner);
            if(Length>=LookAhead)
            {
                Ahead+= (Corner-Ahead).GetSafeNormal2D()*LookAhead;
                break;
            }
            LookAhead-=Length;
            Ahead=Corner;
        }
        BestDistance=Distance;
        BestPoint=Clear(Ahead) ? Ahead : Clear(Near) ? Near : OnRoute;
    }
    if(FVector::DistSquared2D(Position,BestPoint)>FMath::Square(3.))return BestPoint;
    // At a lip the small clearance sweep can start against trim. Keep a point
    // ahead on the same corridor; the character capsule still sweeps the move.
    for(int32 Index=PlayerPullRoute.Num()-1;Index>=0;--Index)
        if(PlayerPullRoute[Index].Y<Position.Y-18.)return AtHeight(PlayerPullRoute[Index]);
    return AtHeight(PlayerPullRoute[0]);
}

float AKMMondayLaundry::ApplyGripPull(AKMStoryCharacter& Player, AKMStoryMode& Mode, float Dt)
{
    if(!Grips && State!=EState::Dragged)
    {
        ResistFor=0.f;
        PullZone=INDEX_NONE;
        return 0.f;
    }
    const FVector Position=Player.GetActorLocation();
    if(Age>=NextPullAim || FVector::DistSquared2D(Position,PullAim)<FMath::Square(16.f))
    {
        PullAim=FindPullAim(Player);
        NextPullAim=Age+.10f;
    }
    const FVector Direction=(PullAim-Position).GetSafeNormal2D();
    const bool bOvertaken=State==EState::Dragged;
    const FVector Intent=Player.GetLastMovementInputVector();
    const float Effort=FMath::Clamp(float(Intent.Size2D()/.32),0.f,1.f);
    const float Counter=bOvertaken ? 0.f : Effort*FMath::Max(0.f,float(-FVector::DotProduct(Intent.GetSafeNormal2D(),Direction)));
    const int32 Pressure=GripPressure();
    if(Counter>.52f)
    {
        if(ResistFor==0.f)UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_PULL_RESIST at=%s pressure=%d"),*Position.ToString(),Pressure);
        ResistFor+=Dt;
    }
    else ResistFor=0.f;

    const bool bNearWasher=Position.Y<ServicePoolMin.Y-75.f;
    const float Depth=WaterAtFeet(Player);
    const float Strength=bOvertaken ? 515.f : FMath::Clamp(49.f+24.f*Pressure+.20f*Depth+
        (bNearWasher ? 12.f*FMath::Max(0,Pressure-1):0.f),0.f,285.f);
    const float Speed=Strength*(1.f-.66f*Counter);
    const int32 Zone=Position.Y>ExtensionPoolMin.Y+18. ? 2 : Position.Y>=ServicePoolMin.Y-17. ? 1 : 0;
    if(Zone!=PullZone || Pressure!=LastPullPressure)
    {
        PullZone=Zone;
        LastPullPressure=Pressure;
        UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_PULL zone=%d pressure=%d strength=%.1f depth=%.1f at=%s aim=%s"),
            Zone,Pressure,Strength,Depth,*Position.ToString(),*PullAim.ToString());
    }
    UCharacterMovementComponent* Movement=Player.GetCharacterMovement();
    const FVector Delta=Direction*FMath::Min(double(Speed*Dt),FVector::Dist2D(Position,PullAim));
    FHitResult Hit;
    Movement->SafeMoveUpdatedComponent(Delta,Player.GetActorQuat(),true,Hit);
    if(Hit.IsValidBlockingHit())
    {
        const FVector AlongWall=FVector::VectorPlaneProject(Delta,Hit.Normal.GetSafeNormal2D())*(1.f-Hit.Time);
        Movement->SafeMoveUpdatedComponent(AlongWall,Player.GetActorQuat(),true,Hit);
    }
    if(Age>=NextDragSound && FVector::DistSquared2D(Player.GetActorLocation(),Position)>FMath::Square(.4f))
    {
        Mode.PlayCue(TEXT("LaundryDragged"),Position-FVector(0,0,54),FMath::Min(.65f,.30f+.065f*Pressure),true);
        NextDragSound=Age+1.08f;
    }
    return Counter;
}

void AKMMondayLaundry::ShowWasherInterior(bool bShow)
{
    for(AActor* Part:CaptureDrumParts)if(Part)Part->SetActorHiddenInGame(!bShow);
    for(AActor* Part:WasherFrontParts)if(Part)Part->SetActorHiddenInGame(bShow);
}

void AKMMondayLaundry::BeginWasherCapture(AKMStoryCharacter& Player, AKMStoryMode& Mode, APlayerController& Controller)
{
    Player.PhoneDocuments->Close();
    Player.Messenger->Close();
    Player.DisableInput(&Controller);
    Player.GetCharacterMovement()->StopMovementImmediately();
    Player.Camera->GetCameraView(0,CatchView);
    if(LooseHandle)LooseHandle->SetActorHiddenInGame(true);
    ShowWasherInterior(true);
    if(CapturePorthole)CapturePorthole->SetActorRotation(FRotator(0,-83,0));
    SetState(EState::Caught);
    if(WasherDrumView)Controller.SetViewTarget(this);
    Mode.PlayCue(TEXT("LaundryDragged"),Glass,.70f,true);
    LogLaundryPhase(TEXT("caught"));
    UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_IN_DRUM at=%s held=%d"),*Player.GetActorLocation().ToString(),Mode.QuestFlow->GetFact(LaundryHandleFact));
}

bool AKMMondayLaundry::HandPathOpen(const FVector& Start, const FVector& End) const
{
    FCollisionQueryParams Query(SCENE_QUERY_STAT(MondayHandRoute),false,this);
    Query.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this,0));
    return !GetWorld()->SweepTestByChannel(FVector(Start.X,Start.Y,75),FVector(End.X,End.Y,75),
        FQuat::Identity,ECC_Visibility,FCollisionShape::MakeSphere(9.f),Query);
}

FVector AKMMondayLaundry::FindHandAim(const FVector& Destination) const
{
    if(HandPathOpen(HandLocation,Destination))return Destination;
    const int32 Count=HandCorners.Num();
    TArray<double,TInlineAllocator<24>> Costs;
    TArray<bool,TInlineAllocator<24>> Visited;
    for(const FVector& Corner:HandCorners)
        Costs.Add(HandPathOpen(Corner,Destination)?FVector::Dist2D(Corner,Destination):TNumericLimits<double>::Max());
    Visited.Init(false,Count);
    // Solve the small floor-plan graph backwards from the player's visible corners.
    for(int32 Pass=0;Pass<Count;++Pass)
    {
        int32 Pick=INDEX_NONE;
        for(int32 I=0;I<Count;++I)
            if(!Visited[I] && Costs[I]<TNumericLimits<double>::Max() && (Pick==INDEX_NONE || Costs[I]<Costs[Pick]))
                Pick=I;
        if(Pick==INDEX_NONE)break;
        Visited[Pick]=true;
        for(int32 I=0;I<Count;++I)
        {
            const double Cost=Costs[Pick]+FVector::Dist2D(HandCorners[I],HandCorners[Pick]);
            if(!Visited[I] && Cost<Costs[I] && HandPathOpen(HandCorners[I],HandCorners[Pick]))Costs[I]=Cost;
        }
    }
    FVector Aim=HandLocation;
    double Best=TNumericLimits<double>::Max();
    for(int32 I=0;I<Count;++I)
    {
        const double Distance=FVector::Dist2D(HandLocation,HandCorners[I]);
        const double Cost=Costs[I]+Distance;
        if(Cost<Best && Distance>12. && HandPathOpen(HandLocation,HandCorners[I])){Best=Cost;Aim=HandCorners[I];}
    }
    return Aim;
}

FVector AKMMondayLaundry::ShortHandTip(int32 Side) const
{
    const float StartAge=Side<0 ? FirstReachAt:SecondReachAt;
    const float Reach=FMath::SmoothStep(0.f,1.f,FMath::Clamp((ReachAge()-StartAge)/.57f,0.f,1.f));
    const float Pulse=.87f+.13f*FMath::Sin(Age*4.8f+Side);
    const FVector Mouth=Glass+FVector(24,Side*14,-13);
    const FVector Stretch(131.f,Side*(69.f+11.f*FMath::Sin(Age*5.f+Side)),0);
    FVector Tip=Mouth+Stretch*(Reach*Pulse);
    for(int32 Attempt=0;Attempt<3 && !HandPathOpen(Mouth,Tip);++Attempt)
        Tip=FMath::Lerp(Mouth,Tip,.52f);
    Tip.Z=FMath::Lerp(Mouth.Z,25.f+Surface*.38f,Reach);
    return Tip;
}

void AKMMondayLaundry::TryGrip(int32 Hand, const FVector& Tip, const AKMStoryCharacter& Player, AKMStoryMode& Mode)
{
    const FVector Target=Player.GetActorLocation();
    if(Grips || Age<NextGripAt || WaterAtFeet(Player)<3.f || IsSafeRaised(Player))return;
    if(Hand!=FloodGrip && (FVector::DistSquared2D(Tip,Target)>=FMath::Square(54.f) || !HandPathOpen(Tip,Target)))return;
    Grips=1;
    GrippingHand=Hand;
    GripUntil=Age+1.45f;
    Mode.QuestFlow->SetFact(TEXT("mon.laundry.grips"),1);
    Mode.PlayCue(TEXT("LaundryGrip"),Target-FVector(0,0,55),.60f,true);
    if(Mode.QuestFlow->GetFact(LaundryHandleFact)>0)Mode.QuestFlow->SetFact(TEXT("mon.laundry.gripped_handle"),1);
    ResistFor=0.f;
    UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_HAND_GRIP count=1 depth=%.1f hand=%d"),WaterAtFeet(Player),Hand);
}

void AKMMondayLaundry::MoveHand(AKMStoryCharacter& Player, AKMStoryMode& Mode, float Dt)
{
    const FVector P=Player.GetActorLocation();
    const float Depth=WaterAtFeet(Player);
    const int32 ReachableGrips=Depth>=117.f ? 4 : Depth>=76.f ? 3 : Depth>=33.f ? 2 : Depth>=3.f ? 1 : 0;
    const bool bRaised=Grips && IsSafeRaised(Player);
    const float BreakGripSeconds=.82f+.24f*FMath::Min(OpenedWashers,3);
    if(Grips && (bRaised || ReachableGrips==0 || (ResistFor>=BreakGripSeconds && ReachableGrips==1)))
    {
        Grips=0;
        GrippingHand=INDEX_NONE;
        Mode.QuestFlow->SetFact(TEXT("mon.laundry.grips"),0);
        Mode.PlayCue(TEXT("LaundryRelease"),P-FVector(0,0,55),.45f,true);
        NextGripAt=Age+2.0f;
        UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_HAND_RELEASE raised=%d resisted=%.2f"),bRaised,ResistFor);
    }
    else if(Grips && ReachableGrips<Grips)
    {
        Grips=ReachableGrips;
        GripUntil=Age+.4f;
        Mode.QuestFlow->SetFact(TEXT("mon.laundry.grips"),Grips);
        Mode.PlayCue(TEXT("LaundryRelease"),P,.45f,true);
    }
    else if(Grips && Grips<ReachableGrips && Age>=GripUntil)
    {
        ++Grips;
        GripUntil=Age+.68f;
        Mode.QuestFlow->SetFact(TEXT("mon.laundry.grips"),Grips);
        Mode.PlayCue(TEXT("LaundryGrip"),P-FVector(0,0,20),.59f,true);
        UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_ADDITIONAL_GRIP count=%d depth=%.1f"),Grips,Depth);
    }
    if(ReachableGrips>=2)TryGrip(FloodGrip,P,Player,Mode);
    if(Grips || ReachAge()<HandLaunchAt)return;
    HandRepathIn-=Dt;
    if(HandRepathIn<=0.f)
    {
        HandAim=FindHandAim(P);
        HandRepathIn=.22f;
    }
    const FVector Delta=HandAim-HandLocation;
    if(Delta.Size2D()>4.f)
    {
        const FRotator Desired=Delta.GetSafeNormal2D().Rotation();
        const float Turn=FMath::Abs(FMath::FindDeltaAngleDegrees(HandHeading.Yaw,Desired.Yaw));
        HandHeading=FMath::RInterpConstantTo(HandHeading,Desired,Dt,330.f);
        const float ChaseSpeed=Age<NoiseUntil ? 375.f : 315.f;
        HandSpeed=FMath::FInterpTo(HandSpeed,Turn>44.f ? 150.f : ChaseSpeed,Dt,4.f);
        const double Travel=FMath::Min(Delta.Size2D(),double(HandSpeed*Dt));
        FVector Next=HandLocation+HandHeading.Vector()*Travel;
        if(!HandPathOpen(HandLocation,Next))Next=HandLocation+Delta.GetSafeNormal2D()*FMath::Min(Travel,7.);
        if(HandPathOpen(HandLocation,Next))HandLocation=Next;
        HandLocation.Z=FMath::Clamp(WaterSurfaceAt(HandLocation)+40.f,51.f,210.f);
        if(Tail.IsEmpty() || FVector::DistSquared2D(Tail.Last(),HandLocation)>FMath::Square(12.f))
        {
            if(Tail.Num()==28)Tail.RemoveAt(0);
            Tail.Add(HandLocation);
        }
    }
    if(!bChaseLogged && FVector::DistSquared2D(HandLocation,Glass)>FMath::Square(185.f))
    {
        bChaseLogged=true;
        UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_CHASE off_washer=1 at=%s"),*HandLocation.ToString());
    }
    if(!bDeepChaseLogged && ExtensionWater && HandLocation.Y>ExtensionPoolMin.Y+55.)
    {
        bDeepChaseLogged=true;
        UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_CHASE reached_extension=1 at=%s"),*HandLocation.ToString());
    }
    if(Age>=NextChaseSound && HandSpeed>115.f && FVector::DistSquared2D(HandLocation,P)<FMath::Square(450.f))
    {
        NextChaseSound=Age+1.65f;
        Mode.PlayCue(TEXT("WetStep04"),HandLocation,.72f);
    }
    if(Age-WasherLashStart<1.0f)TryGrip(3,WasherLashTip(),Player,Mode);
    TryGrip(0,HandLocation,Player,Mode);
    if(!Grips && Age>=NextGripAt && FVector::DistSquared2D(Glass,P)<FMath::Square(210.f))
    {
        for(int32 Side : {-1,1})TryGrip(Side<0 ? 1:2,ShortHandTip(Side),Player,Mode);
    }
}

FVector AKMMondayLaundry::GripPalm(const AKMStoryCharacter& Player, int32 Index) const
{
    const FVector Feet=Player.GetActorLocation()-FVector(0,0,Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    const FVector Forward=Player.Camera->GetForwardVector().GetSafeNormal2D();
    const FVector Right=FVector::CrossProduct(FVector::UpVector,Forward);
    constexpr float Heights[]={24.f,54.f,102.f,135.f,44.f,73.f,117.f};
    const float Side=Index%2==0 ? -1.f:1.f;
    const float Eye=Player.Camera->GetComponentLocation().Z;
    FVector Palm=Feet+Forward*(42.+(Index>=4 ? 12.:0.))+Right*(Side*(Index>=4 ? 32.:21.));
    Palm.Z=FMath::Min(Eye+5.f,FMath::Max(float(Feet.Z)+Heights[Index],WaterSurfaceAt(Feet)+2.f));
    return Palm;
}

void AKMMondayLaundry::UpdateTendrils(const AKMStoryCharacter& Player)
{
    FleshVertices.Reset();
    FleshNormals.Reset();
    FleshColors.Reset();
    FleshTriangles.Reset();
    const FVector Feet=Player.GetActorLocation()-FVector(0,0,Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
    if(State==EState::Flood && ReachAge()>=HandLaunchAt)
    {
        const FVector Direction=HandHeading.Vector();
        const FVector Tip=HandLocation+FVector(0,0,5);
        const bool bReachingPlayer=Grips && GrippingHand==0;
        const FVector Palm=bReachingPlayer ? Feet+FVector(0,0,29) : Tip+Direction*32.;
        TArray<FVector,TInlineAllocator<30>> Path;
        for(int32 Index=0;Index<Tail.Num();++Index)
        {
            if(Index>0 && FVector::DistSquared(Tail[Index],Tip)<FMath::Square(24.))continue;
            const FVector Ahead=Index+1<Tail.Num() ? Tail[Index+1] : Tip;
            const FVector Travel=(Ahead-Tail[Index]).GetSafeNormal2D();
            const FVector Across=FVector::CrossProduct(FVector::UpVector,Travel);
            const double Sway=FMath::Min(1.,Index*.25);
            Path.Add(Tail[Index]+Sway*(Across*(FMath::Sin(Age*9.f+Index*.48f)*2.f)
                +FVector(0,0,FMath::Cos(Age*7.f+Index*.4f)*1.5f)));
        }
        if(Tail.Num()<28 && !Path.IsEmpty())Path[0]-=FVector(20,0,0);
        Path.Add(Tip);
        Path.Add(Palm);
        AppendFleshTube(Path,10.5,2.2,3.45);
    }
    else if(State==EState::Flood && Age>=.45f && ReachAge()<FirstReachAt)
    {
        AppendWasherHand();
    }
    if(State==EState::Flood)
    {
        if(!bWheelSank && LooseHandle && WheelPullPath.Num()>1)
        {
            const FVector Wheel=LooseHandle->GetActorLocation();
            const int32 Index=FMath::Clamp(FMath::FloorToInt(Age/WheelPullSeconds*(WheelPullPath.Num()-1)),0,WheelPullPath.Num()-2);
            const FVector Direction=(WheelPullPath[Index+1]-WheelPullPath[Index]).GetSafeNormal2D();
            AppendFleshStrand(Wheel+Direction*62.-FVector(0,0,9),Wheel,8.);
        }
        if(Age-WasherLashStart<1.f)
            AppendFleshStrand(WasherLashOrigin,WasherLashTip(),15.);
        for(int32 Side : {-1,1})
        {
            if(ReachAge()<(Side<0 ? FirstReachAt:SecondReachAt))continue;
            FVector Tip=ShortHandTip(Side);
            if(Grips && GrippingHand==(Side<0 ? 1:2))Tip=Feet+FVector(0,0,24);
            const FVector Root=Glass+FVector(-21,Side*14,-13);
            const double Length=FVector::Distance(Root,Tip);
            const FVector Rise(0,Side*FMath::Min(8.,Length*.075),FMath::Min(24.,Length*.21));
            const FVector Path[]={Root,FMath::Lerp(Root,Tip,.33)+Rise*.75,FMath::Lerp(Root,Tip,.67)+Rise,Tip};
            AppendFleshTube(Path,8.,1.35,Side*2.77);
        }
    }
    if((State==EState::Flood || State==EState::Dragged) && Grips)
    {
        const FVector Forward=Player.Camera->GetForwardVector().GetSafeNormal2D();
        const FVector Right=FVector::CrossProduct(FVector::UpVector,Forward);
        const float WaterLevel=WaterSurfaceAt(Feet);
        const FVector TowardWasher=(PullAim-Feet).GetSafeNormal2D();
        for(int32 Grip=0;Grip<GripPressure();++Grip)
        {
            const float Sign=Grip%2==0 ? -1.f:1.f;
            const FVector Palm=GripPalm(Player,Grip);
            FVector Root=Feet+TowardWasher*(74.+Grip*7.)+Right*(Sign*44.);
            Root.Z=FMath::Min(Palm.Z-8.f,WaterLevel+3.f);
            AppendFleshStrand(Root,Palm,Grip<2 ? 8.:10.);
        }
    }
    if(!FleshTriangles.IsEmpty())
        FleshSurface->CreateMeshSection_LinearColor(0,FleshVertices,FleshTriangles,FleshNormals,
            TArray<FVector2D>(),FleshColors,TArray<FProcMeshTangent>(),false);
    else if(FleshSurface->GetNumSections())FleshSurface->ClearAllMeshSections();
}

void AKMMondayLaundry::UpdateSubmersion(AKMStoryCharacter& Player, AKMStoryMode& Mode,
    APlayerCameraManager& Camera, float Dt)
{
    const FVector Eye=Player.Camera->GetComponentLocation();
    const float Depth=WaterSurfaceAt(Player.GetActorLocation())-Eye.Z;
    if(Depth>=0.f)
    {
        if(SubmergedTime==0.f)
        {
            UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_SUBMERGED eye=%.1f water=%.1f grips=%d"),Eye.Z,Eye.Z+Depth,Grips);
            Mode.PlayCue(TEXT("LaundrySpill"),Eye,.50f,true);
        }
        SubmergedTime+=Dt;
    }
    else SubmergedTime=0.f;

    const float Veil=FMath::Clamp((Depth+12.f)/26.f,0.f,1.f)*.43f;
    if(Veil>0.f || bWaterVeil)
        Camera.SetManualCameraFade(Veil,FLinearColor(.012f,.10f,.13f),false);
    bWaterVeil=Veil>0.f;
}

void AKMMondayLaundry::ReactToFlood(AKMStoryCharacter& Player, AKMStoryMode& Mode)
{
    if(Player.IsPhoneVisible() || Mode.ActiveConversation.IsValid() ||
       GetWorld()->GetTimeSeconds()<Mode.SubtitleUntil)return;
    if(bDoorReactionPending)
    {
        bDoorReactionPending=false;
        Mode.SayStoryText(TEXT("week35.mon.laundry.locked"),TEXT("엥? 문이 왜 잠겼어?"),1.5f);
        UGameplayStatics::PlaySoundAtLocation(this,Thump,Glass,.77f);
        LogLaundryPhase(TEXT("react_locked"));
        return;
    }
    const FVector Eye=Player.Camera->GetComponentLocation();
    const FVector Gaze=Player.Camera->GetForwardVector();
    const FCollisionQueryParams Query(SCENE_QUERY_STAT(MondayLaundryReaction),false,&Player);
    const auto Sees=[&](const FVector& Point,float Range,float Cone)
    {
        const FVector Offset=Point-Eye;
        return Offset.SizeSquared()<FMath::Square(Range) && FVector::DotProduct(Offset.GetSafeNormal(),Gaze)>Cone &&
            !GetWorld()->LineTraceTestByChannel(Eye,Point,ECC_Visibility,Query);
    };
    if(bReactedToRuleAtNight && !bReactedToExtension)
    {
        const FVector Opening((ServicePoolMin.X+ServicePoolMax.X)*.5,ExtensionPoolMin.Y+24.,110.);
        if(Sees(Opening,740.f,.86f))
        {
            bReactedToExtension=true;
            Mode.SayStoryText(TEXT("week35.mon.laundry.react_extension"),TEXT("…원래 저기에도 공간이 있었나?"),2.f);
            LogLaundryPhase(TEXT("react_extension_seen"));
            return;
        }
    }
    if(!bReactedToGrip && Grips && Gaze.Z<-.24)
    {
        for(int32 Index=0;Index<GripPressure();++Index)
            if(Sees(GripPalm(Player,Index),185.f,.77f))
            {
                bReactedToGrip=true;
                Mode.SayStoryText(TEXT("week35.mon.laundry.react_grip"),TEXT("이, 이거 놔!"),1.15f);
                LogLaundryPhase(TEXT("react_grip_seen"));
                return;
            }
    }
    if(FloodReaction==0)
    {
        const FVector Hand=HandLocation+FVector(0,0,22);
        const FVector Mouth=Glass+FVector(40,-8,6);
        const bool bSeesMain=ReachAge()>=FirstReachAt && (Sees(Hand,435.f,.78f) || Sees(Mouth,410.f,.82f));
        const bool bSeesLash=Age-WasherLashStart<1.f && Sees(WasherLashTip(),400.f,.75f);
        if(bSeesMain || bSeesLash)
        {
            FloodReaction=1;
            Mode.SayStoryText(TEXT("week35.mon.laundry.react_hand"),TEXT("이게 뭐야?"),1.22f);
            LogLaundryPhase(TEXT("react_hand"));
            return;
        }
    }
    if(FloodReaction>0 && Age>=.6f && !bNoticedMissingHandle && !bMounted && ValveSocket &&
       Mode.QuestFlow->GetFact(LaundryHandleFact)==0 && Player.CanReach(ValveSocket,220.f,.78f))
        NoticeMissingWheel(Mode);
}

void AKMMondayLaundry::Tick(float Dt)
{
    Super::Tick(Dt);
    if(State==EState::Complete)return;
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    auto* PC=GetWorld()->GetFirstPlayerController();
    auto* P=PC?Cast<AKMStoryCharacter>(PC->GetPawn()):nullptr;
    if(!Mode || !P || !PC->PlayerCameraManager || !Door || !Recovery)return;
    if(State==EState::Day)
    {
        const float Now=GetWorld()->GetTimeSeconds();
        if(!bBasketQuestionSpoken && P->CanControlStoryWorld() && !P->IsPhoneVisible() &&
           !Mode->ActiveConversation.IsValid() && Now>=Mode->SubtitleUntil &&
           Mode->QuestFlow->GetFact(TEXT("mon.laundry.jeongho"))>0 &&
           Mode->QuestFlow->IsQuestActive(TEXT("mon.laundry.talk")))
        {
            bBasketQuestionSpoken=true;
            Mode->SayStoryText(TEXT("week35.mon.day.basket.ask_owner"),TEXT("정호 씨! 이 바구니 누구 건지 아세요?"),2.7f);
        }
        if(!bSaidGoodnight && !P->IsPhoneVisible() && !Mode->ActiveConversation.IsValid() &&
           Now>=Mode->SubtitleUntil && Mode->QuestFlow->IsQuestComplete(TEXT("mon.laundry.evening")))
        {
            bSaidGoodnight=true;
            GoodnightUntil=Now+1.6f;
            Mode->SayStoryText(TEXT("week35.mon.laundry.goodnight"),TEXT("도윤: 에휴, 잠이나 자자."),1.6f);
            UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_GOODNIGHT"));
        }
        return;
    }
    Age+=Dt;
    if(State==EState::Nap)
    {
        PC->PlayerCameraManager->SetManualCameraFade(FMath::Clamp((Age-1.45f)/.55f,0.f,1.f),FLinearColor::Black,false);
        if(Age<2.6f)return;
        Mode->QuestFlow->SetFact(LaundryNightFact,1);
        if(NightBackdrop)
        {
            NightBackdrop->SetActorHiddenInGame(false);
            UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_SKY_ON"));
        }
        UGameplayStatics::PlaySound2D(this,Vibration,.85f);
        WasherAudio->Play();
        PC->SetViewTarget(P);
        PC->PlayerCameraManager->StartCameraFade(1,0,.5f,FLinearColor::Black,false,false);
        P->EnableInput(PC);
        SetState(EState::Ready);
        UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_WAKE_22"));
        return;
    }
    const FVector Pos=P->GetActorLocation();
    if(State==EState::Ready && Mode->QuestFlow->GetFact(TEXT("mon.laundry.read_leak"))>0 &&
        Pos.X>RoomEntry.X-60 && Pos.X<RoomEntry.X+5 && FMath::Abs(Pos.Y-RoomEntry.Y)<70 &&
        FMath::Abs(Pos.Z-RoomEntry.Z)<75)
    {
        Door->SetDoorState(false);
        AttemptStarted=GetWorld()->GetTimeSeconds();
        AttemptRealStarted=FPlatformTime::Seconds();
        Mode->QuestFlow->SetFact(Locked,1);
        Mode->QuestFlow->SetFact(TEXT("mon.laundry.entered"),1);
        SetState(EState::Flood);
        FillProgress=0.f;
        SetExtensionOpen(true);
        SetLeakRate(float(3-FMath::FloorToInt(ValveDegrees/360.f))/3.f);
        ResetHand();
        if(LooseHandle)LooseHandle->SetActorHiddenInGame(WheelPullPath.Num()<2 || bMounted);
        UGameplayStatics::PlaySoundAtLocation(this,Thump,Glass,.95f);
        Mode->PlayCue(TEXT("LaundrySpill"),LeakAudio->GetComponentLocation(),.50f);
        Mode->SayStoryText(TEXT("week35.mon.laundry.inspect_leak"),TEXT("어디서 물이 샌다는 거야?"),1.25f);
        UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_BEGIN"));
        LogLaundryPhase(TEXT("locked"));
    }
    if(State==EState::Flood)
    {
        if(Age>=.44f)
        {
            FillProgress=FMath::Min(1.f,FillProgress+Dt/FMath::Max(10.f,RiseSeconds)*FlowRate);
            // The return lane stays usable during the search; the final surge reaches eye level.
            const float Depth=FillProgress<.56f ? 47.f*(FillProgress/.56f) : FillProgress<.81f ?
                FMath::Lerp(47.f,104.f,(FillProgress-.56f)/.25f) : FMath::Lerp(104.f,MaxDepth,(FillProgress-.81f)/.19f);
            SetWater(Depth);
        }
        UpdateMissingWheel(*Mode);
        if(Drum)Drum->AddActorLocalRotation(FRotator(Dt*150.f,0,0));
        for(AActor* Rotor:RunningDrums)
            if(Rotor)Rotor->AddActorLocalRotation(FQuat(FVector::UpVector,Dt*3.3f));
        const bool bHolding=Mode->QuestFlow->GetFact(LaundryHandleFact)>0;
        if(bHolding && LooseHandle && LooseHandle->GetAttachParentActor()!=P)
        {
            LooseHandle->AttachToComponent(P->Camera,FAttachmentTransformRules::KeepWorldTransform);
            LooseHandle->SetActorRelativeLocation(FVector(58,21,-24));
            LooseHandle->SetActorRelativeRotation(FRotator(42,-20,0));
            UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_HANDLE_CARRIED"));
        }
        MoveHand(*P,*Mode,Dt);
        const float Counter=ApplyGripPull(*P,*Mode,Dt);
        UpdateSubmersion(*P,*Mode,*PC->PlayerCameraManager,Dt);
        ReactToFlood(*P,*Mode);
        P->LaundryMovementScale=Grips ? FMath::Max(.36f,.90f-GripPressure()*.105f):1.f;
        TurnValve(*P,*Mode,Dt);
        if(Mode->QuestFlow->GetFact(Valve)>0)
        {
            LogLaundryPhase(TEXT("drain"));
            bValveInputArmed=bTurning=false;
            WasherAudio->FadeOut(1.f,0);
            DrainFrom=Surface;
            Mode->PlayCue(TEXT("LaundryDrain"),Drain,.69f);
            SetState(EState::Draining);
            UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_VALVE level=%.1f grips=%d"),Surface,Grips);
        }
        else if(Grips && Counter<.35f && FVector::Dist2D(P->GetActorLocation(),Glass+FVector(50,0,0))<WasherCaptureRadius)
            BeginWasherCapture(*P,*Mode,*PC);
        else if(SubmergedTime>=.86f)
        {
            P->PhoneDocuments->Close();P->Messenger->Close();
            P->DisableInput(PC);
            P->GetCharacterMovement()->StopMovementImmediately();
            bValveInputArmed=bTurning=false;
            SetState(EState::Dragged);
            NextPullAim=0.f;
            NextDragSound=0.f;
            UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_DRAGGED_UNDER at=%s"),*P->GetActorLocation().ToString());
        }
    }
    if(State==EState::Dragged)
    {
        ApplyGripPull(*P,*Mode,Dt);
        const FVector Current=P->GetActorLocation();
        const FVector Look(PullAim.X,PullAim.Y,Current.Z-32.f);
        PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(),(Look-P->Camera->GetComponentLocation()).Rotation(),Dt,5.f));
        if(FVector::Dist2D(Current,Glass+FVector(50,0,0))<WasherCaptureRadius)
            BeginWasherCapture(*P,*Mode,*PC);
    }
    if(State==EState::Draining)
    {
        SetWater(FMath::Lerp(DrainFrom,0.f,FMath::Clamp(Age/2.1f,0.f,1.f)));
        if(bWaterVeil)UpdateSubmersion(*P,*Mode,*PC->PlayerCameraManager,0.f);
        P->LaundryMovementScale=Grips ? FMath::Lerp(.55f,1.f,FMath::Clamp(Age/1.f,0.f,1.f)):1.f;
        if(Age>=2.1f)
        {
            Grips=0;
            P->LaundryMovementScale=1.f;
            Mode->QuestFlow->SetFact(TEXT("mon.laundry.grips"),0);
            Mode->QuestFlow->SetFact(Locked,0);
            Mode->QuestFlow->SetFact(TEXT("mon.laundry.unlatched"),1);
            Mode->PlayCue(TEXT("LaundryUnlatch"),Door->FocusLocation(),.60f);
            SetState(EState::Released);
            LogLaundryPhase(TEXT("unlatched"));
            UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_UNLATCHED"));
        }
    }
    if(State==EState::Caught)
    {
        if(CapturePorthole)
        {
            const float Shut=FMath::SmoothStep(0.f,1.f,FMath::Clamp((Age-.48f)/.33f,0.f,1.f));
            CapturePorthole->SetActorRotation(FRotator(0,FMath::Lerp(-83.f,0.f,Shut),0));
        }
        if(Age>=.81f && Age-Dt<.81f)Mode->PlayCue(TEXT("DoorLatch"),Glass,.82f,true);
        const float Dark=FMath::Clamp((Age-1.15f)/.35f,0.f,1.f);
        PC->PlayerCameraManager->SetManualCameraFade(Dark,FLinearColor::Black,false);
        if(Age>=1.68f)
        {
            WasherAudio->Stop();
            ResetFloodAttempt(*Mode);
            bWaterVeil=false;
            Door->SetDoorState(false,true);
            Mode->QuestFlow->SetFact(Locked,0);
            Mode->QuestFlow->AddFact(TEXT("mon.laundry.retries"));
            P->LaundryMovementScale=1.f;
            P->SetActorLocation(Recovery->GetActorLocation(),false,nullptr,ETeleportType::TeleportPhysics);
            PC->SetControlRotation(Recovery->GetActorRotation());
            PC->SetViewTarget(P);
            PC->PlayerCameraManager->StartCameraFade(1,0,.48f,FLinearColor::Black,false,false);
            Mode->ShowDeath(TEXT("death.mon.laundry"),TEXT("세탁기 속으로 끌려 들어갔다."),
                TEXT("death.mon.laundry.respawn"),TEXT("세탁실 문 앞에서 다시 시작합니다."));
            WasherAudio->Play();
            P->EnableInput(PC);
            SetState(EState::Ready);
            SetExtensionOpen(false);
            UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_RETRY held=%d mounted=%d angle=%.2f"),Mode->QuestFlow->GetFact(LaundryHandleFact),bMounted,ValveDegrees);
        }
    }
    if(State==EState::Released && Door->bDoorOpen && Pos.X>RoomEntry.X+78 && Pos.X<RoomEntry.X+210 &&
        FMath::Abs(Pos.Y-RoomEntry.Y)<92)
    {
        Mode->QuestFlow->SetFact(Escape,1);
        SetState(EState::Complete);
        SetExtensionOpen(false);
        Mode->SayStoryText(TEXT("week35.mon.laundry.escape.line"),TEXT("물은 멎었고… 일단 숙소로 가자."),2.8f);
        LogLaundryPhase(TEXT("exit"));
        UE_LOG(LogTemp,Display,TEXT("KM_LAUNDRY_EXIT"));
    }
    if(State==EState::Flood || State==EState::Draining || State==EState::Dragged)
    {
        const float Now=GetWorld()->GetTimeSeconds();
        if(Now>=NextVisual){NextVisual=Now+.05f;UpdateTendrils(*P);}
    }
    else if(FleshSurface->GetNumSections())FleshSurface->ClearAllMeshSections();
    P->bLaundryWetFeet=HasWetFootstep(*P);
}
