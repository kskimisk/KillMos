#include "KMWednesdayNoiseRoom.h"

#include "Animation/AnimSequence.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/AudioComponent.h"
#include "Components/CapsuleComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/TextureRenderTarget2D.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "KMQuestFlow.h"
#include "KMRuleEscape.h"
#include "KMSharedLayout.h"
#include "KMStoryCharacter.h"
#include "KMStoryActors.h"
#include "KMStoryEditableProp.h"
#include "KMStoryMessenger.h"
#include "KMStoryMode.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "ProceduralMeshComponent.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    const FVector RoomOrigin(120000,0,2000);
    const FVector RoomEntrance(-990,80,0);
    constexpr float Limit=2100.f;
    constexpr float NoiseStarts=1040.f;
    constexpr float DoorHeight=205.f;
    const FLinearColor Bezel(.026f,.023f,.018f);
    const FLinearColor ColdFloorEdge(.048f,.056f,.066f);
    const FLinearColor DarkAboveWalls(.016f,.022f,.03f);
    const FName DoorVisited(TEXT("wed.noise.visited"));
    const FName NightVisit(TEXT("wed.noise.ten"));
    const FName Inside(TEXT("wed.noise.inside"));
    const FName MonochromeFact(TEXT("wed.noise.monochrome"));
    const FName MonochromeMovesFact(TEXT("wed.noise.monochrome.moves"));
    // Erosion pacing (2026-12-01: slower build-up and softer touches than the first pass).
    constexpr float PassiveErosionPerSecond=.0045f;
    constexpr float MonochromeStepErosion=.09f;
    constexpr float MonochromeWalkErosionPerCm=.00036f;
    constexpr float TouchErosion=.17f;
    // Once erosion is full the whole view turns to noise but stays faintly readable for this long.
    constexpr float FullNoiseGrace=2.8f;
    constexpr float FullNoisePeak=1.32f;
    constexpr float SignalWarning=.62f;
    constexpr float StopTime=1.55f;
    constexpr float SafeDistance=360.f;
    constexpr float CeilingMonitorSize=16.f;
    const FVector CeilingMonitorPosition(460,0,850);
    const FVector CeilingGlassCenter(26,-3,4);
    constexpr float RoomExposureBias=.18f;
    constexpr float UnfoldSeconds=2.f;
    const FName HeadMount(TEXT("HeadMount"));
    // The rig's authored forward (-Y in Blender) imports along local +Y.
    constexpr float BodyFacingYaw=-90.f;

    USceneComponent* AddMount(AActor& Owner,USceneComponent& Parent,const FVector& At,const FRotator& Angle)
    {
        auto* Mount=NewObject<USceneComponent>(&Owner);
        Mount->SetupAttachment(&Parent);
        Mount->SetRelativeLocation(At);
        Mount->SetRelativeRotation(Angle);
        Mount->RegisterComponent();
        return Mount;
    }

    void Fade(AKMStoryCharacter& Player,float From,float To,float Seconds,bool bHold)
    {
        if(const auto* Controller=Cast<APlayerController>(Player.GetController()))
            if(auto* Camera=Controller->PlayerCameraManager.Get())
                Camera->StartCameraFade(From,To,Seconds,FLinearColor::Black,false,bHold);
    }
}

