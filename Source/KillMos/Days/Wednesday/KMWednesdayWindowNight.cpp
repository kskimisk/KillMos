#include "KMWednesdayWindowNight.h"
#include "KMWednesdayNoiseRoom.h"

#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/BoxComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/LocalLightComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Light.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "KMPhoneDocuments.h"
#include "KMQuestDaily.h"
#include "KMSharedLayout.h"
#include "KMSiteAuthoring.h"
#include "KMStoryCharacter.h"
#include "KMStoryMessenger.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    constexpr float OpeningSeconds=.85f;
    constexpr float ClosingSeconds=1.1f;
    constexpr float CrossingOpen=.85f;
    constexpr float WalkingSpeed=135.f;
    constexpr int32 MaxOldPrints=18;
    using WPhase=EKMWednesdayWindowPhase;
}

AKMWednesdayWindowNight::AKMWednesdayWindowNight()
{
    PrimaryActorTick.bCanEverTick=true;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Stair crossing")));
    Frame=CreateDefaultSubobject<USceneComponent>(TEXT("Window frame"));
    Frame->SetupAttachment(RootComponent);
    Sash=CreateDefaultSubobject<USceneComponent>(TEXT("Side hung casement"));
    Sash->SetupAttachment(Frame);
    Sash->SetRelativeLocation(FVector(-76,0,0));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Casement(TEXT("/Game/Architecture/CheongsolShared/InteriorFinish/Corridors/SM_Cheongsol_CorridorRearWindow.SM_Cheongsol_CorridorRearWindow"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Glass(TEXT("/Game/Story/Week35/Monday/Laundry/M_LaundryGlass.M_LaundryGlass"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Metal(TEXT("/Game/Story/Week35/Monday/Laundry/M_LaundrySteel.M_LaundrySteel"));
    auto MeshPart=[this](const TCHAR* Name,USceneComponent* Parent,UStaticMesh* Mesh,UMaterialInterface* Material,FVector Center,FVector Scale)
    {
        auto* Part=CreateDefaultSubobject<UStaticMeshComponent>(FName(Name));
        Part->SetupAttachment(Parent); Part->SetStaticMesh(Mesh);
        if(Material)Part->SetMaterial(0,Material);
        Part->SetRelativeLocation(Center); Part->SetRelativeScale3D(Scale);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetCanEverAffectNavigation(false);
        return Part;
    };
    MeshPart(TEXT("Villa aluminium window"),Sash,Casement.Object,nullptr,{76,0,0},{1.1875,.20,2.08});
    MeshPart(TEXT("Clear stair glazing"),Sash,Cube.Object,Glass.Object,{76,0,104},{1.47,.018,2.03})->SetCastShadow(false);
    MeshPart(TEXT("Left jamb"),Frame,Cube.Object,Metal.Object,{-79,0,106},{.055,.085,2.24});
    MeshPart(TEXT("Right jamb"),Frame,Cube.Object,Metal.Object,{79,0,106},{.055,.085,2.24});
    MeshPart(TEXT("Lintel"),Frame,Cube.Object,Metal.Object,{0,0,216},{1.63,.085,.065});
    Latch=CreateDefaultSubobject<USceneComponent>(TEXT("Casement latch spindle"));
    Latch->SetupAttachment(Sash);Latch->SetRelativeLocation({79,3,108});
    MeshPart(TEXT("Latch spindle"),Latch,Cube.Object,Metal.Object,{0,2,0},{.044,.065,.044});
    MeshPart(TEXT("Window lever"),Latch,Cube.Object,Metal.Object,{0,5,-6},{.035,.032,.14});
    auto Box=[this](const TCHAR* Name,USceneComponent* Parent,FVector Center,FVector Extent)
    {
        auto* Component=CreateDefaultSubobject<UBoxComponent>(FName(Name));
        Component->SetupAttachment(Parent);Component->SetBoxExtent(Extent);
        Component->SetRelativeLocation(Center);
        Component->SetCollisionProfileName(TEXT("BlockAllDynamic"));
        Component->SetGenerateOverlapEvents(false);Component->SetCanEverAffectNavigation(false);
        Component->CanCharacterStepUpOn=ECB_No;
        return Component;
    };
    SashCollision=Box(TEXT("Moving glass collision"),Sash,{76,0,100},{76,3.2,119});
    JambCollision.Add(Box(TEXT("Left frame collision"),Frame,{-79,0,104},{3,4,120}));
    JambCollision.Add(Box(TEXT("Right frame collision"),Frame,{79,0,104},{3,4,120}));
    JambCollision.Add(Box(TEXT("Upper frame collision"),Frame,{0,0,218},{81,4,3}));

    static ConstructorHelpers::FObjectFinder<UStaticMesh> Tread(TEXT("/Game/Story/Week35/SundayShop/SM_ReturnShoeprint.SM_ReturnShoeprint"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ink(TEXT("/Game/Story/Week35/SundayShop/M_ReturnShoeprint.M_ReturnShoeprint"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Fresh(TEXT("/Game/Story/Week35/SundayShop/M_SundayFreshStep.M_SundayFreshStep"));
    OldPrints=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Empty tracks"));
    LeadingPrint=CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Newest shoeprint"));
    for(auto* Prints:{OldPrints.Get(),LeadingPrint.Get()})
    {
        Prints->SetupAttachment(RootComponent);Prints->SetStaticMesh(Tread.Object);
        Prints->SetMaterial(0,Prints==OldPrints.Get() ? Ink.Object:Fresh.Object);
        Prints->SetCollisionEnabled(ECollisionEnabled::NoCollision);Prints->SetCanEverAffectNavigation(false);
        Prints->SetCastShadow(false);
    }
    StairGlow=CreateDefaultSubobject<UPointLightComponent>(TEXT("Red window spill"));
    StairGlow->SetupAttachment(RootComponent);StairGlow->SetRelativeLocation({-38,85,199});
    StairGlow->SetLightColor(FLinearColor(1.f,.036f,.018f));StairGlow->SetIntensity(30);
    StairGlow->SetAttenuationRadius(650.f);StairGlow->SetCastShadows(false);StairGlow->SetVisibility(false);
    StairVolume=CreateDefaultSubobject<UBoxComponent>(TEXT("Stairwell grading bounds"));
    StairVolume->SetupAttachment(RootComponent);
    StairVolume->SetRelativeLocation({32,-53,350});
    StairVolume->SetBoxExtent({380,355,550});
    StairVolume->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    StairVolume->SetGenerateOverlapEvents(false);
    StairExposure=CreateDefaultSubobject<UPostProcessComponent>(TEXT("Stairwell exposure"));
    StairExposure->SetupAttachment(StairVolume);
    StairExposure->bUnbound=false;
    StairExposure->BlendRadius=95;
    StairExposure->Priority=20;
    StairExposure->Settings.bOverride_AutoExposureBias=true;
    StairExposure->Settings.AutoExposureBias=-2.5f;
    StairExposure->Settings.bOverride_SceneColorTint=true;
    StairExposure->Settings.SceneColorTint=FLinearColor::White;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> NormalNight(TEXT("/Game/Story/Art/Arrival/M_NightSky.M_NightSky"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> ResidentNight(TEXT("/Game/Story/Week35/SundayShop/M_2118Sky.M_2118Sky"));
    OrdinarySky=NormalNight.Object;
    RedSky=ResidentNight.Object;

    static ConstructorHelpers::FObjectFinder<USoundBase> KeyTone(TEXT("/Game/Story/Week35/SundayShop/A_SelfCheckout.A_SelfCheckout"));
    DoorKeypad=CreateDefaultSubobject<UAudioComponent>(TEXT("201 lock keypad"));
    DoorKeypad->SetupAttachment(RootComponent);
    DoorKeypad->bAutoActivate=false;
    DoorKeypad->SetSound(KeyTone.Object);
    DoorKeypad->SetVolumeMultiplier(.55f);
    DoorKeypad->SetPitchMultiplier(.88f);
    DoorKeypad->bOverrideAttenuation=true;
    DoorKeypad->AttenuationOverrides.AttenuationShapeExtents=FVector(70,0,0);
    DoorKeypad->AttenuationOverrides.FalloffDistance=750.f;
}

void AKMWednesdayWindowNight::BeginPlay()
{
    Super::BeginPlay();
    bStartAfterMopReturn=GetWorld()->WorldType==EWorldType::Game &&
        FParse::Param(FCommandLine::Get(),TEXT("KMWednesday2159")) &&
        UGameplayStatics::GetCurrentLevelName(this,true)==TEXT("L_Wednesday");
    Frame->SetVisibility(false,true);
    SashCollision->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for(UBoxComponent* Box:JambCollision)Box->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    for (TActorIterator<AKMQuestScenePhase> It(GetWorld()); It; ++It)
    {
        if (!It->Sky) continue;
        BuildingPhase=*It;
        AddTickPrerequisiteActor(BuildingPhase);
        break;
    }
    // Tread heights are refined by a floor trace at each stamp. The midlanding has room to step aside.
    Path={{27,-262,-114},{27,-44,-20},{27,36,16},{27,119,34},{-160,119,34},
          {-160,76,36},{-160,-240,178},{-160,-267,184},{200,-267,184},{213,-73,184}};
    // The door's world transform can differ from the frame after a layout edit.
    if(ResidentDoor)
    {
        ResidentDoor->DoorCloseCue=TEXT("MetalDoorHit");
        const FTransform Door=ResidentDoor->GetActorTransform();
        const FVector Outside=Door.TransformPosition({-48,-ResidentDoor->DoorWidth*.5f,0});
        const FVector Inside=Door.TransformPosition({76,-ResidentDoor->DoorWidth*.5f,0});
        Path.Add(GetActorTransform().InverseTransformPosition(Outside));
        Path.Add(GetActorTransform().InverseTransformPosition(Inside));
    }
    else
    {
        Path.Add({270,-82,184});Path.Add({388,-82,184});
    }
    DoorKeypad->SetRelativeLocation(Path.Last(1)+FVector(0,0,105));
}

bool AKMWednesdayWindowNight::RestoreMopReturn(AKMStoryMode& Mode,AKMStoryCharacter& Player,APlayerController& Controller)
{
    const TArray<FName> DayJobs={TEXT("wed.work.kit"),TEXT("wed.day"),TEXT("wed.work.ledger"),
        TEXT("wed.work.call"),TEXT("wed.work.log"),TEXT("wed.work.wipe"),TEXT("wed.work.return")};
    const FName SupplyRoom(TEXT("Door.301"));
    const TArray<FName> DayDoors={TEXT("Door.ANNEX_ENTRY"),TEXT("Door.MAIN_ENTRY"),SupplyRoom};
    TMap<FName,AKMStoryEditableProp*> Jobs,Doors;
    for(TActorIterator<AKMStoryEditableProp> It(GetWorld());It;++It)
    {
        if(DayJobs.Contains(It->RequiredQuest))
            Jobs.Add(It->RequiredQuest,*It);
        const auto* Binding=It->FindComponentByClass<UKMSharedPlacementComponent>();
        if(Binding && Binding->bDoorDimensions && DayDoors.Contains(Binding->SourceId))
            Doors.Add(Binding->SourceId,*It);
    }
    if(Jobs.Num()!=DayJobs.Num() || Doors.Num()!=DayDoors.Num())return false;
    auto* HandIn=Cast<AKMQuestPortablePlace>(Jobs[TEXT("wed.work.return")]);
    if(!HandIn || !HandIn->Item || !HandIn->PlacementAnchor || HandIn->PlacedFact.IsNone())return false;

    // Use the authored completion facts and normal save/restore path. The pickup
    // remains completed even though the returned mop is no longer in the player's hands.
    auto& Flow=*Mode.QuestFlow;
    FKMQuestSnapshot Snapshot=Flow.CaptureSnapshot();
    for(FName Id:DayJobs)
    {
        Snapshot.Completed.AddUnique(Id);
        const auto* Prop=Jobs[Id];
        if(!Prop->CompletionFact.IsNone())
            Snapshot.Facts.Add(Prop->CompletionFact,Prop->CompletionFactValue);
    }
    Snapshot.Facts.Add(HandIn->Item->HeldFact,0);
    Snapshot.Facts.Add(HandIn->PlacedFact,1);
    Snapshot.Completed.AddUnique(TEXT("wed.noise.day"));
    Snapshot.Facts.Add(TEXT("wed.noise.visited"),1);
    Snapshot.Facts.Add(TEXT("wed.clock"),21*60+59);
    if(!Flow.RestoreSnapshot(Snapshot) || !HandIn->Item->PlaceAt(HandIn->PlacementAnchor))return false;
    for(const auto& Job:Jobs)
        if(Job.Value!=HandIn->Item.Get())Job.Value->RestoreInteractionState(true);
    for(const auto& Door:Doors)Door.Value->SetDoorState(true,true);

    // Player-side stance of the normal hand-in, relative to the basket's placement anchor.
    const FVector Stance=HandIn->PlacementAnchor->GetActorTransform().TransformPosition(FVector(1,-75,86));
    const FRotator Facing(0,(Doors[SupplyRoom]->GetActorLocation()-Stance).Rotation().Yaw,0);
    Player.GetCharacterMovement()->StopMovementImmediately();
    Player.SetActorLocationAndRotation(Stance,Facing,false,nullptr,ETeleportType::TeleportPhysics);
    Controller.SetControlRotation(Facing);
    if(!Flow.IsQuestActive(TEXT("wed.start")) || Flow.GetFact(TEXT("wed.rain"))>0)return false;
    UE_LOG(LogTemp,Display,TEXT("KM_GAME_WED_2159_READY world=Game map=L_Wednesday clock=%d player=%s mop=%s active_descent=1"),
        Flow.GetFact(TEXT("wed.clock")),*Player.GetActorLocation().ToString(),*HandIn->Item->GetActorLocation().ToString());
    return true;
}

void AKMWednesdayWindowNight::SetBuildingLighting(int32 Desired)
{
    if(LightingState==Desired)return;
    if(LightingState<0)
    {
        // Lights in the shared building are components on visual actors. The light
        // proxies in the story level deliberately have their rendering disabled.
        Lamps.Reset();
        for(TActorIterator<AActor> It(GetWorld());It;++It)
        {
            if(*It==this)continue;
            if(It->ActorHasTag(TEXT("KMCommon:Part.Architecture_night_sky")))
                SkyShell=It->FindComponentByClass<UStaticMeshComponent>();
            TInlineComponentArray<ULocalLightComponent*> Parts(*It);
            for(auto* Lamp:Parts)
            {
                const FVector At=GetActorTransform().InverseTransformPosition(Lamp->GetComponentLocation());
                if (At.X < -530 || At.X > 675 || At.Y < -505 || At.Y > 805 || At.Z < -160 || At.Z > 1030)
                    continue;
                Lamps.Add({Lamp,Lamp->Intensity,Lamp->GetLightColor()});
            }
        }
        if(!SkyShell)return;
    }
    LightingState=Desired;
    const bool bAnomaly=Desired==2;
    auto* Material=bAnomaly ? RedSky.Get() : OrdinarySky.Get();
    if(Desired>0 && Material)
    {
        if(BuildingPhase && BuildingPhase->Sky)
            BuildingPhase->Sky->GetStaticMeshComponent()->SetMaterial(0,Material);
        if(SkyShell)SkyShell->SetMaterial(0,Material);
    }
    for(const auto& Lamp:Lamps)
        if(auto* Component=Lamp.Component.Get())
        {
            const FVector At=GetActorTransform().InverseTransformPosition(Component->GetComponentLocation());
            // In daylight retain the room lights. Only overlapping stairwell fills need balancing.
            const bool bNearFlights=At.X>=-300 && At.X<=230 && At.Y>=-440 && At.Y<=210;
            const float DayScale=bNearFlights ? .24f : 1.f;
            const float Scale=Desired==0 ? DayScale : (bAnomaly ? NightLampIntensityScale : .16f);
            Component->SetIntensity(Lamp.Intensity*Scale);
            Component->SetLightColor(bAnomaly ? NightLampColor : Lamp.Color);
        }
    StairExposure->Settings.AutoExposureBias=Desired==0 ? -2.5f : (bAnomaly ? NightExposureBias : -1.35f);
    StairExposure->Settings.SceneColorTint=bAnomaly ? NightGradingTint : FLinearColor::White;
    UE_LOG(LogTemp,Display,TEXT("KM_WED_EXTERIOR state=%d lamps=%d sky=%s physical=%s"),Desired,Lamps.Num(),
           Desired>0 ? *GetNameSafe(Material) : TEXT("day"),*GetNameSafe(SkyShell));
}

void AKMWednesdayWindowNight::Change(WPhase NewPhase)
{
    Phase=NewPhase;Age=0;
}

void AKMWednesdayWindowNight::SetOpening(AKMStoryMode& Mode,float Amount)
{
    OpeningAmount=FMath::Clamp(Amount,0.f,1.f);
    Sash->SetRelativeRotation(FRotator(0,-91.f*FMath::SmoothStep(0.f,1.f,OpeningAmount),0));
    const float RattleTwist=RattleAge<.32f ? 14.f*FMath::Sin(RattleAge*45.f)*(1-RattleAge/.32f):0.f;
    Latch->SetRelativeRotation(FRotator(0,0,78.f*FMath::Clamp(OpeningAmount*3.f,0.f,1.f)+RattleTwist));
    const bool Clear=bNightLit && OpeningAmount>=CrossingOpen;
    if(Clear!=bWasClear)
    {
        bWasClear=Clear;Mode.QuestFlow->SetFact(TEXT("wed.window.open"),Clear ? 1:0);
        UE_LOG(LogTemp,Display,TEXT("KM_WED_WINDOW clear=%d opening=%.2f"),Clear,OpeningAmount);
    }
}

void AKMWednesdayWindowNight::SetNight(AKMStoryMode& Mode,bool bNight)
{
    bNightLit=bNight;
    Frame->SetVisibility(bNight,true);
    const ECollisionEnabled::Type Collision=bNight ? ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision;
    SashCollision->SetCollisionEnabled(Collision);
    for(UBoxComponent* Box:JambCollision)Box->SetCollisionEnabled(Collision);
    StairGlow->SetVisibility(bNight);
    SetBuildingLighting(bNight ? 2 : 1);
    Mode.QuestFlow->SetFact(TEXT("wed.window.night"),bNight ? 1:0);
    Mode.QuestFlow->SetFact(TEXT("wed.clock"),bNight ? 1320:1319);
    SetOpening(Mode,0);
    UE_LOG(LogTemp,Display,TEXT("KM_WED_NIGHT on=%d clock=%d sash_collision=%d red_light=%d"),bNight,bNight ? 1320:1319,int32(Collision),StairGlow->IsVisible());
}

void AKMWednesdayWindowNight::CloseWindow(AKMStoryMode& Mode,float DeltaSeconds)
{
    if(OpeningAmount<=0.f || DeltaSeconds<=0.f)return;
    if(OpeningAmount>=1.f)
    {
        Mode.PlayCue(TEXT("WindowClose"),Latch->GetComponentLocation(),.55f);
        UE_LOG(LogTemp,Display,TEXT("KM_WED_WINDOW_FOLEY close"));
    }
    SetOpening(Mode,OpeningAmount-DeltaSeconds/ClosingSeconds);
}

void AKMWednesdayWindowNight::StartNight(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    SetNight(Mode,true);PreviousPlayer=GetActorTransform().InverseTransformPosition(Player.GetActorLocation());
    bCrossing=bThrough=false;
    Change(WPhase::Wait);
}

bool AKMWednesdayWindowNight::CanRattle() const
{
    return bNightLit && Phase!=WPhase::Caught && OpeningAmount<.05f && !bThrough;
}

bool AKMWednesdayWindowNight::Rattle(AKMStoryMode& Mode)
{
    if(!CanRattle() || RattleAge<.45f)return false;
    RattleAge=0;
    Mode.PlayCue(TEXT("DoorLatch"),Latch->GetComponentLocation(),.42f);
    if(Mode.QuestFlow->GetFact(TEXT("wed.window.touched"))==0)
        Mode.SayStoryText(TEXT("wed.window.stuck"),TEXT("하…… 여기도 창문이 난리네."),2.6f);
    Mode.QuestFlow->SetFact(TEXT("wed.window.touched"),1);
    UE_LOG(LogTemp,Display,TEXT("KM_WED_WINDOW_RATTLE opening=%.2f"),OpeningAmount);
    return true;
}

void AKMWednesdayWindowNight::Stamp(AKMStoryMode& Mode,const FVector& Local,const FVector& Heading)
{
    const FVector Forward=GetActorTransform().TransformVectorNoScale(Heading).GetSafeNormal2D();
    const int32 Side=(StepCount++%2) ? 1:-1;
    FVector Foot=GetActorTransform().TransformPosition(Local)+FVector::CrossProduct(FVector::UpVector,Forward)*(8.f*Side);
    FHitResult Hit;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(WednesdayResidentFloor),false,this);
    Query.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this,0));
    if(ResidentDoor)Query.AddIgnoredActor(ResidentDoor);
    if(GetWorld()->LineTraceSingleByChannel(Hit,Foot+FVector(0,0,44),Foot-FVector(0,0,52),ECC_Visibility,Query) && Hit.ImpactNormal.Z>.65)
        Foot.Z=Hit.ImpactPoint.Z;
    Foot.Z+=.7f;
    const FTransform NewStamp(FRotator(0,Forward.Rotation().Yaw+4.f*Side,0),Foot,FVector(1.15,Side*1.15,1));
    FTransform Prev;
    if(LeadingPrint->GetInstanceTransform(0,Prev,true))
    {
        if(OldPrints->GetInstanceCount()>=MaxOldPrints)OldPrints->RemoveInstance(0);
        OldPrints->AddInstance(Prev,true);LeadingPrint->UpdateInstanceTransform(0,NewStamp,true,true);
    }
    else LeadingPrint->AddInstance(NewStamp,true);
    Mode.PlayCue(Side>0 ? TEXT("ShoeDrag"):TEXT("Step"),Foot+FVector(0,0,8),Side>0 ? .64f:.43f);
}

void AKMWednesdayWindowNight::NewResident(AKMStoryMode& Mode)
{
    NextPoint=1;StampDistance=0;StepCount=0;OldPrints->ClearInstances();LeadingPrint->ClearInstances();
    ResidentPosition=GetActorTransform().TransformPosition(Path[0]);
    bRoomOpened=false;
    Mode.QuestFlow->AddFact(TEXT("wed.window.cycle"));
    Stamp(Mode,Path[0],Path[1]-Path[0]);
    Change(WPhase::Approaching);
    UE_LOG(LogTemp,Display,TEXT("KM_WED_RESIDENT cycle=%d start=%s"),Mode.QuestFlow->GetFact(TEXT("wed.window.cycle")),*ResidentPosition.ToString());
}

bool AKMWednesdayWindowNight::TouchesPlayer(const FVector& LocalStart,const FVector& LocalEnd,const AKMStoryCharacter& Player) const
{
    const FVector P=GetActorTransform().InverseTransformPosition(Player.GetActorLocation());
    const FVector Nearest=FMath::ClosestPointOnSegment(P-FVector(0,0,Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()),LocalStart,LocalEnd);
    return FMath::Abs(P.Z-Nearest.Z-Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight())<64.f &&
           FVector::DistSquared2D(P,Nearest)<FMath::Square(Player.GetCapsuleComponent()->GetScaledCapsuleRadius()+19.f);
}

void AKMWednesdayWindowNight::SetRoomDoor(AKMStoryMode& Mode,bool bOpen)
{
    bRoomOpened=bOpen;
    if(ResidentDoor)ResidentDoor->SetDoorState(bOpen);
    Mode.QuestFlow->SetFact(TEXT("wed.window.door.open"),bOpen ? 1:0);
    if(bOpen)Mode.PlayCue(TEXT("DoorLatch"),GetActorTransform().TransformPosition(Path.Last(1))+FVector(0,0,100),.53f);
}

void AKMWednesdayWindowNight::MoveResident(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt)
{
    FVector Local=GetActorTransform().InverseTransformPosition(ResidentPosition);
    float Remaining=WalkingSpeed*Dt;
    while(Remaining>0 && Path.IsValidIndex(NextPoint))
    {
        const FVector Vector=Path[NextPoint]-Local;
        const float Length=Vector.Size();
        const float Distance=FMath::Min(Remaining,Length);
        const FVector Direction=Vector.GetSafeNormal();
        const FVector End=Local+Direction*Distance;
        if(!bThrough && TouchesPlayer(Local,End,Player))
        {
            Catch(Mode,Player);return;
        }
        for(float First=35.f-StampDistance;First<=Distance;First+=35.f)Stamp(Mode,Local+Direction*First,Direction);
        StampDistance=FMath::Fmod(StampDistance+Distance,35.f);
        Local=End;ResidentPosition=GetActorTransform().TransformPosition(Local);
        Remaining-=Distance;
        if(Distance<Length)break;
        ++NextPoint;
        if(NextPoint==2)
        {
            Mode.PlayCue(TEXT("WindowOpen"),Latch->GetComponentLocation(),.55f);
            UE_LOG(LogTemp,Display,TEXT("KM_WED_WINDOW_FOLEY open"));
            Change(WPhase::Opening);return;
        }
        if(NextPoint==Path.Num()-1)
        {
            DoorKeypad->Play();
            Change(WPhase::Unlocking);return;
        }
        if(NextPoint==Path.Num())
        {
            Change(WPhase::Inside);return;
        }
    }
}

void AKMWednesdayWindowNight::Catch(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    Mode.QuestFlow->AddFact(TEXT("wed.window.caught"));
    Player.GetCharacterMovement()->StopMovementImmediately();
    auto* PC=Cast<APlayerController>(Player.GetController());
    if(PC)
    {
        if(Player.Messenger)Player.Messenger->Close();
        if(Player.PhoneDocuments)Player.PhoneDocuments->Close();
        Player.DisableInput(PC);
        if(PC->PlayerCameraManager)PC->PlayerCameraManager->StartCameraFade(0,1,.28f,FLinearColor::Black,true,true);
    }
    Mode.PlayCue(TEXT("InnerBreath"),Player.GetActorLocation(),.4f,true);
    Change(WPhase::Caught);
    UE_LOG(LogTemp,Display,TEXT("KM_WED_CONTACT player=%s resident=%s"),*Player.GetActorLocation().ToString(),*ResidentPosition.ToString());
}

void AKMWednesdayWindowNight::Restore(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    if(bRoomOpened)SetRoomDoor(Mode,false);
    OldPrints->ClearInstances();LeadingPrint->ClearInstances();
    SetNight(Mode,false);
    const FVector Retry=GetActorTransform().TransformPosition({-160,-245,274});
    Player.SetActorLocation(Retry,false,nullptr,ETeleportType::TeleportPhysics);
    Player.GetCharacterMovement()->StopMovementImmediately();
    if(auto* PC=Cast<APlayerController>(Player.GetController()))
    {
        PC->SetControlRotation(FRotator(0,GetActorRotation().Yaw+90,0));
        Player.EnableInput(PC);
        if(PC->PlayerCameraManager)PC->PlayerCameraManager->StartCameraFade(1,0,.32f,FLinearColor::Black,true,false);
    }
    Mode.ShowDeath(TEXT("death.wed.window"),TEXT("창가의 손에 붙잡혔다."),
        TEXT("death.wed.window.respawn"),TEXT("계단에서 다시 시작합니다."));
    Mode.QuestFlow->AddFact(TEXT("wed.window.retry"));
    Change(WPhase::RetryApproach);
    UE_LOG(LogTemp,Display,TEXT("KM_WED_LOCAL_RETRY at=%s"),*Retry.ToString());
}

void AKMWednesdayWindowNight::CheckPass(AKMStoryMode& Mode,const AKMStoryCharacter& Player)
{
    const FVector Local=GetActorTransform().InverseTransformPosition(Player.GetActorLocation());
    const bool OnStairs=FMath::Abs(Local.X)<76.f && Local.Z>35 && Local.Z<185;
    if(OnStairs && PreviousPlayer.Y>=0 && Local.Y<0 && bWasClear)bCrossing=true;
    if(!OnStairs || Local.Y>35)bCrossing=false;
    if(bCrossing && Local.Y<-67.f && !bThrough)
    {
        bThrough=true;bCrossing=false;
        Mode.QuestFlow->SetFact(TEXT("wed.window.pass"),1);
        Mode.QuestFlow->SetFact(TEXT("wed.closed"),1);
        UE_LOG(LogTemp,Display,TEXT("KM_WED_WALKED_THROUGH at=%s"),*Player.GetActorLocation().ToString());
    }
    PreviousPlayer=Local;
}

void AKMWednesdayWindowNight::Tick(float Dt)
{
    Super::Tick(Dt);
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    auto* Player=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
    if(!Mode || !Mode->QuestFlow || !Player)return;
    if(bStartAfterMopReturn)
    {
        auto* Controller=Cast<APlayerController>(Player->GetController());
        const auto* Layout=ResidentDoor ? ResidentDoor->FindComponentByClass<UKMSharedPlacementComponent>() : nullptr;
        if(!Controller || !Mode->QuestFlow->Definition || !Layout || !Layout->IsResolved())return;
        bStartAfterMopReturn=false;
        if(!RestoreMopReturn(*Mode,*Player,*Controller))
        {
            UE_LOG(LogTemp,Error,TEXT("KM_GAME_WED_2159_FAILED Could not restore the Wednesday hand-in."));
            Mode->Say(TEXT("301호 밀대 반납 지점을 불러오지 못했습니다."),8);
        }
    }
    if(!NoiseRoom)NoiseRoom=GetWorld()->SpawnActor<AKMWednesdayNoiseRoom>();
    if(NoiseRoom)
    {
        SetBuildingLighting(Mode->QuestFlow->GetFact(TEXT("wed.noise.ten"))>0 ? 2 :
            Mode->QuestFlow->GetFact(TEXT("wed.work.returned"))>0 ? 1 : 0);
        NoiseRoom->Advance(*Mode,*Player,Dt);
        return;
    }
    Age+=Dt;RattleAge+=Dt;
    if(Phase==WPhase::Day)
    {
        SetBuildingLighting(Mode->QuestFlow->GetFact(TEXT("wed.work.returned"))>0 ? 1 : 0);
        if(Mode->QuestFlow->GetFact(TEXT("wed.rain"))>0)
        {
            if(Mode->QuestFlow->GetFact(TEXT("wed.closed"))>0)
            {
                SetNight(*Mode,true);bThrough=true;Change(WPhase::Wait);
            }
            else StartNight(*Mode,*Player);
        }
        return;
    }
    const FVector Local=GetActorTransform().InverseTransformPosition(Player->GetActorLocation());
    if(Phase==WPhase::RetryApproach)
    {
        if(FMath::Abs(Local.X+160)<80 && Local.Y>=23 && Local.Y<155 && Local.Z<200 && Local.Z>85)StartNight(*Mode,*Player);
        return;
    }
    if(Phase==WPhase::Caught)
    {
        if(Age>=.94f)Restore(*Mode,*Player);
        return;
    }
    const bool Occupying=FMath::Abs(Local.X)<83 && Local.Y>-142 && Local.Y<32 && Local.Z>35 && Local.Z<190;
    switch(Phase)
    {
        case WPhase::Wait:
            SetOpening(*Mode,0);
            if(Age>=1.8f)NewResident(*Mode);
            break;
        case WPhase::Approaching:
            SetOpening(*Mode,0);MoveResident(*Mode,*Player,Dt);break;
        case WPhase::Opening:
            if(!bThrough && TouchesPlayer(Path[1],Path[1],*Player))
            {
                Catch(*Mode,*Player);return;
            }
            SetOpening(*Mode,Age/OpeningSeconds);
            if(OpeningAmount>=1.f)Change(WPhase::WalkingHome);
            break;
        case WPhase::WalkingHome:
            if(NextPoint>=4 && !Occupying)CloseWindow(*Mode,Dt);
            MoveResident(*Mode,*Player,Dt);
            break;
        case WPhase::Unlocking:
            if(!bThrough && TouchesPlayer(Path.Last(1),Path.Last(1),*Player))
            {
                Catch(*Mode,*Player);return;
            }
            if(Age>=.4f)
            {
                SetRoomDoor(*Mode,true);Change(WPhase::WalkingHome);
            }
            break;
        case WPhase::Inside:
            if(!Occupying)CloseWindow(*Mode,Dt);
            if(Age>=.7f && bRoomOpened)
            {
                SetRoomDoor(*Mode,false);Mode->QuestFlow->AddFact(TEXT("wed.window.home"));
                UE_LOG(LogTemp,Display,TEXT("KM_WED_RESIDENT_HOME count=%d"),Mode->QuestFlow->GetFact(TEXT("wed.window.home")));
            }
            if(Age>=1.5f && OpeningAmount<.01f)
                Change(WPhase::Wait);
            break;
        default:break;
    }
    if(bNightLit && Phase!=WPhase::Caught && !bThrough)CheckPass(*Mode,*Player);
}

AKMWednesdayWindowHandle::AKMWednesdayWindowHandle()
{
    Action=EKMEditableAction::Use;bRequiresTape=false;bOneShot=false;bHideInteractionMarker=true;
}

FString AKMWednesdayWindowHandle::EditablePrompt() const
{
    if(!Scene || !Scene->CanRattle())return {};
    const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    return Mode ? Mode->GetStoryText(TEXT("wed.window.use"),TEXT("F · 창문 밀어 보기")):FString();
}

bool AKMWednesdayWindowHandle::UseIndependently(AKMStoryMode* Mode)
{
    return Mode && Scene && Scene->Rattle(*Mode);
}

void AKMWednesdayWindowHandle::Tick(float Dt)
{
    Super::Tick(Dt);
    const bool Enabled=Scene && Scene->CanRattle();
    SetActorHiddenInGame(!Enabled);
    SetActorEnableCollision(Enabled);
}
