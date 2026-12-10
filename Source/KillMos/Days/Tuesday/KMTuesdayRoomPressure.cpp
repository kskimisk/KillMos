#include "KMTuesdayRoomPressure.h"
#include "KMStorySettings.h"

#include "Animation/AnimSequence.h"
#include "Components/AudioComponent.h"
#include "Components/PointLightComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/SpotLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Sound/SoundAttenuation.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
    const FRotator RearWall(90,90,0);
    const FRotator LeftWall(90,0,0);
    const FRotator RightWall(90,180,0);
    constexpr float FlickerLevels[]={1.f,.04f,.97f,.025f,.81f,.15f,.74f,.36f,.86f,.23f,.91f,.48f,1.f};
    constexpr double VoidLeft=9440, VoidRight=9831, OldRear=359, DeepEnd=1610;
    constexpr double PassageX=9635;
    constexpr int32 MaxPrints=24;
    constexpr float QuietBetweenSteps[]={1.85f,2.25f,1.60f,2.45f,1.85f,2.38f,1.66f,2.13f};
    constexpr float PrintRevealTime=.43f;
    constexpr float SettleDuration=2.2f;
    constexpr float MoonWindowIntensity=32.f;
    constexpr float MoonBounceIntensity=11.f;

    float OpenEyelid(float Time,float BlinkAt)
    {
        if(Time<BlinkAt)
            return 1.f-FMath::SmoothStep(BlinkAt-.27f,BlinkAt,Time);
        return FMath::SmoothStep(BlinkAt+.10f,BlinkAt+.46f,Time);
    }
}