AKMWednesdayNoiseRoom::AKMWednesdayNoiseRoom()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Noise encounter")));
    // The corridor window follows the player's final camera for this frame.
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PostUpdateWork;
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> CorridorRef(TEXT("/Game/Story/Week41/Noise/M_NoiseCorridorWindow.M_NoiseCorridorWindow"));
    CorridorMaterial=CorridorRef.Get();
    static ConstructorHelpers::FObjectFinder<UStaticMesh> CubeRef(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneRef(TEXT("/Engine/BasicShapes/Plane.Plane"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereRef(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> FlatRef(TEXT("/Game/LuxuryHome/Meshes/SM_TV.SM_TV"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> VintageRef(TEXT("/Game/VintageApartment/Meshes/SM_TV.SM_TV"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> DesktopRef(TEXT("/Game/AmericanHouse/Meshes/Props/SM_Monitor.SM_Monitor"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> CRTRef(TEXT("/Game/Story/Week41/Noise/M_NoiseRoom.M_NoiseRoom"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> PostRef(TEXT("/Game/Story/Week41/Noise/M_NoiseEventSight.M_NoiseEventSight"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> ConcreteRef(TEXT("/Game/Story/Week41/Noise/M_NoiseConcrete.M_NoiseConcrete"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> LiveRef(TEXT("/Game/Story/Week41/Noise/M_NoiseProjectionLive.M_NoiseProjectionLive"));
    static ConstructorHelpers::FObjectFinderOptional<UMaterialInterface> BodyMaskRef(TEXT("/Game/Story/Week41/Noise/M_NoiseInfection.M_NoiseInfection"));
    for(const TCHAR* Name:{TEXT("Crawler"),TEXT("Strider"),TEXT("Wraith")})
    {
        const FString Folder=TEXT("/Game/Story/Week41/Noise/Variants/");
        ConstructorHelpers::FObjectFinder<USkeletalMesh> Mesh(*(Folder+TEXT("SK_")+Name));
        ConstructorHelpers::FObjectFinder<UAnimSequence> Animation(*(Folder+TEXT("A_")+Name));
        BodyMeshes.Add(Mesh.Object);
        Gaits.Add(Animation.Object);
    }
    static ConstructorHelpers::FObjectFinderOptional<USoundBase> DoorTVRef(TEXT("/Game/Story/Week41/Noise/A_WedDoorTV.A_WedDoorTV"));
    static ConstructorHelpers::FObjectFinderOptional<USoundBase> SwitchRef(TEXT("/Game/Story/Week41/Noise/A_WedTvSwitch.A_WedTvSwitch"));
    Cube=CubeRef.Object;Plane=PlaneRef.Object;Sphere=SphereRef.Object;
    FlatTelevision=FlatRef.Object;VintageTelevision=VintageRef.Object;DesktopMonitor=DesktopRef.Object;
    CRTMaterial=CRTRef.Get();NoiseMaterial=PostRef.Get();
    ConcreteMaterial=ConcreteRef.Get();
    LiveScreenMaterial=LiveRef.Get();
    InfectionMaterial=BodyMaskRef.Get();
    TVBehindDoor=DoorTVRef.Get();
    TVClick=SwitchRef.Get();
}

void AKMWednesdayNoiseRoom::Find203()
{
    for(TActorIterator<AKMStoryEditableProp> It(GetWorld());It;++It)
    {
        const auto* Binding=It->FindComponentByClass<UKMSharedPlacementComponent>();
        if(Binding && Binding->bDoorDimensions && Binding->SourceId==TEXT("Door.203") && Binding->IsResolved())
        {
            Door=*It;
            UE_LOG(LogTemp,Display,TEXT("KM_NOISE_DOOR %s origin=%s yaw=%.1f width=%.1f"),
                *Door->GetActorNameOrLabel(),*Door->GetActorLocation().ToCompactString(),Door->GetActorRotation().Yaw,Door->DoorWidth);
            return;
        }
    }
}

void AKMWednesdayNoiseRoom::Advance(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt)
{
    Age+=Dt;
    switch(Stage)
    {
        case EStage::Villa: UpdateVilla(Mode,Player,Dt); break;
        case EStage::Pull:
            Player.SetActorLocation(FMath::Lerp(PullStart,Portal->GetComponentLocation()-FVector(0,0,38),
                FMath::SmoothStep(0.f,.86f,Age)),false);
            if(Age>=.86f)EnterRoom(Mode,Player);
            break;
        case EStage::Room: UpdateRoom(Mode,Player,Dt); break;
        case EStage::Capture:
            if(Age>=.72f)RespawnAt203(Mode,Player);
            break;
        case EStage::Pour: UpdatePour(Mode,Player); break;
        case EStage::Return:
            if(Age>=.38f)LeaveRoom(Mode,Player);
            break;
        case EStage::VillaAgain: break;
    }
}

void AKMWednesdayNoiseRoom::UpdateVilla(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt)
{
    if(Player.CanControlStoryWorld() && !Player.IsPhoneVisible() &&
        !Mode.ActiveConversation.IsValid() && Mode.SubtitleUntil<=GetWorld()->GetTimeSeconds())
    {
        if(!bWorkIntroduced && Mode.QuestFlow->IsQuestActive(TEXT("wed.work.kit")))
        {
            bWorkIntroduced=true;
            Mode.SayStoryText(TEXT("wed.work.start.line"),TEXT("오늘은 공용 계단부터 보자. 밀대 챙기고."),3.1f);
        }
        else if(!bLogMentioned && Mode.QuestFlow->IsQuestActive(TEXT("wed.work.log")))
        {
            bLogMentioned=true;
            Mode.SayStoryText(TEXT("wed.work.log.line"),TEXT("잊기 전에 통화한 거 적어 두자."),2.4f);
        }
        else if(!bCleaningMentioned && Mode.QuestFlow->IsQuestActive(TEXT("wed.noise.day")))
        {
            bCleaningMentioned=true;
            Mode.SayStoryText(TEXT("wed.work.clean.line"),TEXT("이제 위층만 닦으면 끝이네."),2.4f);
        }
        else if(!bMopReturnMentioned && Mode.QuestFlow->IsQuestActive(TEXT("wed.work.return")))
        {
            bMopReturnMentioned=true;
            Mode.SayStoryText(TEXT("wed.work.return.line"),TEXT("됐고… 밀대는 301호에 넣어 놓자."),2.7f);
        }
        else if(!bNightReturnMentioned && Mode.QuestFlow->IsQuestActive(TEXT("wed.start")))
        {
            bNightReturnMentioned=true;
            FKMMessageState Appointment;
            if(Player.Messenger && Player.Messenger->GetMessageState(TEXT("wed.noise.sms"),Appointment))
            {
                if(Appointment.bRead)
                    Mode.SayStoryText(TEXT("wed.noise.return.line"),TEXT("열 시랬지. 내려가는 김에 들러 볼까."),2.9f);
                else
                    Mode.SayStoryText(TEXT("wed.noise.return.unread"),TEXT("아까 폰이 울렸는데. 무슨 문자였지?"),2.9f);
            }
        }
    }
    if(!Door)
    {
        if(Age<.3f)return;
        Age=0.f;
        Find203();
        if(!Door)return;
    }
    const bool bNight=Mode.QuestFlow->GetFact(TEXT("wed.work.returned"))>0;
    const bool bDayVisit=Mode.QuestFlow->IsQuestActive(TEXT("wed.noise.day"));
    const FVector DoorCenter=Door->GetActorTransform().TransformPosition({0,-Door->DoorWidth*.5f,DoorHeight*.55f});
    if(bDayVisit && !DoorTV && TVBehindDoor)
    {
        DoorTV=NewObject<UAudioComponent>(this);
        DoorTV->SetupAttachment(RootComponent);
        DoorTV->bAutoActivate=false;
        DoorTV->SetWorldLocation(DoorCenter+Door->GetActorForwardVector()*25.);
        DoorTV->SetSound(TVBehindDoor);
        DoorTV->SetVolumeMultiplier(.66f);
        DoorTV->bOverrideAttenuation=true;
        DoorTV->AttenuationOverrides.bAttenuate=true;
        DoorTV->AttenuationOverrides.bSpatialize=true;
        DoorTV->AttenuationOverrides.AttenuationShapeExtents=FVector(105.f,0,0);
        DoorTV->AttenuationOverrides.FalloffDistance=1020.f;
        DoorTV->RegisterComponent();
        DoorTV->Play();
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_DAY_TV_ON"));
    }
    if(!Player.Camera || !Player.CanAct() || Player.IsPhoneVisible() || Mode.ActiveConversation.IsValid())return;
    if(!bNight && !bDayVisit)return;
    const FVector Eye=Player.Camera->GetComponentLocation();
    const FVector ToDoor=DoorCenter-Eye;
    const double Distance=ToDoor.Size2D();
    if(bNight && Distance<460. && FMath::Abs(ToDoor.Z)<100. && Mode.QuestFlow->GetFact(NightVisit)==0)
    {
        Mode.QuestFlow->SetFact(NightVisit,1);
        Mode.QuestFlow->SetFact(TEXT("wed.clock"),22*60);
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_TEN clock=1320"));
    }
    const bool bFacing=Distance<175. && FMath::Abs(ToDoor.Z)<95. &&
        FVector::DotProduct(Player.Camera->GetForwardVector(),ToDoor.GetSafeNormal())>.79;
    FHitResult Hit;
    if(bFacing)
    {
        FCollisionQueryParams Query(SCENE_QUERY_STAT(NoiseRoomDoor),false,&Player);
        GetWorld()->LineTraceSingleByChannel(Hit,Eye,DoorCenter,ECC_Visibility,Query);
    }
    DoorLook=bFacing && (!Hit.bBlockingHit || Hit.GetActor()==Door) ? DoorLook+Dt:FMath::Min(DoorLook,0.f);
    if(DoorLook<.52f)return;
    DoorLook=0.f;
    if(bNight)
    {
        StartPull(Mode,Player);
        return;
    }
    Mode.PlayCue(TEXT("DoorKnock"),DoorCenter,.55f);
    if(DoorTV)
    {
        DoorTV->Stop();
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_DAY_TV_CUT"));
    }
    Mode.SayStoryText(TEXT("wed.noise.day.line"),TEXT("관리실인데요. TV 소리 조금만 줄여 주실래요?"),2.8f);
    Mode.QuestFlow->SetFact(DoorVisited,1);
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_DAY_VISIT"));
}

void AKMWednesdayNoiseRoom::StartPull(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    auto* Controller=Cast<APlayerController>(Player.GetController());
    if(!Controller || !Door || !CRTMaterial)return;
    const FVector Normal=Door->GetActorForwardVector();
    FVector Center=Door->GetActorTransform().TransformPosition({0,-Door->DoorWidth*.5f,DoorHeight*.5f});
    Center+=Normal*(FVector::DotProduct(Player.GetActorLocation()-Center,Normal)>0 ? 4.5:-4.5);
    if(!Portal)Portal=Part(*RootComponent,Plane,FVector::ZeroVector,{DoorHeight/100.f,Door->DoorWidth/100.f,1},5,FLinearColor::White);
    Portal->SetWorldLocation(Center);
    Portal->SetVisibility(true);
    Portal->SetWorldRotation(FRotationMatrix::MakeFromZX(Normal,FVector::UpVector).Rotator());
    Door->SetDoorOpen(false,true);
    BuildRoom();
    SetupHand(Player);
    PullStart=Player.GetActorLocation();
    PullAim=(Center-Player.Camera->GetComponentLocation()).Rotation();
    Controller->SetControlRotation(PullAim);
    Controller->SetIgnoreMoveInput(true);
    Controller->SetIgnoreLookInput(true);
    Player.GetCharacterMovement()->StopMovementImmediately();
    Fade(Player,0,1,.86f,true);
    Mode.PlayCue(TEXT("DoorLatch"),Center,.75f);
    Stage=EStage::Pull;
    Age=0.f;
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_PULL clock=%d center=%s"),
        Mode.QuestFlow->GetFact(TEXT("wed.clock")),*Center.ToCompactString());
}

void AKMWednesdayNoiseRoom::EnterRoom(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    if(auto* Controller=Cast<APlayerController>(Player.GetController()))
    {
        Controller->SetIgnoreMoveInput(false);
        Controller->SetIgnoreLookInput(false);
    }
    Mode.QuestFlow->SetFact(Inside,1);
    ViewingPlayer=&Player;
    Mode.QuestFlow->AddFact(TEXT("wed.noise.entries"));
    if(Room)Room->SetVisibility(true,true);
    if(Post)Post->BlendWeight=1.f;
    ResetRoom(Player);
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_ENTER monitors=%d"),Stalkers.Num());
}

UStaticMeshComponent* AKMWednesdayNoiseRoom::Part(USceneComponent& Parent,UStaticMesh* Mesh,const FVector& At,
    const FVector& Scale,int32 Pattern,const FLinearColor& Tint,int32 Seed)
{
    auto* Component=NewObject<UStaticMeshComponent>(this);
    Component->SetupAttachment(&Parent);
    Component->SetRelativeLocation(At);
    Component->SetRelativeScale3D(Scale);
    Component->SetStaticMesh(Mesh);
    Component->SetGenerateOverlapEvents(false);
    Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Component->SetCastShadow(false);
    Component->RegisterComponent();
    if(auto* Instance=Component->CreateDynamicMaterialInstance(0,CRTMaterial))
    {
        Instance->SetScalarParameterValue(TEXT("Pattern"),Pattern);
        Instance->SetScalarParameterValue(TEXT("Seed"),Seed);
        Instance->SetVectorParameterValue(TEXT("Tint"),Tint);
    }
    return Component;
}

USceneComponent* AKMWednesdayNoiseRoom::Monitor(const FVector& At,const FRotator& Rotation,float Size,int32 Pattern,int32 Seed,
    UStaticMeshComponent** OutGlass,int32 BodyStyle)
{
    auto* Mount=AddMount(*this,*Room,At,Rotation);
    Mount->SetRelativeScale3D(FVector(Size));
    const int32 Style=BodyStyle==INDEX_NONE ? (Seed%8<5 ? 0:Seed%8<7 ? 1:2):BodyStyle;
    const bool bCeiling=Style==3;
    UStaticMesh* Mesh=Style==0 ? VintageTelevision.Get():Style==1 ? DesktopMonitor.Get():FlatTelevision.Get();
    if(!Mesh)return Mount;

    // The display positions and sizes were measured on the source meshes, in centimetres.
    const FRotator AssetFacing(0,Style==0 ? -90.:Style==1 ? 0.:180.,0);
    const FVector Glass=Style==0 ? FVector(-6.09,21.25,28.75):FVector(-.16,9.66,45.10);
    const FVector2D ActiveArea=Style==0 ? FVector2D(49.,39.):FVector2D(165.0,91.55);
    const double AssetScale=Style==0 ? 1.:Style==1 ? 1.42:(bCeiling ? 70.:68.)/ActiveArea.X;
    const FVector MeshOffset=bCeiling ? CeilingGlassCenter-AssetFacing.RotateVector(Glass*AssetScale):
        -AssetFacing.RotateVector(Mesh->GetBounds().Origin*AssetScale);
    auto* Housing=NewObject<UStaticMeshComponent>(this);
    Housing->SetupAttachment(Mount);
    Housing->SetStaticMesh(Mesh);
    Housing->SetRelativeLocation(MeshOffset);
    Housing->SetRelativeRotation(AssetFacing);
    Housing->SetRelativeScale3D(FVector(AssetScale));
    Housing->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Housing->SetCanEverAffectNavigation(false);
    Housing->SetCastShadow(false);
    Housing->RegisterComponent();

    const FLinearColor SignalTint(.73f,.78f,.86f);
    if(Style==1)
    {
        const int32 DisplaySlot=Housing->GetMaterialIndex(TEXT("Tv display"));
        if(Pattern>=0 && DisplaySlot!=INDEX_NONE)
            if(auto* Signal=Housing->CreateDynamicMaterialInstance(DisplaySlot,CRTMaterial))
            {
                Signal->SetScalarParameterValue(TEXT("Pattern"),Pattern);
                Signal->SetScalarParameterValue(TEXT("Seed"),Seed);
                Signal->SetVectorParameterValue(TEXT("Tint"),SignalTint);
            }
    }
    else if(Pattern>=0 || OutGlass)
    {
        // The original mesh supplies the housing and glass. This layer only places the moving image on it.
        auto* Screen=Part(*Mount,Plane,MeshOffset+AssetFacing.RotateVector(Glass*AssetScale),
            {ActiveArea.X*AssetScale/100.,ActiveArea.Y*AssetScale/100.,1},Pattern,SignalTint,Seed);
        Screen->SetRelativeRotation(FRotationMatrix::MakeFromXY(FVector::RightVector,FVector::UpVector).Rotator());
        if(OutGlass)*OutGlass=Screen;
    }
    return Mount;
}

void AKMWednesdayNoiseRoom::BuildRoom()
{
    if(Room)return;
    Room=AddMount(*this,*RootComponent,FVector::ZeroVector,FRotator::ZeroRotator);
    Room->SetWorldLocation(RoomOrigin);
    Part(*Room,Sphere,FVector::ZeroVector,FVector(124),6,DarkAboveWalls);
    Part(*Room,Plane,{0,0,1},{49,49,1},4,ColdFloorEdge);
    Part(*Room,Cube,{0,0,1410},{47,47,.65},8,DarkAboveWalls);
    for(double Y:{-1180.,1140.})
        Part(*Room,Cube,{0,Y,1325},{47,1.28,1.35},8,DarkAboveWalls);
    auto* Base=Part(*Room,Cube,{0,0,-26},{49,49,.5},6,ColdFloorEdge);
    Base->SetCollisionProfileName(TEXT("BlockAll"));
    Base->SetVisibility(false);
    constexpr int32 WallCount=16;
    constexpr double WallHeight=1380.;
    constexpr double InnerWall=Limit+40.;
    constexpr double Thickness=34.;
    const double WallWidth=(InnerWall+Thickness)*2.*FMath::Tan(PI/WallCount)+5.;
    for(int32 Index=0;Index<WallCount;++Index)
    {
        const FRotator Facing(0,Index*360./WallCount,0);
        const FVector At=Facing.Vector()*(InnerWall+Thickness*.5)+FVector(0,0,WallHeight*.5);
        auto* Wall=Part(*Room,Cube,At,{Thickness/100.,WallWidth/100.,WallHeight/100.},8,ColdFloorEdge);
        Wall->SetRelativeRotation(Facing);
        Wall->SetCollisionProfileName(TEXT("BlockAll"));
        if(ConcreteMaterial)Wall->SetMaterial(0,ConcreteMaterial);
    }
    const FVector DisplayLights[]={{-950,-440,365},{65,435,435},{980,-680,460}};
    for(const FVector& At:DisplayLights)
    {
        auto* Light=NewObject<UPointLightComponent>(this);
        Light->SetupAttachment(Room);
        Light->SetRelativeLocation(At);
        Light->SetLightColor(FLinearColor(.48f,.61f,.82f));
        Light->SetIntensity(30000.f);
        Light->SetAttenuationRadius(1650.f);
        Light->SetCastShadows(false);
        Light->RegisterComponent();
    }
    const double Sectors[]={0.,45.,-45.,90.,-90.};
    for(int32 Index=0;Index<UE_ARRAY_COUNT(Sectors);++Index)
    {
        const FRotator Angle(0,Sectors[Index],0);
        const FVector Out=Angle.Vector();
        const FVector Side=Angle.RotateVector(FVector::RightVector);
        auto* Blocker=Part(*Room,Cube,Out*2025.+FVector(0,0,95),{2.35,6.68,1.92},8,Bezel);
        Blocker->SetRelativeRotation(Angle);
        Blocker->SetCollisionProfileName(TEXT("BlockAll"));
        Blocker->SetVisibility(false);
        for(int32 Box=0;Box<7;++Box)
        {
            const FVector At=Out*(1925.+(Box%2)*19.)+Side*((Box-3)*106.)+FVector(0,0,36.);
            const double Yaw=Angle.Yaw+180.+(Box-3)*7.;
            const bool bStacked=Box!=1 && Box!=5;
            Monitor(At,{0,Yaw,0},1.25f,Box%3==1 ? -1:(Box+Index)%4,61+Box,nullptr,bStacked ? 0:1);
            if(Box!=1 && Box!=5)Monitor(At+Side*9.+FVector(0,0,65.),{0,Yaw-8.,4.},1.13f,
                Box%3==2 ? (Box+2)%4:-1,68+Box,nullptr,0);
            if(Box==2 || Box==3)Monitor(At-Side*5.+FVector(0,0,119.),{0,Yaw+6.,-5.},.90f,Box%2,78+Box,nullptr,0);
        }
    }
    const FVector Stacks[]={{-250,-85,0},{575,335,0},{250,-650,0},{-615,660,0}};
    struct FTVPlacement
    {
        FVector Position;
        float Size;
        float Yaw;
        float Roll;
        int32 Pattern;
    };
    const FTVPlacement StackLayout[]={
        {{-24,-121,35},1.27f,-13,0,0},{{-20,-32,40},1.45f,4,0,1},{{-17,59,34},1.22f,16,0,2},
        {{51,-85,30},1.08f,67,0,-1},{{47,33,35},1.25f,-153,0,3},
        {{-20,-40,106},1.13f,13,3,2},{{-18,48,94},1.09f,-12,-7,3},
        {{-16,-9,160},.88f,19,5,-1},{{-16,-13,201},.70f,-20,-7,0},
        {{-9,149,25},.90f,-37,0,-1},{{-25,-189,24},.87f,34,0,3},
        {{57,112,91},.96f,71,6,2},
    };
    for(int32 I=0;I<UE_ARRAY_COUNT(Stacks);++I)
    {
        const FVector& Anchor=Stacks[I];
        Piles.Add(Anchor);
        const bool bMain=I==0;
        auto* Block=Part(*Room,Cube,Anchor+FVector(0,0,85),{bMain ? 1.38:1.00,bMain ? 3.25:2.24,1.72},8,Bezel);
        Block->SetCollisionProfileName(TEXT("BlockAll"));
        Block->SetVisibility(false);
        const double Rows[]={166,227,123,197};
        const FRotator Row(0,Rows[I],0);
        Block->SetRelativeRotation(Row);
        const int32 Count=bMain ? UE_ARRAY_COUNT(StackLayout):I==1 ? 8:I==2 ? 6:7;
        const double Scale=bMain ? 1.:I==2 ? .69:.82;
        for(int32 J=0;J<Count;++J)
        {
            const auto& TV=StackLayout[J];
            const FVector At=Anchor+Row.RotateVector(TV.Position*Scale);
            const FRotator Turn(0,Row.Yaw+TV.Yaw,TV.Roll);
            const int32 Style=J==10 ? 1:0;
            Monitor(At,Turn,TV.Size*Scale,TV.Pattern,I*14+J,nullptr,Style);
        }
    }
    const FVector LooseCases[]={{-590,-290,30},{-350,408,29},{880,450,30},{580,-240,30},{-1610,470,32},{1320,720,32}};
    for(int32 Index=0;Index<UE_ARRAY_COUNT(LooseCases);++Index)
    {
        const FVector At=LooseCases[Index];
        Monitor(At,FRotator(0,132+Index*47,Index%2==0 ? 4:-7),1.06f,
            Index%2==0 ? -1:3,93+Index);
        auto* Block=Part(*Room,Cube,At,{.55,.72,.54},8,Bezel);
        Block->SetRelativeRotation({0,132.+Index*47,0});
        Block->SetCollisionProfileName(TEXT("BlockAll"));
        Block->SetVisibility(false);
    }
    const FVector Resting[]={{-490,190,0},{-425,-560,0},{365,560,0},{710,-320,0},{1100,595,0}};
    for(int32 Index=0;Index<UE_ARRAY_COUNT(Resting);++Index)
    {
        FKMNoiseMonitor& Stalker=Stalkers.AddDefaulted_GetRef();
        Stalker.Rest=Resting[Index];
        Stalker.WakeTime=2.3f+Index*.95f;
        Stalker.Heading=(RoomEntrance-Stalker.Rest).Rotation().Yaw;
        const int32 Style=Index%3;
        const int32 Patterns[]={0,3,1};
        // Match the authored shoulder/hip span. The stock models have different shop-floor dimensions.
        const float HeadSizes[]={.71f,1.f,1.29f};
        const float HalfHeights[]={27.76f,26.60f,18.93f};
        Stalker.FloorHeight=HalfHeights[Style]*HeadSizes[Style];
        Stalker.StrideYaw=Style==1 ? -48.f : 0.f;
        Stalker.Cabinet=Monitor(Stalker.Rest+FVector(0,0,Stalker.FloorHeight),FRotator(0,Stalker.Heading,0),
            HeadSizes[Style],Patterns[Style],30+Index,nullptr,Style);
        Stalker.Gait=Gaits[Style];
        if(BodyMeshes[Style] && Stalker.Gait)
        {
            auto* Body=NewObject<USkeletalMeshComponent>(this);
            Body->SetupAttachment(Room);
            Body->SetRelativeLocation(Stalker.Rest);
            Body->SetRelativeRotation({0,Stalker.Heading+BodyFacingYaw,0});
            Body->SetSkeletalMesh(BodyMeshes[Style]);
            Body->SetCollisionEnabled(ECollisionEnabled::NoCollision);
            Body->SetCanEverAffectNavigation(false);
            Body->VisibilityBasedAnimTickOption=EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
            Body->SetVisibility(false);
            Body->RegisterComponent();
            Body->RefreshBoneTransforms();
            if(!ensureMsgf(Body->DoesSocketExist(HeadMount),TEXT("Missing HeadMount: %s"),*GetNameSafe(BodyMeshes[Style])))continue;
            const FVector MountPoint=Body->GetSocketTransform(HeadMount,RTS_Component).GetTranslation();
            Stalker.RestHeightRatio=Stalker.FloorHeight/FMath::Max(1.,MountPoint.Z);
            Stalker.Body=Body;
            Stalker.Cabinet->AttachToComponent(Body,FAttachmentTransformRules::KeepWorldTransform,HeadMount);
            Stalker.Cabinet->SetRelativeLocation(FVector::ZeroVector);
            Stalker.Cabinet->SetAbsolute(false,false,true);
            Stalker.Cabinet->SetWorldScale3D(FVector(HeadSizes[Style]));
            UE_LOG(LogTemp,Display,TEXT("KM_NOISE_BODY mesh=%s gait=%s mount=%s caseWidthScale=%.2f"),
                *GetNameSafe(BodyMeshes[Style]),*GetNameSafe(Stalker.Gait),*MountPoint.ToCompactString(),HeadSizes[Style]);
        }
    }
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_SHELLS variants=3 monitors=%d"),Stalkers.Num());
    UStaticMeshComponent* Glass=nullptr;
    CeilingMonitor=Monitor(CeilingMonitorPosition,FRotator::ZeroRotator,CeilingMonitorSize,2,50,&Glass,3);
    CeilingGlass=Glass;
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_PURCHASED_DISPLAYS flat=%s crt=%s desktop=%s"),
        *GetPathNameSafe(FlatTelevision.Get()),*GetPathNameSafe(VintageTelevision.Get()),*GetPathNameSafe(DesktopMonitor.Get()));
    SetupLiveMonitor();
    SetupProjectedDoor();
    Post=NewObject<UPostProcessComponent>(this);
    Post->SetupAttachment(Room);
    Post->bUnbound=true;
    Post->Priority=200.f;
    Post->BlendWeight=0.f;
    Post->Settings.bOverride_AutoExposureMethod=true;
    Post->Settings.AutoExposureMethod=AEM_Manual;
    Post->Settings.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    Post->Settings.AutoExposureApplyPhysicalCameraExposure=false;
    Post->Settings.bOverride_AutoExposureBias=true;
    Post->Settings.AutoExposureBias=RoomExposureBias;
    Post->Settings.bOverride_VignetteIntensity=true;
    Post->Settings.VignetteIntensity=.36f;
    Post->RegisterComponent();
    if(NoiseMaterial)
    {
        Noise=UMaterialInstanceDynamic::Create(NoiseMaterial,this);
        Post->AddOrUpdateBlendable(Noise,1.f);
    }
    Post->BlendWeight=1.f;
}

void AKMWednesdayNoiseRoom::ResetRoom(AKMStoryCharacter& Player)
{
    Player.GetCharacterMovement()->StopMovementImmediately();
    Player.SetActorLocation(RoomOrigin+RoomEntrance+FVector(0,0,Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight()+3),
        false,nullptr,ETeleportType::TeleportPhysics);
    if(auto* Controller=Cast<APlayerController>(Player.GetController()))Controller->SetControlRotation({7,0,0});
    for(auto& Stalker:Stalkers)
    {
        Stalker.RiseAge=-1.f;
        Stalker.RushUntil=0.f;
        Stalker.bTouching=false;
        Stalker.Heading=(RoomEntrance-Stalker.Rest).Rotation().Yaw;
        if(Stalker.Body)
        {
            Stalker.Body->PlayAnimation(Stalker.Gait,true);
            Stalker.Body->SetPosition(0.f,false);
            Stalker.Body->bPauseAnims=true;
            Stalker.Body->SetVisibility(false);
            Stalker.Body->SetRelativeLocation(Stalker.Rest);
            Stalker.Body->SetRelativeRotation({0,Stalker.Heading+BodyFacingYaw,0});
            Stalker.Body->SetRelativeScale3D({.12,.12,Stalker.RestHeightRatio});
        }
    }
    Picture=EPicture::Color;
    PictureAge=0.f;
    Infection=0.f;
    FullNoiseAge=-1.f;
    Blackouts=0;
    HandShows=0;
    MonochromeMoves=0;
    ContactCooldown=0.f;
    StillAge=0.f;
    StepQuiet=0.f;
    bEyesOnMonitor=false;
    BroadcastAim=FVector2D::ZeroVector;
    CaptureWalkPhase=0.f;
    bMovedThisBlackout=false;
    bMovingInMonochrome=false;
    bLookingDuringMonochrome=false;
    PreviousFeet=Player.GetActorLocation();
    PreviousEscapePosition=PreviousFeet-RoomOrigin;
    if(EscapeDoor)EscapeDoor->SetDoorOpen(false,true);
    FinishHand();
    if(Noise)
    {
        Noise->SetScalarParameterValue(TEXT("Strength"),0.f);
        Noise->SetScalarParameterValue(TEXT("Monochrome"),0.f);
        Noise->SetScalarParameterValue(TEXT("Infection"),0.f);
    }
    SignalBucket=-1.f;
    AlignmentTime=0.f;
    if(LiveScreen)
    {
        LiveScreen->SetScalarParameterValue(TEXT("Signal"),0.f);
    }
    Fade(Player,1,0,.42f,false);
    Stage=EStage::Room;
    Age=0.f;
}

void AKMWednesdayNoiseRoom::UpdateRoom(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt)
{
    FVector Relative=Player.GetActorLocation()-RoomOrigin;
    const double Distance=Relative.Size2D();
    if(Distance>Limit)
    {
        const FVector Boundary=Relative.GetSafeNormal2D()*Limit;
        Relative.X=Boundary.X;Relative.Y=Boundary.Y;
        Player.SetActorLocation(RoomOrigin+Relative,false);
    }
    const float Strength=FMath::SmoothStep(NoiseStarts,Limit,static_cast<float>(Distance));
    if(Noise)Noise->SetScalarParameterValue(TEXT("Strength"),Strength);
    const float Bucket=Strength>.99f ? 2.f:Strength>.1f ? 1.f:0.f;
    if(Bucket!=SignalBucket)
    {
        SignalBucket=Bucket;
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_SIGNAL strength=%.3f distance=%.1f band=%.0f"),Strength,Distance,Bucket);
    }
    UpdatePicture(Mode,Player,Dt);
    if(CheckStalkers(Mode,Player,Relative,Dt))return;
    UpdateInfection(Mode,Player,Dt);
    UpdateMonitor(Mode,Player,Dt);
    if(!bWaterHintShown && Player.HasWaterBucket() && !Player.IsPhoneVisible() &&
       Player.CanControlStoryWorld() && AimingAtCeilingTV(Player,1750.))
    {
        bWaterHintShown=true;
        WaterPromptAt=GetWorld()->GetTimeSeconds()+2.1;
        Mode.SayStoryText(TEXT("wed.noise.water.hint"),TEXT("혹시 저것들도 물을 뿌리면 고장나나?"),2.1f);
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_WATER_HINT"));
    }
    if(CrossedEscapeDoor(Relative))
        StartReturn(Player);
}

bool AKMWednesdayNoiseRoom::AimingAtCeilingTV(const AKMStoryCharacter& Player,double HorizontalRange) const
{
    if(!Player.Camera || !CeilingGlass)return false;
    const FVector Eye=Player.Camera->GetComponentLocation();
    const FVector ToScreen=CeilingGlass->GetComponentLocation()-Eye;
    return ToScreen.Size2D()<=HorizontalRange &&
        FVector::DotProduct(Player.Camera->GetForwardVector(),ToScreen.GetSafeNormal())>.95;
}

bool AKMWednesdayNoiseRoom::CanPourWater(const AKMStoryCharacter& Player) const
{
    return Stage==EStage::Room && bWaterHintShown && GetWorld()->GetTimeSeconds()>=WaterPromptAt &&
        Player.HasEquippedWaterBucket() && !Player.IsPhoneVisible() &&
        Player.CanControlStoryWorld() && AimingAtCeilingTV(Player,480.);
}

bool AKMWednesdayNoiseRoom::TryPourWater(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    if(!CanPourWater(Player))return false;
    auto* Controller=Cast<APlayerController>(Player.GetController());
    if(!Controller)return false;
    Controller->SetIgnoreMoveInput(true);
    Controller->SetIgnoreLookInput(true);
    Player.GetCharacterMovement()->StopMovementImmediately();
    Mode.QuestFlow->SetFact(TEXT("wed.bucket.poured"),1);
    Stage=EStage::Pour;
    Age=0.f;
    PourOrigin=Player.Camera->GetComponentLocation()+Player.Camera->GetForwardVector()*53.+
        Player.Camera->GetRightVector()*14.;
    for(int32 Index=0;Index<20;++Index)
    {
        auto* Drop=Part(*Room,Sphere,FVector::ZeroVector,{.035,.035,.10},8,FLinearColor(.27f,.39f,.45f));
        Drop->SetWorldLocation(PourOrigin);
        Drop->SetVisibility(false);
        WaterDrops.Add(Drop);
    }
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_WATER_POURED"));
    return true;
}

void AKMWednesdayNoiseRoom::UpdatePour(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    Player.PoseHeldBucket(FMath::SmoothStep(0.f,.24f,Age)*(1.f-FMath::SmoothStep(.49f,.75f,Age)));
    const FVector Target=CeilingGlass->GetComponentLocation();
    for(int32 Index=0;Index<WaterDrops.Num();++Index)
    {
        auto* Drop=WaterDrops[Index].Get();
        const float Flight=(Age-.12f-.009f*Index)/.35f;
        Drop->SetVisibility(Flight>=0.f && Flight<=1.f);
        if(Flight<0.f || Flight>1.f)continue;
        const float Spread=FMath::Sin(PI*Flight);
        Drop->SetWorldLocation(FMath::Lerp(PourOrigin,Target,Flight)+
            FVector(FMath::Sin(Index*1.8f)*45.f,FMath::Cos(Index*2.f)*38.f,36.f)*Spread);
        Drop->SetWorldRotation((Target-PourOrigin).Rotation()+FRotator(90,0,0));
    }
    if(Age>=.57f && CeilingGlass->IsVisible())
    {
        CeilingGlass->SetVisibility(false);
        if(TVClick)UGameplayStatics::PlaySound2D(this,TVClick,.9f,.8f);
        if(Post)Post->BlendWeight=0.f;
    }
    if(Age<.80f)return;
    for(auto& Drop:WaterDrops)Drop->DestroyComponent();
    WaterDrops.Reset();
    Player.PoseHeldBucket(0.f);
    // Movement is already locked by the pour. The ordinary return releases it once.
    Fade(Player,0,1,.34f,true);
    Stage=EStage::Return;
    Age=0.f;
}

void AKMWednesdayNoiseRoom::StartReturn(AKMStoryCharacter& Player)
{
    if(auto* Controller=Cast<APlayerController>(Player.GetController()))
    {
        Controller->SetIgnoreMoveInput(true);
        Controller->SetIgnoreLookInput(true);
    }
    Player.GetCharacterMovement()->StopMovementImmediately();
    Fade(Player,0,1,.34f,true);
    Stage=EStage::Return;
    Age=0.f;
}

void AKMWednesdayNoiseRoom::UpdatePicture(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt)
{
    PictureAge+=Dt;
    const FVector Feet=Player.GetActorLocation();
    const double Stepped=FVector::Dist2D(Feet,PreviousFeet);
    PreviousFeet=Feet;
    if(Picture==EPicture::Color)
    {
        const bool bFirst=Blackouts==0 && Age>=4.48f;
        const bool bSecond=Blackouts==1 && PictureAge>=2.2f && bEyesOnMonitor && !EscapeDoor;
        if(bFirst || bSecond)
        {
            Picture=EPicture::Warning;
            PictureAge=0.f;
            if(TVClick)UGameplayStatics::PlaySound2D(this,TVClick,.72f);
            if(LiveScreen)LiveScreen->SetScalarParameterValue(TEXT("Signal"),1.f);
            UE_LOG(LogTemp,Display,TEXT("KM_NOISE_MONO_WARNING number=%d"),Blackouts+1);
        }
        return;
    }
    if(Picture==EPicture::Warning)
    {
        if(PictureAge<SignalWarning)return;
        Picture=EPicture::Monochrome;
        PictureAge=0.f;
        StepQuiet=0.f;
        bMovedThisBlackout=false;
        bMovingInMonochrome=false;
        bLookingDuringMonochrome=false;
        MonochromeStartedAim=Player.Camera ? Player.Camera->GetComponentRotation():FRotator::ZeroRotator;
        ++Blackouts;
        for(auto& Stalker:Stalkers)if(Stalker.Body)Stalker.Body->bPauseAnims=true;
        if(Noise)Noise->SetScalarParameterValue(TEXT("Monochrome"),1.f);
        if(LiveScreen)LiveScreen->SetScalarParameterValue(TEXT("Signal"),0.f);
        Mode.QuestFlow->SetFact(MonochromeFact,1);
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_MONO_START number=%d"),Blackouts);
        return;
    }
    if(PictureAge>=StopTime)
    {
        Picture=EPicture::Color;
        PictureAge=0.f;
        Mode.QuestFlow->SetFact(MonochromeFact,0);
        if(Noise)Noise->SetScalarParameterValue(TEXT("Monochrome"),0.f);
        if(TVClick)UGameplayStatics::PlaySound2D(this,TVClick,.36f,1.17f);
        FKMNoiseMonitor* Nearest=nullptr;
        double NearestDistance=TNumericLimits<double>::Max();
        for(auto& Stalker:Stalkers)
        {
            if(!Stalker.Body)continue;
            Stalker.Body->bPauseAnims=Stalker.RiseAge<0.f;
            if(!bMovedThisBlackout || Stalker.RiseAge<UnfoldSeconds)continue;
            const double Distance=FVector::DistSquared2D(Stalker.Body->GetComponentLocation(),Feet);
            if(Distance<NearestDistance){Nearest=&Stalker;NearestDistance=Distance;}
        }
        if(Nearest)Nearest->RushUntil=Age+.72f;
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_MONO_END number=%d moved=%d rush=%d"),
            Blackouts,bMovedThisBlackout,Nearest!=nullptr);
        return;
    }
    if(Stepped>FMath::Max(.075,Dt*4.))
    {
        StepQuiet=0.f;
        if(!bMovingInMonochrome)
        {
            bMovingInMonochrome=true;
            bMovedThisBlackout=true;
            Mode.QuestFlow->SetFact(MonochromeMovesFact,++MonochromeMoves);
            AddInfection(Mode,MonochromeStepErosion,TEXT("black-and-white step"));
        }
        Infection=FMath::Min(1.f,Infection+static_cast<float>(Stepped)*MonochromeWalkErosionPerCm);
    }
    else if((StepQuiet+=Dt)>.16f)bMovingInMonochrome=false;
    const FRotator LookChange=Player.Camera ?
        (Player.Camera->GetComponentRotation()-MonochromeStartedAim).GetNormalized():FRotator::ZeroRotator;
    if(!bLookingDuringMonochrome && FMath::Square(LookChange.Yaw)+FMath::Square(LookChange.Pitch)>2.25)
    {
        bLookingDuringMonochrome=true;
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_MONO_LOOK steps=%d"),MonochromeMoves);
    }
}

bool AKMWednesdayNoiseRoom::CheckStalkers(AKMStoryMode& Mode,AKMStoryCharacter& Player,const FVector& Relative,float Dt)
{
    ContactCooldown=FMath::Max(ContactCooldown-Dt,0.f);
    for(auto& Stalker:Stalkers)
    {
        if(Age<Stalker.WakeTime || !Stalker.Body)continue;
        if(Picture!=EPicture::Monochrome)UpdateStalker(Stalker,Relative,Dt);
        if(Stalker.RiseAge<UnfoldSeconds)continue;
        const double Distance=FVector::DistSquared2D(Stalker.Body->GetRelativeLocation(),Relative);
        if(Distance>FMath::Square(87.))Stalker.bTouching=false;
        if(!Stalker.bTouching && Distance<FMath::Square(64.) && ContactCooldown<=0.f)
        {
            Stalker.bTouching=true;
            ContactCooldown=1.f;
            AddInfection(Mode,TouchErosion,TEXT("monitor touch"));
        }
    }
    if(Infection<1.f)return false;
    if(FullNoiseAge<0.f)
    {
        FullNoiseAge=0.f;
        FinishHand();
        if(TVClick)UGameplayStatics::PlaySound2D(this,TVClick,.9f,.72f);
        Mode.QuestFlow->AddFact(TEXT("wed.noise.full"));
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_FULL grace=%.2f"),FullNoiseGrace);
    }
    FullNoiseAge+=Dt;
    if(FullNoiseAge<FullNoiseGrace)return false;
    Stage=EStage::Capture;
    Age=0.f;
    Fade(Player,0,1,.28f,true);
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_CAPTURE infection=1"));
    return true;
}

void AKMWednesdayNoiseRoom::AddInfection(AKMStoryMode& Mode,float Amount,const TCHAR* Source)
{
    Infection=FMath::Min(1.f,Infection+Amount);
    Mode.QuestFlow->SetFact(TEXT("wed.noise.infection.events"),
        Mode.QuestFlow->GetFact(TEXT("wed.noise.infection.events"))+1);
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_INFECTION reason=%s level=%.3f"),Source,Infection);
}

void AKMWednesdayNoiseRoom::UpdateInfection(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt)
{
    if(Infection<.70f)Infection=FMath::Min(.70f,Infection+PassiveErosionPerSecond*Dt);
    // Past 1.0 the material's erosion front leaves the screen, so the whole view is grain mixed with the room.
    const float Shown=FullNoiseAge<0.f ? Infection:
        FMath::Lerp(1.f,FullNoisePeak,FMath::SmoothStep(0.f,FullNoiseGrace*.45f,FullNoiseAge));
    if(Noise)Noise->SetScalarParameterValue(TEXT("Infection"),Shown);
    if(FullNoiseAge>=0.f)return;
    for(int32 Index=0;Index<CaptureBodyMaterials.Num();++Index)
    {
        if(auto* Material=CaptureBodyMaterials[Index].Get())
        {
            const float Begins=Index==0 ? .58f:Index==1 ? .38f:.15f;
            Material->SetScalarParameterValue(TEXT("Progress"),FMath::SmoothStep(Begins,.98f,Infection));
        }
    }
    const bool bStanding=Player.GetVelocity().SizeSquared2D()<FMath::Square(34.) && !Player.IsPhoneVisible();
    StillAge=bStanding ? StillAge+Dt:0.f;
    if(HandAge>=0.f)
    {
        HandAge+=Dt;
        if(HandAge>=1.78f){FinishHand();return;}
        const float Raise=FMath::SmoothStep(0.f,.36f,HandAge)*(1.f-FMath::SmoothStep(1.23f,1.78f,HandAge));
        Hand->SetRelativeLocation({53,-23,FMath::Lerp(-48.f,-29.f,Raise)});
        Hand->SetRelativeRotation({-8.f+Raise*14.f,0,-7.f*Raise});
        HandMaterial->SetScalarParameterValue(TEXT("Progress"),FMath::Max(.32f,Infection));
        return;
    }
    if(!Hand || !HandMaterial || !bStanding || StillAge<.35f || Picture!=EPicture::Color || HandShows>=2 ||
        Infection<(HandShows==0 ? .19f:.48f))return;
    for(const auto& Stalker:Stalkers)
    {
        if(Stalker.Body && Stalker.RiseAge>=0.f &&
            FVector::DistSquared2D(Stalker.Body->GetComponentLocation(),Player.GetActorLocation())<
            FMath::Square(Age<Stalker.RushUntil ? SafeDistance+85.f:SafeDistance))
            return;
    }
    Hand->SetVisibility(true);
    HandAge=0.f;
    if(HandShows++==0)Mode.SayStoryText(TEXT("wed.noise.hand.line"),TEXT("손이… 잘 안 느껴져."),1.78f);
    Mode.QuestFlow->SetFact(TEXT("wed.noise.hand.shown"),HandShows);
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_HAND show=%d level=%.3f"),HandShows,Infection);
}

void AKMWednesdayNoiseRoom::FinishHand()
{
    HandAge=-1.f;
    if(Hand)Hand->SetVisibility(false);
}

void AKMWednesdayNoiseRoom::SetupHand(AKMStoryCharacter& Player)
{
    if(Hand || !Player.Camera || !InfectionMaterial)return;
    Hand=NewObject<UProceduralMeshComponent>(this);
    Hand->SetupAttachment(Player.Camera);
    Hand->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Hand->SetCastShadow(false);
    Hand->SetVisibility(false);
    Hand->RegisterComponent();
    TArray<FVector> V,N;
    TArray<int32> Indices;
    TArray<FVector2D> UV;
    const auto Form=[&](const FVector& At,const FVector& Radius,const FRotator& Angle)
    {
        constexpr int32 Rings=10, Sides=14;
        const int32 Start=V.Num();
        for(int32 Ring=0;Ring<=Rings;++Ring)
        {
            const double Pitch=PI*Ring/Rings;
            for(int32 Side=0;Side<=Sides;++Side)
            {
                const double Turn=2.*PI*Side/Sides;
                const FVector Unit(FMath::Sin(Pitch)*FMath::Cos(Turn),FMath::Sin(Pitch)*FMath::Sin(Turn),FMath::Cos(Pitch));
                const FVector Point=At+Angle.RotateVector(Unit*Radius);
                V.Add(Point);
                N.Add(Angle.RotateVector((Unit/Radius).GetSafeNormal()));
                UV.Add({.5+Point.Y/18.,FMath::Clamp((Point.Z+17.)/37.,0.,1.)});
                if(Ring==Rings || Side==Sides)continue;
                const int32 A=Start+Ring*(Sides+1)+Side;
                const int32 B=A+Sides+1;
                Indices.Append({A,A+1,B, A+1,B+1,B});
            }
        }
    };
    Form({1,-1,-16},{2.15,3.25,15.},FRotator(-10,0,7));
    Form({0,0,-1},{1.7,4.85,6.0},FRotator(-8,0,9));
    Form({.2,-4.2,1.7},{1.50,2.5,3.7},FRotator(13,0,-26));
    Form({1,-5.9,4.9},{1.23,1.34,3.3},FRotator(12,0,-27));
    for(int32 Finger=0;Finger<4;++Finger)
    {
        const double Y=-2.8+Finger*2.03;
        const double Length=Finger==1 ? 10.:Finger==3 ? 6.6:8.8;
        const double Splay=(Finger-1.2)*10.;
        Form({.40,Y,4.+Length*.26},{.96,1.02,Length*.36},FRotator(12,0,Splay));
        Form({1.75,Y+Splay*.041,4.+Length*.72},{.83,.91,Length*.30},FRotator(22,0,Splay));
    }
    Hand->CreateMeshSection_LinearColor(0,V,Indices,N,UV,TArray<FLinearColor>(),TArray<FProcMeshTangent>(),false);
    HandMaterial=Hand->CreateDynamicMaterialInstance(0,InfectionMaterial);
    if(HandMaterial)
    {
        HandMaterial->SetVectorParameterValue(TEXT("Tint"),FLinearColor(.32f,.211f,.154f));
        HandMaterial->SetScalarParameterValue(TEXT("Hand"),1.f);
    }
    if(CaptureCamera)CaptureCamera->HideComponent(Hand);
}

void AKMWednesdayNoiseRoom::SetupLiveMonitor()
{
    if(!LiveScreenMaterial || !CeilingGlass)return;
    CaptureTarget=NewObject<UTextureRenderTarget2D>(this);
    CaptureTarget->RenderTargetFormat=RTF_RGBA8;
    CaptureTarget->ClearColor=FLinearColor(.025f,.035f,.024f);
    CaptureTarget->InitAutoFormat(640,360);
    CaptureCamera=NewObject<USceneCaptureComponent2D>(this);
    CaptureCamera->SetupAttachment(Room);
    CaptureCamera->bCaptureEveryFrame=false;
    CaptureCamera->bCaptureOnMovement=false;
    CaptureCamera->CaptureSource=SCS_FinalColorLDR;
    CaptureCamera->TextureTarget=CaptureTarget;
    CaptureCamera->FOVAngle=62.f;
    CaptureCamera->PostProcessSettings.bOverride_AutoExposureMethod=true;
    CaptureCamera->PostProcessSettings.AutoExposureMethod=AEM_Manual;
    CaptureCamera->PostProcessSettings.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    CaptureCamera->PostProcessSettings.AutoExposureApplyPhysicalCameraExposure=false;
    CaptureCamera->PostProcessSettings.bOverride_AutoExposureBias=true;
    CaptureCamera->PostProcessSettings.AutoExposureBias=RoomExposureBias;
    CaptureCamera->PostProcessBlendWeight=1.f;
    CaptureCamera->RegisterComponent();
    TArray<USceneComponent*> Parts;
    CeilingMonitor->GetChildrenComponents(true,Parts);
    for(auto* Component:Parts)
        if(auto* Primitive=Cast<UPrimitiveComponent>(Component))CaptureCamera->HideComponent(Primitive);
    CapturePlayer=AddMount(*this,*Room,FVector::ZeroVector,FRotator::ZeroRotator);
    const FLinearColor Coat(.03f,.08f,.072f);
    const auto CapturePart=[this](UStaticMeshComponent* PartMesh,const FLinearColor& Tint)
    {
        PartMesh->SetVisibleInSceneCaptureOnly(true);
        if(auto* Instance=InfectionMaterial ? PartMesh->CreateDynamicMaterialInstance(0,InfectionMaterial):nullptr)
        {
            Instance->SetVectorParameterValue(TEXT("Tint"),Tint);
            Instance->SetScalarParameterValue(TEXT("Seed"),CaptureBodyMaterials.Num()*7.f);
            CaptureBodyMaterials.Add(Instance);
        }
    };
    auto* Head=Part(*CapturePlayer,Sphere,{0,0,145},{.25,.25,.28},8,FLinearColor(.22f,.16f,.096f));
    CapturePart(Head,FLinearColor(.22f,.16f,.096f));
    auto* Torso=Part(*CapturePlayer,Cube,{0,0,103},{.28,.42,.53},8,Coat);
    CapturePart(Torso,Coat);
    for(int32 Side : {-1,1})
    {
        auto* Arm=Part(*CapturePlayer,Cube,{0,27.0*Side,101},{.13,.13,.55},8,Coat);
        Arm->SetRelativeRotation({-8,0,-12.0*Side});
        CapturePart(Arm,Coat);
        CaptureLimbs.Add(Arm);
        auto* Leg=Part(*CapturePlayer,Cube,{0,11.0*Side,37},{.17,.17,.73},8,Bezel);
        CapturePart(Leg,Bezel);
        CaptureLimbs.Add(Leg);
    }
    LiveScreen=CeilingGlass->CreateDynamicMaterialInstance(0,LiveScreenMaterial);
    LiveScreen->SetTextureParameterValue(TEXT("LiveImage"),CaptureTarget);
}

void AKMWednesdayNoiseRoom::UpdateMonitor(AKMStoryMode& Mode,AKMStoryCharacter& Player,float Dt)
{
    if(!Player.Camera || !CeilingMonitor)return;
    const FVector Eye=Player.Camera->GetComponentLocation();
    const FVector ToEye=Eye-CeilingMonitor->GetComponentLocation();
    CeilingMonitor->SetWorldRotation(ToEye.Rotation());
    if(!LiveScreen || !CaptureCamera)return;

    const FVector Aim=Player.Camera->GetForwardVector();
    const FVector Normal=CeilingMonitor->GetForwardVector();
    const double Facing=-FVector::DotProduct(Aim,Normal);
    const FVector FromScreen=Eye-CeilingGlass->GetComponentLocation();
    const double Depth=Facing>.18 ? FVector::DotProduct(FromScreen,Normal)/Facing:-1.;
    const FVector OnScreen=FromScreen+Aim*Depth;
    const FVector GlassExtent=CeilingGlass->GetStaticMesh()->GetBounds().BoxExtent*CeilingGlass->GetComponentScale();
    const double X=FVector::DotProduct(OnScreen,CeilingMonitor->GetRightVector())/GlassExtent.X;
    const double Y=FVector::DotProduct(OnScreen,CeilingMonitor->GetUpVector())/GlassExtent.Y;
    const bool bLook=Depth>0 && FMath::Abs(X)<1.01 && FMath::Abs(Y)<1.01 && !Player.IsPhoneVisible();
    if(bLook)BroadcastAim=FMath::Vector2DInterpTo(BroadcastAim,{X,Y},Dt,14.f);
    const float Speed=Player.GetVelocity().Size2D();
    CaptureWalkPhase+=Speed*.044f*Dt;
    CaptureInterval-=Dt;
    if(CaptureInterval<=0.f)
    {
        const FVector Foot=Player.GetActorLocation()-FVector(0,0,Player.GetCapsuleComponent()->GetScaledCapsuleHalfHeight());
        CapturePlayer->SetWorldLocation(Foot);
        CapturePlayer->SetWorldRotation({0,Player.GetActorRotation().Yaw,0});
        const float Stride=FMath::Sin(CaptureWalkPhase)*FMath::Min(Speed/6.8f,38.f);
        for(int32 Limb=0;Limb<CaptureLimbs.Num();++Limb)
        {
            const float Side=Limb<2 ? -1.f:1.f;
            const bool bArm=Limb%2==0;
            CaptureLimbs[Limb]->SetRelativeRotation({bArm ? -8.f+Stride*Side*.70f:-Stride*Side,0,bArm ? -12.f*Side:0.f});
        }
        // Gaze pans the physical feed camera. Both door shells keep their world transforms.
        const FVector Lens=RoomOrigin+BroadcastHome+FVector(0,
            (Foot.Y-RoomEntrance.Y)*.13+460.*(BroadcastAim.X-.30),
            (Foot.Z-RoomOrigin.Z+1.)*.45+340.*(BroadcastAim.Y+.32));
        const FVector DoorView=RoomOrigin+ExitPosition+FVector(0,0,EscapeHeight*.52f);
        const FVector ToPlayer=(Foot+FVector(0,0,88)-Lens).GetSafeNormal();
        const FVector ToDoor=(DoorView-Lens).GetSafeNormal();
        CaptureCamera->SetWorldLocationAndRotation(Lens,(ToPlayer*.41+ToDoor*.59).Rotation());
        CaptureCamera->CaptureScene();
        CaptureInterval=1.f/16.f;
    }
    float PixelError=0.f;
    const bool bMatching=bLook && !EscapeDoor && ProjectedDoorMatches(PixelError);
    if(bLook && !bEyesOnMonitor && !EscapeDoor)
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_PROJECTION_LOOK separation_px=%.1f lens=%s"),
            PixelError,*CaptureCamera->GetComponentLocation().ToCompactString());
    if(bLook && !bBroadcastDoorNoticed && !EscapeDoor && Mode.SubtitleUntil<=GetWorld()->GetTimeSeconds())
    {
        bBroadcastDoorNoticed=true;
        Mode.SayStoryText(TEXT("wed.noise.screen.door"),TEXT("저기엔 문이 있네?"),2.2f);
    }
    bEyesOnMonitor=bLook;
    AlignmentTime=bMatching ? AlignmentTime+Dt:0.f;
    if(bMatching && AlignmentTime>=.36f)
    {
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_PROJECTION_MATCH separation_px=%.2f lens=%s"),
            PixelError,*CaptureCamera->GetComponentLocation().ToCompactString());
        SpawnEscapeDoor(Mode,Player);
    }
}

void AKMWednesdayNoiseRoom::SpawnEscapeDoor(AKMStoryMode& Mode,const AKMStoryCharacter& Player)
{
    ShowRebuiltDoor();
    if(!EscapeDoor)return;
    Mode.QuestFlow->SetFact(TEXT("wed.noise.aligned"),1);
    Mode.PlayCue(TEXT("DoorLatch"),RoomOrigin+ExitPosition+FVector(0,0,EscapeHeight*.5f),.83f);
    const FRotator Look=Player.Camera ? (Player.Camera->GetComponentRotation()-MonochromeStartedAim).GetNormalized():FRotator::ZeroRotator;
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_ALIGNED door=%s mono=%d steps=%d turn=%.1f"),
        *(RoomOrigin+ExitPosition).ToCompactString(),Picture==EPicture::Monochrome,MonochromeMoves,FVector2D(Look.Yaw,Look.Pitch).Size());
}

void AKMWednesdayNoiseRoom::LeaveRoom(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    Player.SetActorLocation(PullStart,false,nullptr,ETeleportType::TeleportPhysics);
    if(auto* Controller=Cast<APlayerController>(Player.GetController()))
    {
        Controller->SetControlRotation({0,PullAim.Yaw+150.f,0});
        Controller->SetIgnoreMoveInput(false);
        Controller->SetIgnoreLookInput(false);
    }
    Post->BlendWeight=0.f;
    FinishHand();
    Mode.QuestFlow->SetFact(MonochromeFact,0);
    Portal->SetVisibility(false);
    Room->SetVisibility(false,true);
    Fade(Player,1,0,.42f,false);
    Mode.QuestFlow->SetFact(TEXT("wed.closed"),1);
    Mode.SayStoryText(TEXT("wed.noise.after.line"),TEXT("일단 밖으로 나가자."),2.3f);
    Stage=EStage::VillaAgain;
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_ESCAPE position=%s"),*Player.GetActorLocation().ToCompactString());
}

void AKMWednesdayNoiseRoom::UpdateStalker(FKMNoiseMonitor& Stalker,const FVector& Player,float Dt)
{
    auto* Body=Stalker.Body.Get();
    if(!Body)return;
    if(Stalker.RiseAge<0.f)
    {
        Stalker.RiseAge=0.f;
        Body->bPauseAnims=false;
        Body->SetVisibility(true);
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_RISE center=%s"),*Stalker.Rest.ToCompactString());
    }
    const float Before=Stalker.RiseAge;
    Stalker.RiseAge+=Dt;
    if(Before<UnfoldSeconds)
    {
        const float Lift=FMath::SmoothStep(0.f,UnfoldSeconds,Stalker.RiseAge);
        const float Span=FMath::Lerp(.12f,1.f,FMath::SmoothStep(0.f,.64f,Lift));
        Body->SetRelativeScale3D({Span,Span,FMath::Lerp(Stalker.RestHeightRatio,1.f,Lift)});
        Body->SetRelativeRotation({0,Stalker.Heading+BodyFacingYaw+Stalker.StrideYaw*Lift,0});
        if(Stalker.RiseAge>=UnfoldSeconds)
            UE_LOG(LogTemp,Display,TEXT("KM_NOISE_CHASE center=%s speed=176 mesh=%s"),
                *Stalker.Rest.ToCompactString(),*GetNameSafe(Body->GetSkeletalMeshAsset()));
    }
    const bool bChasing=Stalker.RiseAge>=UnfoldSeconds;
    if(bChasing)
    {
        const FVector At=Body->GetRelativeLocation();
        FVector Direction=(Player-At).GetSafeNormal2D();
        for(const FVector& Pile:Piles)
        {
            const FVector Offset=At-Pile;
            const double Distance=Offset.Size2D();
            if(Distance<190. && FVector::DotProduct(Direction,Offset)<30.)
            {
                const FVector Out=Offset.GetSafeNormal2D();
                FVector Side=FVector::CrossProduct(FVector::UpVector,Out);
                if(FVector::DotProduct(Side,Direction)<0)Side=-Side;
                Direction=(Side+Out*.28f).GetSafeNormal2D();
                break;
            }
        }
        if(!Direction.IsNearlyZero())
        {
            Stalker.Heading=FMath::FixedTurn(Stalker.Heading,Direction.Rotation().Yaw,260.f*Dt);
            Body->SetRelativeRotation({0,Stalker.Heading+BodyFacingYaw+Stalker.StrideYaw,0});
            const float Speed=Age<Stalker.RushUntil ? 315.f:176.f;
            Body->SetRelativeLocation(At+FRotator(0,Stalker.Heading,0).Vector()*Speed*Dt);
        }
    }
}

void AKMWednesdayNoiseRoom::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(auto* Player=ViewingPlayer.Get())UpdateCorridorWindow(*Player);
}

void AKMWednesdayNoiseRoom::RemoveEscapeDoor(AKMStoryMode& Mode)
{
    if(EscapeDoor)
    {
        EscapeDoor->Destroy();
        EscapeDoor=nullptr;
    }
    for(auto& Component:EscapeDressing)
        if(Component)Component->DestroyComponent();
    EscapeDressing.Reset();
    for(auto& Piece:DoorPieces)
        if(Piece)Piece->SetVisibility(true,true);
    if(CorridorWindow)CorridorWindow->SetVisibility(false);
    AlignmentTime=0.f;
    Mode.QuestFlow->SetFact(TEXT("wed.noise.aligned"),0);
    Mode.QuestFlow->SetFact(TEXT("wed.noise.door.used"),0);
}

void AKMWednesdayNoiseRoom::RespawnAt203(AKMStoryMode& Mode,AKMStoryCharacter& Player)
{
    // A capture ends the attempt: the player wakes outside 203 at 22:00 and must face the door again.
    Mode.QuestFlow->SetFact(MonochromeFact,0);
    Mode.QuestFlow->SetFact(MonochromeMovesFact,0);
    Mode.QuestFlow->AddFact(TEXT("wed.noise.deaths"));
    FinishHand();
    RemoveEscapeDoor(Mode);
    if(Post)Post->BlendWeight=0.f;
    if(Noise)
    {
        Noise->SetScalarParameterValue(TEXT("Strength"),0.f);
        Noise->SetScalarParameterValue(TEXT("Monochrome"),0.f);
        Noise->SetScalarParameterValue(TEXT("Infection"),0.f);
    }
    if(Portal)Portal->SetVisibility(false);
    FullNoiseAge=-1.f;
    Player.GetCharacterMovement()->StopMovementImmediately();
    Player.SetActorLocation(PullStart,false,nullptr,ETeleportType::TeleportPhysics);
    if(auto* Controller=Cast<APlayerController>(Player.GetController()))
        Controller->SetControlRotation({0,PullAim.Yaw,0});
    Fade(Player,1,0,.42f,false);
    Mode.ShowDeath(TEXT("death.wed.noise"),TEXT("노이즈 속으로 지워졌다."),
        TEXT("death.wed.noise.respawn"),TEXT("22:00 · 203호 앞에서 다시 시작합니다."));
    Stage=EStage::Villa;
    Age=0.f;
    // The player wakes facing 203; the door takes them again only after a longer stare.
    DoorLook=-1.2f;
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_DEATH_RESPAWN at=%s deaths=%d"),*PullStart.ToCompactString(),
        Mode.QuestFlow->GetFact(TEXT("wed.noise.deaths")));
}