AKMTuesdayRoomPressure::AKMTuesdayRoomPressure()
{
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Illusory room")));
    SetActorEnableCollision(false);
    static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneAsset(TEXT("/Engine/BasicShapes/Plane.Plane"));
    Plane=PlaneAsset.Object;
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Eye(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/M_Eye.M_Eye"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Foot(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/M_Foot.M_Foot"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Hand(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/M_Hand.M_Hand"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Void(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/M_Void.M_Void"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> DeepFloor(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/M_DeepFloor.M_DeepFloor"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> Ghost(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/M_Ghost.M_Ghost"));
    EyeMaterial=Eye.Object; FootMaterial=Foot.Object; HandMaterial=Hand.Object;
    VoidMaterial=Void.Object; GhostMaterial=Ghost.Object;
    DeepFloorMaterial=DeepFloor.Object;
    static ConstructorHelpers::FObjectFinder<USoundBase> ThumpAsset(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/A_RoomThump.A_RoomThump"));
    static ConstructorHelpers::FObjectFinder<USoundBase> ScratchAsset(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/A_RoomScratch.A_RoomScratch"));
    static ConstructorHelpers::FObjectFinder<USoundBase> ArcAsset(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/A_LightArc.A_LightArc"));
    static ConstructorHelpers::FObjectFinder<USoundBase> PowerDropAsset(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/A_PressurePowerDrop.A_PressurePowerDrop"));
    static ConstructorHelpers::FObjectFinder<USoundBase> GlimpseAsset(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/A_PressureGlimpse.A_PressureGlimpse"));
    static ConstructorHelpers::FObjectFinder<USoundBase> WallAsset(TEXT("/Game/Story/Week35/Tuesday/Ding/Pressure/A_PressureWallHush.A_PressureWallHush"));
    static ConstructorHelpers::FObjectFinder<USoundBase> BareStepAsset(TEXT("/Game/Story/A_StoryRoomStep.A_StoryRoomStep"));
    Thump=ThumpAsset.Object; Scratch=ScratchAsset.Object; Arc=ArcAsset.Object;
    PowerDrop=PowerDropAsset.Object; GlimpseRustle=GlimpseAsset.Object; WallHush=WallAsset.Object;
    BareStep=BareStepAsset.Object;

    MoonWindow=CreateDefaultSubobject<USpotLightComponent>(TEXT("Window moonlight"));
    MoonWindow->SetupAttachment(RootComponent);
    MoonWindow->SetIntensityUnits(ELightUnits::Lumens);
    MoonWindow->SetIntensity(MoonWindowIntensity);
    MoonWindow->SetAttenuationRadius(635.f);
    MoonWindow->SetOuterConeAngle(46.f);
    MoonWindow->SetInnerConeAngle(14.f);
    MoonWindow->SetLightColor(FLinearColor(1.f,.12f,.15f));
    MoonWindow->SetVisibility(false);
    MoonBounce=CreateDefaultSubobject<UPointLightComponent>(TEXT("Visible room silhouettes"));
    MoonBounce->SetupAttachment(RootComponent);
    MoonBounce->SetIntensityUnits(ELightUnits::Lumens);
    MoonBounce->SetIntensity(MoonBounceIntensity);
    MoonBounce->SetAttenuationRadius(485.f);
    MoonBounce->SetLightColor(FLinearColor(.86f,.26f,.31f));
    MoonBounce->SetCastShadows(false);
    MoonBounce->SetVisibility(false);

    Glimpse=CreateDefaultSubobject<USkeletalMeshComponent>(TEXT("Standing apparition"));
    Glimpse->SetupAttachment(RootComponent);
    Glimpse->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Glimpse->SetCanEverAffectNavigation(false);
    Glimpse->SetCastShadow(false);
    Glimpse->SetVisibility(false);
}

UStaticMeshComponent* AKMTuesdayRoomPressure::Surface(UMaterialInterface* Material, const FVector& Position,
    const FRotator& Rotation, float Width, float Height)
{
    if(!Plane || !Material)return nullptr;
    auto* Mesh=NewObject<UStaticMeshComponent>(this);
    AddInstanceComponent(Mesh);
    Mesh->SetupAttachment(RootComponent);
    Mesh->SetStaticMesh(Plane);
    Mesh->SetMaterial(0,Material);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(false);
    Mesh->SetVisibility(false);
    Mesh->SetRelativeTransform(FTransform(Rotation, Position, FVector(Width/100.f,Height/100.f,1.f)));
    Mesh->RegisterComponent();
    return Mesh;
}

void AKMTuesdayRoomPressure::Prepare(const FVector& Bed,const FVector& Window,
    USkeletalMeshComponent* Silhouette,UAnimSequence* IdlePose)
{
    // The Tuesday lodging's rendered inner wall faces, in the authored layout.
    BedPosition=Bed;
    RoomAttenuation=NewObject<USoundAttenuation>(this);
    RoomAttenuation->Attenuation.AttenuationShapeExtents=FVector(115.f,0.f,0.f);
    RoomAttenuation->Attenuation.FalloffDistance=620.f;
    TrailAttenuation=NewObject<USoundAttenuation>(this);
    TrailAttenuation->Attenuation.AttenuationShapeExtents=FVector(90.f,0.f,0.f);
    TrailAttenuation->Attenuation.FalloffDistance=1600.f;
    bReducedFlash=FParse::Param(FCommandLine::Get(),TEXT("KMReduceFlashing"));
    for(TActorIterator<AActor> It(GetWorld());It;++It)
    {
        const auto* Level=It->GetLevel();
        const bool bAnnexShell=Level && Level->GetOutermost()->GetName().EndsWith(TEXT("L_Cheongsol_AnnexShell"));
        const bool bFlatRoof=It->ActorHasTag(TEXT("KMCommon:Part.Final_Annex_roof"));
        const bool bBedWindow=It->ActorHasTag(TEXT("KMCommon:Part.Final_ANNEX_ROOM_SIDE_placeholder_0"));
        const bool bInteriorFinish=Level && Level->GetOutermost()->GetName().EndsWith(TEXT("L_Cheongsol_Ground")) &&
            It->ActorHasTag(TEXT("CheongsolInteriorFinish25"));
        // The wall-mounted extinguisher sits just beyond the old rear wall.
        const bool bRearExtinguisher=It->ActorHasTag(TEXT("KMCommon:Part.Extinguisher_body"));
        if(bAnnexShell || bFlatRoof || bBedWindow || bInteriorFinish || bRearExtinguisher)
        {
            TInlineComponentArray<UPrimitiveComponent*> Surfaces(*It);
            for(auto* Part:Surfaces)
                if(Part->IsVisible() && Part->bRenderInMainPass && !It->IsHidden() && Part->Bounds.GetBox().Max.Y>-69.)
                    RoomShell.Add(Part);
        }
        TInlineComponentArray<ULightComponent*> Components(*It);
        for(auto* Light:Components)
        {
            const FVector P=Light->GetComponentLocation();
            if(Light->Mobility!=EComponentMobility::Static && Light->IsVisible() &&
               P.X>=9486 && P.X<=9784 && P.Y>=-52 && P.Y<=355 && P.Z>165 && P.Z<270)
                RoomLights.Add({Light,Light->Intensity});
        }
    }
    MoonWindow->SetWorldLocationAndRotation(FVector(9492,Window.Y,Window.Z),(FVector(9730,155,50)-FVector(9492,Window.Y,Window.Z)).Rotation());
    MoonBounce->SetWorldLocation(FVector(9640,192,193));

    if(Silhouette && Silhouette->GetSkeletalMeshAsset() && IdlePose && GhostMaterial)
    {
        Glimpse->SetSkeletalMesh(Silhouette->GetSkeletalMeshAsset());
        Glimpse->PlayAnimation(IdlePose,false);
        Glimpse->SetPosition(.18f,false);
        Glimpse->Stop();
        for(int32 Slot=0;Slot<Glimpse->GetNumMaterials();++Slot)Glimpse->SetMaterial(Slot,GhostMaterial);
        Glimpse->SetWorldScale3D(Silhouette->GetComponentScale());
        SilhouetteYaw=Silhouette->GetRelativeRotation().Yaw;
    }

    // Actual depth behind the room. The floor recedes into a black shell that also
    // keeps the surrounding neighbourhood out of the hallucination.
    const double Span=(DeepEnd+85)*.5;
    const double CenterY=DeepEnd-Span;
    const double Width=VoidRight-VoidLeft;
    const double CenterX=(VoidLeft+VoidRight)*.5;
    const auto AddVoid=[this](UMaterialInterface* Material,FVector P,FRotator R,float X,float Y)
    {
        if(auto* Mesh=Surface(Material,P,R,X,Y))VoidSurfaces.Add(Mesh);
    };
    AddVoid(VoidMaterial,{CenterX,DeepEnd,176},RearWall,390,Width+10);
    AddVoid(VoidMaterial,{VoidLeft,CenterY,176},LeftWall,390,Span*2+10);
    AddVoid(VoidMaterial,{VoidRight,CenterY,176},RightWall,390,Span*2+10);
    AddVoid(VoidMaterial,{CenterX,CenterY,333},FRotator::ZeroRotator,Width+10,Span*2+10);
    AddVoid(DeepFloorMaterial,{CenterX,(OldRear+DeepEnd)*.5,2.15},FRotator::ZeroRotator,Width+4,DeepEnd-OldRear+4);
    const auto AddEye=[this](const FVector& P,const FRotator& R,float Width,float Offset,bool bVoid,float Ink=1.65f)
    {
        const FRotator TextureRotation=(R.Quaternion()*FQuat(FVector::UpVector,UE_HALF_PI)).Rotator();
        const float Height=Width*.58f;
        if(auto* Mesh=Surface(EyeMaterial,P,TextureRotation,Width,Height))
        {
            Eyes.Add({Mesh,Height/100.f,Offset,bVoid});
            Mesh->CreateDynamicMaterialInstance(0)->SetScalarParameterValue(TEXT("InkStrength"),Ink);
        }
    };
    AddEye({9618,353,171},RearWall,45,0.f,false,3.1f);
    AddEye({9488,197,183},LeftWall,34,4.10f,false,2.8f);
    AddEye({9781,133,190},RightWall,33,8.75f,false,2.8f);
    AddEye({9661,353,110},RearWall,28,13.40f,false,3.1f);
    AddEye({9488,290,127},LeftWall,29,18.05f,false,2.8f);
    AddEye({9781,302,211},RightWall,32,22.70f,false,2.8f);
    FRandomStream Random(2205);
    for(int32 Layer=0;Layer<5;++Layer)
        for(int32 Index=0;Index<5;++Index)
        {
            const float X=9480+Index*77+Random.FRandRange(-16,16);
            const float Y=464+Layer*230+Random.FRandRange(-60,51);
            const float Z=106+(Index%3)*65+Random.FRandRange(-31,27);
            AddEye({X,Y,Z},RearWall,Random.FRandRange(19,43),Random.FRandRange(0,3),true,2.9f-.34f*Layer);
        }
    for(int32 Index=0;Index<MaxPrints;++Index)
    {
        Footprints.Add(Surface(FootMaterial,FVector::ZeroVector,FRotator::ZeroRotator,16,32));
        Handprints.Add(Surface(HandMaterial,FVector::ZeroVector,Index%2 ? LeftWall:RightWall,27,27));
        if(auto* Foot=Footprints.Last())Foot->CreateDynamicMaterialInstance(0);
        if(auto* Hand=Handprints.Last())Hand->CreateDynamicMaterialInstance(0);
    }
    UE_LOG(LogTemp,Display,TEXT("KM_DING_PRESSURE_SETUP lamps=%d eyes=%d hidden_surfaces=%d depth_surfaces=%d silhouette=%d"),
        RoomLights.Num(),Eyes.Num(),RoomShell.Num(),VoidSurfaces.Num(),Glimpse->GetSkeletalMeshAsset()!=nullptr);
}

void AKMTuesdayRoomPressure::SetLamp(float Factor)
{
    LampFactor=Factor;
    for(const auto& Light:RoomLights)
        if(Light.Component.IsValid() && !FMath::IsNearlyEqual(Light.Component->Intensity,Light.Intensity*Factor))
            Light.Component->SetIntensity(Light.Intensity*Factor);
}

void AKMTuesdayRoomPressure::BeginSettling()
{
    if(SettlingTime>=0.f)return;
    SettlingFrom=LampFactor;
    SettlingTime=0.f;
    Glimpse->SetVisibility(false);
    for(const auto& Eye:Eyes)Eye.Surface->SetVisibility(false);
    ClearTrail();
    UE_LOG(LogTemp,Display,TEXT("KM_DING_PRESSURE_SETTLING"));
}

void AKMTuesdayRoomPressure::SettleWhenReady(int32 SentAwayCount)
{
    if(SentAwayCount<4 || (bTrailShown && TrailTime<0.f))BeginSettling();
}

void AKMTuesdayRoomPressure::PlayRoomCue(USoundBase* Sound,const FVector& Position,float Volume,float Pitch)
{
    if(!Sound)return;
    USoundAttenuation* Attenuation=Sound==BareStep ? TrailAttenuation.Get():RoomAttenuation.Get();
    auto* Audio=UGameplayStatics::SpawnSoundAtLocation(this,Sound,Position,FRotator::ZeroRotator,Volume,Pitch,
        0.f,Attenuation);
    if(auto* Settings=UKMStorySettingsSubsystem::Get(this))Settings->AttachAudio(Audio);
}

void AKMTuesdayRoomPressure::UpdateEyes(bool bVoid,float StartDelay)
{
    for(const auto& Eye:Eyes)
    {
        const float Local=PhaseTime-StartDelay-Eye.Offset;
        const bool bMainWallEye=!Eye.bVoid && Eye.Offset==0.f;
        const float Period=Eye.bVoid ? 5.3f+Eye.Offset*.49f : bMainWallEye ? 9.8f : 23.25f;
        // Additional wall eyes never overlap one another, leaving at most two visible.
        const float Duration=Eye.bVoid ? 4.7f : bMainWallEye ? 6.6f : 3.9f;
        const float Beat=FMath::Fmod(FMath::Max(0.f,Local),Period);
        const bool bVisible=Local>=0.f && Eye.bVoid==bVoid && Beat<Duration;
        if(bVisible)
        {
            const float Blink=OpenEyelid(Beat,2.23f+Eye.Offset*.025f);
            const float Lids=FMath::Min3(Blink,FMath::SmoothStep(0.f,.64f,Beat),
                1.f-FMath::SmoothStep(Duration-.64f,Duration,Beat));
            FVector Scale=Eye.Surface->GetRelativeScale3D();
            Scale.Y=Eye.Height*FMath::Max(.025f,Lids);
            Eye.Surface->SetRelativeScale3D(Scale);
        }
        Eye.Surface->SetVisibility(bVisible);
    }
}

void AKMTuesdayRoomPressure::UpdateGlimpse(const FVector& Player,const FVector& ViewLocation,
    const FVector& ViewForward,bool bOccupied)
{
    if(!Glimpse->GetSkeletalMeshAsset())return;
    if(Glimpse->IsVisible() && (PhaseTime>=GlimpseUntil || bOccupied))
        Glimpse->SetVisibility(false);
    const FVector ViewBearing=ViewForward.GetSafeNormal2D();
    if(bOccupied || PhaseTime<GlimpseReadyAt || PreviousBearing.IsNearlyZero())
    {
        PreviousBearing=ViewBearing;
        return;
    }
    if(FMath::Abs(ViewForward.Z)>.65 || FVector::DotProduct(ViewBearing,PreviousBearing)>.67)
        return;

    const FVector OldBearing=PreviousBearing;
    PreviousBearing=ViewBearing;
    GlimpseReadyAt=PhaseTime+1.25f;
    FCollisionQueryParams Query(SCENE_QUERY_STAT(TuesdayGlimpse),false,this);
    Query.AddIgnoredActor(UGameplayStatics::GetPlayerPawn(this,0));
    const double TurnSide=FVector::CrossProduct(OldBearing,ViewBearing).Z>=0 ? 1. : -1.;
    for(const double Offset : {0.,TurnSide*14.,-TurnSide*14.})
    {
        const FVector Direction=ViewBearing.RotateAngleAxis(Offset,FVector::UpVector);
        const FVector Start(ViewLocation.X,ViewLocation.Y,Player.Z+150.);
        FVector Position=Start+Direction*178.;
        FHitResult Wall;
        if(GetWorld()->LineTraceSingleByChannel(Wall,Start,Position,ECC_Visibility,Query))
        {
            if(Wall.Distance<106.)continue;
            Position=Start+Direction*(Wall.Distance-28.);
        }
        if(Position.X<9513 || Position.X>9755 || Position.Y<1 || Position.Y>326)
            continue;
        FHitResult Obstruction;
        if(GetWorld()->LineTraceSingleByChannel(Obstruction,Start-FVector(0,0,60),
            Position-FVector(0,0,60),ECC_Visibility,Query))
            continue;

        Position.Z=Player.Z-Glimpse->GetSkeletalMeshAsset()->GetBounds().GetBox().Min.Z*
            Glimpse->GetComponentScale().Z+1.;
        FRotator Facing=(-Direction).Rotation();
        Facing.Yaw+=SilhouetteYaw;
        Glimpse->SetWorldLocationAndRotation(Position,Facing);
        Glimpse->SetVisibility(true);
        PlayRoomCue(GlimpseRustle,Position+FVector(0,0,118),.33f);
        GlimpseUntil=PhaseTime+.9f;
        GlimpseReadyAt=PhaseTime+6.25f;
        UE_LOG(LogTemp,Display,TEXT("KM_DING_PRESSURE_GLIMPSE position=%s seconds=.90"),*Position.ToCompactString());
        return;
    }
}

void AKMTuesdayRoomPressure::ClearTrail()
{
    for(auto* Mesh:Footprints)if(Mesh)Mesh->SetVisibility(false);
    for(auto* Mesh:Handprints)if(Mesh)Mesh->SetVisibility(false);
    if(TrailTime>=0.f)SetVoidVisible(false);
    TrailTime=-1.f;
    StampedCount=0;
}

void AKMTuesdayRoomPressure::SetVoidVisible(bool bVisible)
{
    for(auto* SurfaceMesh:VoidSurfaces)SurfaceMesh->SetVisibility(bVisible);
    for(const auto& SurfaceMesh:RoomShell)
        if(SurfaceMesh.IsValid())SurfaceMesh->SetVisibility(!bVisible);
}

void AKMTuesdayRoomPressure::UpdateTrail(float DeltaSeconds,const FVector& Player)
{
    if(TrailTime<0.f)
    {
        if(bTrailShown)return;
        bTrailShown=true;
        TrailTime=0.f;
        NextPrint=.90f;
        TrailEndAt=-1.f;
        bTrailReached=false;
        TrailCursor=FVector(PassageX,1450,Player.Z+1.9);
        SetVoidVisible(true);
        PlayRoomCue(WallHush,FVector(PassageX,OldRear,136),.47f);
    }
    TrailTime+=DeltaSeconds;
    if(TrailEndAt>=0.f && TrailTime>=TrailEndAt)
    {
        ClearTrail();
        return;
    }
    const FVector Target(FMath::Clamp(Player.X,9515.,9760.),FMath::Clamp(Player.Y,-32.,343.),TrailCursor.Z);
    if(TrailTime>=NextPrint && StampedCount<Footprints.Num() && !bTrailReached)
    {
        const int32 Index=StampedCount++;
        const bool bBeyondRoom=TrailCursor.Y>OldRear+48;
        const FVector Aim=bBeyondRoom ? FVector(PassageX,OldRear,TrailCursor.Z):Target;
        const FVector Direction=(Aim-TrailCursor).GetSafeNormal2D();
        const double Distance=FVector::Dist2D(Target,TrailCursor);
        const double Stride=FMath::GetMappedRangeValueClamped(FVector2D(45,1040),FVector2D(41,110),Distance);
        if(Index>0)TrailCursor+=Direction*FMath::Min(FVector::Dist2D(Aim,TrailCursor),Stride);
        const float Scale=FMath::GetMappedRangeValueClamped(FVector2D(25,1200),FVector2D(1.32,.52),
            FVector::Dist2D(Target,TrailCursor));
        const float Ink=FMath::Lerp(1.46f,4.35f,FMath::Clamp((Scale-.52f)/.8f,0.f,1.f));
        const bool bLeft=Index%2==1;
        const FVector Across=FVector::CrossProduct(FVector::UpVector,Direction);
        if(auto* Foot=Footprints[Index])
        {
            // The toes occupy the -Y edge of the plane's texture.
            Foot->SetWorldLocationAndRotation(TrailCursor+Across*(bLeft ? 10.f:-10.f)*Scale,
                FRotator(0,Direction.Rotation().Yaw+90.f+(bLeft ? 9.f:-9.f),0));
            Foot->SetWorldScale3D(FVector((bLeft ? .16:-.16)*Scale,.32*Scale,1));
            if(auto* Pigment=Cast<UMaterialInstanceDynamic>(Foot->GetMaterial(0)))
                Pigment->SetScalarParameterValue(TEXT("InkStrength"),Ink);
            Foot->SetVisibility(true);
        }
        if(auto* Hand=Handprints[Index])
        {
            const FRotator R=bLeft ? LeftWall:RightWall;
            const double Angle=(bLeft ? .23:-.20)+.18*FMath::Sin(Index*1.3);
            const FVector P(bLeft ? VoidLeft+1.5:VoidRight-1.5,TrailCursor.Y+18.,104+26*FMath::Sin(Index*1.9));
            Hand->SetWorldLocationAndRotation(P,(R.Quaternion()*FQuat(FVector::UpVector,UE_HALF_PI+Angle)).Rotator());
            Hand->SetWorldScale3D(FVector((bLeft ? -.28:.28)*Scale,.28*Scale,1));
            if(auto* Pigment=Cast<UMaterialInstanceDynamic>(Hand->GetMaterial(0)))
                Pigment->SetScalarParameterValue(TEXT("InkStrength"),Ink*.84f);
            Hand->SetVisibility(true);
        }
        PlayRoomCue(BareStep,TrailCursor+FVector(0,0,8),.12f+.25f*Scale,bLeft ? .98f:1.04f);
        UE_LOG(LogTemp,Display,TEXT("KM_DING_PRESSURE_PRINT index=%d depth=%.0f distance=%.0f scale=%.2f"),
            Index+1,TrailCursor.Y,FVector::Dist2D(Target,TrailCursor),Scale);
        LastPrintAt=TrailTime;
        NextPrint=TrailTime+QuietBetweenSteps[Index%UE_ARRAY_COUNT(QuietBetweenSteps)];
    }
    if(StampedCount>0 && TrailTime<=LastPrintAt+PrintRevealTime+DeltaSeconds)
    {
        const float Reveal=FMath::SmoothStep(0.f,PrintRevealTime,TrailTime-LastPrintAt);
        for(auto* Mark : {Footprints[StampedCount-1],Handprints[StampedCount-1]})
            if(Mark)
                if(auto* Pigment=Cast<UMaterialInstanceDynamic>(Mark->GetMaterial(0)))
                    Pigment->SetScalarParameterValue(TEXT("Reveal"),Reveal);
    }
    if(!bTrailReached && FVector::DistSquared2D(TrailCursor,Player)<FMath::Square(31.f))
    {
        bTrailReached=true;
        TrailEndAt=TrailTime+3.1f;
        UE_LOG(LogTemp,Display,TEXT("KM_DING_PRESSURE_TRAIL_REACHED effect_only=1"));
    }
    if(TrailEndAt<0.f && StampedCount==Footprints.Num())
        TrailEndAt=TrailTime+3.1f;
}

void AKMTuesdayRoomPressure::Advance(float DeltaSeconds,int32 SentAwayCount,bool bInside,bool bOccupied,
    const FVector& Player,const FVector& ViewLocation,const FVector& ViewForward)
{
    if(SettlingTime>=0.f)
    {
        if(SettlingTime>=SettleDuration)return;
        SettlingTime+=DeltaSeconds;
        const float Blend=FMath::SmoothStep(0.f,SettleDuration,SettlingTime);
        SetLamp(FMath::Lerp(SettlingFrom,1.f,Blend));
        MoonWindow->SetIntensity(MoonWindowIntensity*(1.f-Blend));
        MoonBounce->SetIntensity(MoonBounceIntensity*(1.f-Blend));
        if(SettlingTime>=SettleDuration)
        {
            MoonWindow->SetVisibility(false);
            MoonBounce->SetVisibility(false);
            UE_LOG(LogTemp,Display,TEXT("KM_DING_PRESSURE_SETTLED"));
        }
        return;
    }
    if(!bInside)
    {
        Glimpse->SetVisibility(false);
        PreviousBearing=FVector::ZeroVector;
        return;
    }
    PhaseTime+=DeltaSeconds;
    const int32 Before=Stage;
    if(!bOccupied)Stage=FMath::Clamp(SentAwayCount+1,1,5);
    if(Stage!=Before)
    {
        PhaseTime=0.f;
        InspectPrevious=-1.f;
        PreviousBearing=FVector::ZeroVector;
        Glimpse->SetVisibility(false);
        UE_LOG(LogTemp,Display,TEXT("KM_DING_PRESSURE_STAGE stage=%d sent_away=%d"),Stage,SentAwayCount);
    }
    if(Stage==0)return;

    if(Stage==1 && !bOccupied)
    {
        if(InspectPrevious<0)PlayRoomCue(Thump,BedPosition+FVector(60,132,-55),.67f);
        if(PhaseTime>=.62f && InspectPrevious<.62f)
            PlayRoomCue(Scratch,FVector(9783,270,141),.48f);
    }
    if(Stage==2)
    {
        constexpr float Cycle=2.65f;
        const float Beat=FMath::Fmod(PhaseTime,Cycle);
        constexpr float Spacing=.047f;
        const int32 Pulse=FMath::FloorToInt(Beat/Spacing);
        const float LightLevel=Pulse<UE_ARRAY_COUNT(FlickerLevels) ? FlickerLevels[Pulse]:1.f;
        SetLamp(bReducedFlash ? .69f : LightLevel);
        UpdateEyes(false,1.25f);
        if(!bOccupied && (InspectPrevious<0 || FMath::FloorToInt(InspectPrevious/Cycle)<FMath::FloorToInt(PhaseTime/Cycle)))
            PlayRoomCue(Arc,FVector(9630,140,226),.53f);
    }
    if(Stage>=3)
    {
        if(Before<3)
        {
            SetLamp(0.f);
            MoonWindow->SetVisibility(true);
            MoonBounce->SetVisibility(true);
            PlayRoomCue(PowerDrop,FVector(9630,140,226),.49f);
        }
        if(Stage==5 && !bEffectsPaused)UpdateTrail(DeltaSeconds,Player);
        UpdateEyes(TrailTime>=0.f);
        if(Stage==4)UpdateGlimpse(Player,ViewLocation,ViewForward,bOccupied || bEffectsPaused);
    }
    if(!bOccupied || Stage!=1)InspectPrevious=PhaseTime;
}

void AKMTuesdayRoomPressure::Reset()
{
    if(Stage>=2)SetLamp(1.f);
    MoonWindow->SetVisibility(false);
    MoonBounce->SetVisibility(false);
    MoonWindow->SetIntensity(MoonWindowIntensity);
    MoonBounce->SetIntensity(MoonBounceIntensity);
    for(const auto& Eye:Eyes)Eye.Surface->SetVisibility(false);
    Glimpse->SetVisibility(false);
    ClearTrail();
    PhaseTime=GlimpseUntil=GlimpseReadyAt=0.f;
    bTrailShown=false;
    bEffectsPaused=false;
    PreviousBearing=FVector::ZeroVector;
    InspectPrevious=-1.f;
    SettlingTime=-1.f;
    Stage=0;
}
