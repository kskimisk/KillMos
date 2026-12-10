#include "KMWednesdayNoiseRoom.h"

#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/PointLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/PlayerController.h"
#include "KMQuestFlow.h"
#include "KMStoryCharacter.h"
#include "KMStoryMode.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"
#include "KMRuleEscape.h"
#include "KMSharedLayout.h"
#include "ProceduralMeshComponent.h"

namespace
{
    const FVector2D Rip[]={
        {0.,-.06},{.15,.09},{.30,-.075},{.47,.12},{.61,-.09},{.79,.04},{.89,-.08},{1.,.045}
    };
    constexpr double PieceDepth[]={1.,.68};
    const FRotator DoorFacing(0,180,0);
    constexpr double FrameDepth=26.;
    constexpr double Jamb=12.;
    // Manual exposure for the corridor seen through the opened escape door.
    constexpr float CorridorExposureBias=.6f;

    const AKMSharedLayoutAnchor* DoorMount(const AKMStoryEditableProp& Source)
    {
        const auto* Placement=Source.FindComponentByClass<UKMSharedPlacementComponent>();
        return Placement ? Cast<AKMSharedLayoutAnchor>(Placement->BoundSource()):nullptr;
    }

    struct FDoorSurface
    {
        TArray<FVector> Positions,Normals;
        TArray<int32> Indices;
        TArray<FVector2D> UV;

        void Quad(const FVector& A,const FVector& B,const FVector& C,const FVector& D,const FVector& Normal)
        {
            const int32 Start=Positions.Num();
            Positions.Append({A,B,C,D});
            for(int32 I=0;I<4;++I)Normals.Add(Normal);
            UV.Append({{0,0},{1,0},{1,1},{0,1}});
            if(FVector::DotProduct(FVector::CrossProduct(B-A,C-A),Normal)>0)
                Indices.Append({Start,Start+2,Start+1,Start,Start+3,Start+2});
            else
                Indices.Append({Start,Start+1,Start+2,Start,Start+2,Start+3});
        }

        void MakeSection(UProceduralMeshComponent& Target,int32 Index,UMaterialInterface* Material) const
        {
            Target.CreateMeshSection_LinearColor(Index,Positions,Indices,Normals,UV,{},{},false);
            if(Material)Target.SetMaterial(Index,Material);
        }
    };
}

void AKMWednesdayNoiseRoom::SetupProjectedDoor()
{
    if(!Door || !Room || !CaptureCamera)return;
    const auto* Mount=DoorMount(*Door);
    UMaterialInterface* Material=Mount && Mount->LeafMaterial ? Mount->LeafMaterial.Get():Door->Visual->GetMaterial(0);
    const double X=EscapeThickness*.5,Y=EscapeWidth*.5;
    for(int32 Side=0;Side<2;++Side)
    {
        auto* Piece=NewObject<UProceduralMeshComponent>(this);
        Piece->SetupAttachment(Room);
        Piece->SetRelativeLocation(FMath::Lerp(BroadcastHome,ExitPosition,PieceDepth[Side]));
        Piece->SetRelativeRotation(DoorFacing);
        Piece->SetRelativeScale3D(FVector(PieceDepth[Side]));
        Piece->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Piece->SetCastShadow(false);
        Piece->SetCanEverAffectNavigation(false);
        Piece->SetVisibleInSceneCaptureOnly(true);
        Piece->RegisterComponent();
        DoorPieces.Add(Piece);

        const double Direction=Side==0 ? -1.:1.;
        const double Outer=Y*Direction;
        FDoorSurface Faces,Fracture;
        for(int32 I=0;I+1<UE_ARRAY_COUNT(Rip);++I)
        {
            const FVector2D A=Rip[I]*FVector2D(EscapeHeight,EscapeWidth);
            const FVector2D B=Rip[I+1]*FVector2D(EscapeHeight,EscapeWidth);
            for(double Front:{-1.,1.})
                Faces.Quad({X*Front,Outer,A.X},{X*Front,A.Y,A.X},{X*Front,B.Y,B.X},{X*Front,Outer,B.X},{Front,0,0});
            Fracture.Quad({-X,A.Y,A.X},{X,A.Y,A.X},{X,B.Y,B.X},{-X,B.Y,B.X},
                FVector(0,-Direction*(B.X-A.X),Direction*(B.Y-A.Y)).GetSafeNormal());
        }
        Faces.Quad({-X,Outer,0},{X,Outer,0},{X,Outer,EscapeHeight},{-X,Outer,EscapeHeight},{0,Direction,0});
        for(double Top:{0.,1.})
        {
            const double Z=EscapeHeight*Top;
            const double Edge=(Top==0. ? Rip[0]:Rip[UE_ARRAY_COUNT(Rip)-1]).Y*EscapeWidth;
            Faces.Quad({-X,Outer,Z},{X,Outer,Z},{X,Edge,Z},{-X,Edge,Z},{0,0,Top*2.-1.});
        }
        Faces.MakeSection(*Piece,0,Material);
        Fracture.MakeSection(*Piece,1,Mount && Mount->FrameMaterial ? Mount->FrameMaterial.Get():Material);
        // Fittings stay on the side of the tear they belong to.
        double Low=Y,High=-Y;
        for(const FVector2D& Point:Rip){Low=FMath::Min(Low,Point.Y*EscapeWidth);High=FMath::Max(High,Point.Y*EscapeWidth);}
        const double MinY=Side==0 ? -Y:High+1., MaxY=Side==0 ? Low-1.:Y;
        DressDoorLeaf(*Piece,FVector::ZeroVector,EscapeWidth,EscapeHeight,EscapeThickness,MinY,MaxY,true,Material,nullptr);
        UMaterialInterface* FrameSurface=Mount && Mount->FrameMaterial ? Mount->FrameMaterial.Get():Material;
        const double TopEdge=Rip[UE_ARRAY_COUNT(Rip)-1].Y*EscapeWidth;
        const double HeadFrom=Outer+Direction*Jamb, HeadWidth=FMath::Abs(TopEdge-HeadFrom);
        auto* SideJamb=Part(*Piece,Cube,{0,Outer+Direction*Jamb*.5,(EscapeHeight+Jamb)*.5},
            {FrameDepth/100.,Jamb/100.,(EscapeHeight+Jamb)/100.},8,FLinearColor(.075f,.088f,.087f));
        auto* Head=Part(*Piece,Cube,{0,(TopEdge+HeadFrom)*.5,EscapeHeight+Jamb*.5},
            {FrameDepth/100.,HeadWidth/100.,Jamb/100.},8,FLinearColor(.075f,.088f,.087f));
        for(auto* Frame:{SideJamb,Head})
        {
            if(FrameSurface)Frame->SetMaterial(0,FrameSurface);
            Frame->SetVisibleInSceneCaptureOnly(true);
        }
    }
    // Light the enamel on the same side from which the camera and player see the door.
    auto* Light=NewObject<UPointLightComponent>(this);
    Light->SetupAttachment(Room);
    Light->SetRelativeLocation(ExitPosition+FVector(-225,45,290));
    Light->SetLightColor(FLinearColor(.84f,.91f,1.f));
    Light->SetIntensity(12000.f);
    Light->SetAttenuationRadius(740.f);
    Light->SetCastShadows(false);
    Light->RegisterComponent();
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_PROJECTION_SOURCE pieces=%d width=%.0f height=%.0f thickness=%.0f material=%s"),
        DoorPieces.Num(),EscapeWidth,EscapeHeight,EscapeThickness,*GetPathNameSafe(Material));
}

bool AKMWednesdayNoiseRoom::ProjectedDoorMatches(float& PixelError) const
{
    PixelError=-1.f;
    if(DoorPieces.Num()!=2 || !CaptureCamera || !CaptureTarget)return false;
    const FTransform Camera=CaptureCamera->GetComponentTransform();
    const double Focal=CaptureTarget->SizeX*.5/FMath::Tan(FMath::DegreesToRadians(CaptureCamera->FOVAngle*.5));
    const double HalfWidth=CaptureTarget->SizeX*.5, HalfHeight=CaptureTarget->SizeY*.5;
    double LargestGap=0.;
    for(const FVector2D& Point:Rip)
    {
        FVector2D Projected[2];
        const FVector Anchor(EscapeThickness*.5,Point.Y*EscapeWidth,Point.X*EscapeHeight);
        for(int32 Side=0;Side<2;++Side)
        {
            const FVector At=Camera.InverseTransformPosition(DoorPieces[Side]->GetComponentTransform().TransformPosition(Anchor));
            if(At.X<=1.)return false;
            const FVector2D Pixels(At.Y*Focal/At.X,At.Z*Focal/At.X);
            if(FMath::Abs(Pixels.X)>HalfWidth-5. || FMath::Abs(Pixels.Y)>HalfHeight-5.)return false;
            Projected[Side]=Pixels;
        }
        LargestGap=FMath::Max(LargestGap,FVector2D::Distance(Projected[0],Projected[1]));
    }
    PixelError=LargestGap;
    return LargestGap<=4.7;
}

void AKMWednesdayNoiseRoom::ShowRebuiltDoor()
{
    if(!Door || !Room)return;
    const FVector Hinge=Room->GetComponentTransform().TransformPosition(
        ExitPosition+DoorFacing.RotateVector({0,EscapeWidth*.5,0}));
    const FTransform Transform(DoorFacing,Hinge);
    EscapeDoor=GetWorld()->SpawnActorDeferred<AKMRuleDoor>(AKMRuleDoor::StaticClass(),Transform,this,nullptr,
        ESpawnActorCollisionHandlingMethod::AlwaysSpawn);
    if(!EscapeDoor)return;
    const auto* Mount=DoorMount(*Door);
    EscapeDoor->Action=EKMEditableAction::Door;
    EscapeDoor->DoorWidth=EscapeWidth;
    EscapeDoor->DoorHeight=EscapeHeight;
    EscapeDoor->DoorOpenAngle=96.f;
    EscapeDoor->bOpenAwayFromPlayer=true;
    EscapeDoor->LeafMaterial=Mount && Mount->LeafMaterial ? Mount->LeafMaterial.Get():Door->Visual->GetMaterial(0);
    EscapeDoor->CompletionFact=TEXT("wed.noise.door.used");
    EscapeDoor->CompletionCue=TEXT("DoorLatch");
    EscapeDoor->DoorCloseCue=TEXT("MetalDoorHit");
#if WITH_EDITOR
    EscapeDoor->SetActorLabel(TEXT("Wednesday noise escape door"));
#endif
    UGameplayStatics::FinishSpawningActor(EscapeDoor,Transform);
    EscapeDoor->Visual->SetRelativeScale3D({EscapeThickness/100.,EscapeWidth/100.,EscapeHeight/100.});
    EscapeDoor->SetDoorOpen(false,true);
    // The stock cube grips are replaced by the lever set below; they keep their trace collision.
    for(auto* Grip:{EscapeDoor->HandleInside.Get(),EscapeDoor->HandleOutside.Get()})
        if(Grip)Grip->SetVisibility(false);

    const double W=EscapeWidth,H=EscapeHeight;
    // Unscaled mount at the leaf centre so the fittings swing with the leaf.
    auto* LeafMount=NewObject<USceneComponent>(this);
    LeafMount->SetupAttachment(EscapeDoor->Visual);
    LeafMount->SetAbsolute(false,false,true);
    LeafMount->RegisterComponent();
    LeafMount->SetWorldScale3D(FVector::OneVector);
    LeafMount->SetRelativeLocation(FVector::ZeroVector);
    DressDoorLeaf(*LeafMount,{0,0,-H*.5},W,H,EscapeThickness,-W,W,false,EscapeDoor->LeafMaterial,&EscapeDressing);

    UMaterialInterface* FrameSurface=Mount && Mount->FrameMaterial ? Mount->FrameMaterial.Get():nullptr;
    const auto Trim=[&](const FVector& Offset,const FVector& Size,bool bSolid)
    {
        auto* Frame=Part(*Room,Cube,ExitPosition+Offset,Size/100.,8,FLinearColor(.075f,.088f,.087f));
        if(FrameSurface)Frame->SetMaterial(0,FrameSurface);
        if(bSolid)Frame->SetCollisionProfileName(TEXT("BlockAll"));
        EscapeDressing.Add(Frame);
    };
    Trim({0,-(W+Jamb)*.5,H*.5},{FrameDepth,Jamb,H},true);
    Trim({0,(W+Jamb)*.5,H*.5},{FrameDepth,Jamb,H},true);
    Trim({0,0,H+Jamb*.5},{FrameDepth,W+2.*Jamb,Jamb},true);
    Trim({0,0,.8},{FrameDepth,W,1.6},false);
    // Casing on both faces reads as a door set into a wall rather than a slab.
    for(const double Face:{-1.,1.})
    {
        const double X=Face*(FrameDepth*.5+1.);
        Trim({X,-(W*.5+Jamb+4.5),(H+Jamb+9.)*.5},{2.,9.,H+Jamb+9.},false);
        Trim({X,W*.5+Jamb+4.5,(H+Jamb+9.)*.5},{2.,9.,H+Jamb+9.},false);
        Trim({X,0,H+Jamb+4.5},{2.,W+2.*Jamb+18.,9.},false);
    }
    SetupCorridorWindow();
    for(auto& Piece:DoorPieces)Piece->SetVisibility(false,true);
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_REAL_DOOR class=%s closed=%d width=%.0f height=%.0f thickness=%.0f"),
        *GetNameSafe(EscapeDoor->GetClass()),EscapeDoor->IsClosed(),EscapeWidth,EscapeHeight,EscapeThickness);
}

bool AKMWednesdayNoiseRoom::CrossedEscapeDoor(const FVector& Relative)
{
    const FVector Previous=PreviousEscapePosition;
    PreviousEscapePosition=Relative;
    if(!EscapeDoor || !EscapeDoor->bDoorOpen || EscapeDoor->IsMoving())return false;
    const double A=Previous.X-ExitPosition.X,B=Relative.X-ExitPosition.X;
    if((A<0.)==(B<0.))return false;
    const FVector Crossing=FMath::Lerp(Previous,Relative,A/(A-B));
    return FMath::Abs(Crossing.Y-ExitPosition.Y)<EscapeWidth*.45 && Crossing.Z<EscapeHeight-13.;
}

void AKMWednesdayNoiseRoom::DressDoorLeaf(USceneComponent& Parent,const FVector& Origin,double W,double H,double T,
    double MinY,double MaxY,bool bCaptureOnly,UMaterialInterface* Leaf,TArray<TObjectPtr<UPrimitiveComponent>>* Track)
{
    // Door-local space: X through the leaf, Y across with the handle edge at -W/2, Z up from the threshold.
    const auto Finish=[&](UPrimitiveComponent* Component)
    {
        if(bCaptureOnly)Component->SetVisibleInSceneCaptureOnly(true);
        if(Track)Track->Add(Component);
    };
    const auto Box=[&](FVector Center,FVector Size,const FLinearColor& Tint,UMaterialInterface* Surface)->UStaticMeshComponent*
    {
        const double Y0=FMath::Max(Center.Y-Size.Y*.5,MinY),Y1=FMath::Min(Center.Y+Size.Y*.5,MaxY);
        if(Y1-Y0<1.)return nullptr;
        Center.Y=(Y0+Y1)*.5;
        Size.Y=Y1-Y0;
        auto* Component=Part(Parent,Cube,Origin+Center,Size/100.,8,Tint);
        if(Surface)Component->SetMaterial(0,Surface);
        Finish(Component);
        return Component;
    };
    const FLinearColor Metal(.105f,.098f,.088f),Brass(.30f,.22f,.11f),Plate(.24f,.22f,.18f);
    const double Face=T*.5;
    const double HandleY=-W*.5+12.,NumberY=W*.22;
    for(const double Side:{-1.,1.})
    {
        // Four raised panels split by a centre stile, as on an ordinary panel door.
        const FVector4 Panels[]={FVector4(-W*.5+14.,-15.,128.,H-22.),FVector4(-W*.5+14.,-15.,24.,112.),FVector4(18.,W*.5-14.,128.,H-22.),FVector4(18.,W*.5-14.,24.,112.)};
        for(const FVector4& P:Panels)
            Box({Side*(Face+.6),(P.X+P.Y)*.5,(P.Z+P.W)*.5},{1.2,P.Y-P.X,P.W-P.Z},Metal,Leaf);
        Box({Side*(Face+.3),0.,12.},{.6,W-10.,20.},Metal,nullptr);
        // Lever handle: rose, neck and bar pointing toward the hinge.
        Box({Side*(Face+.8),HandleY,100.},{1.6,6.,18.},Metal,nullptr);
        Box({Side*(Face+3.),HandleY,105.},{3.,2.2,2.2},Metal,nullptr);
        Box({Side*(Face+5.),HandleY+6.,105.},{2.2,14.,2.4},Metal,nullptr);
        if(NumberY>=MinY && NumberY<=MaxY)
        {
            auto* Lens=Part(Parent,Sphere,Origin+FVector(Side*(Face+.2),NumberY,158.),{.012,.026,.026},8,Brass);
            Finish(Lens);
        }
    }
    // Digital lock and the room number face the corridor side (+X).
    Box({Face+1.6,HandleY,142.},{3.2,7.5,15.},Metal,nullptr);
    Box({Face+3.3,HandleY,143.},{.4,5.,8.},FLinearColor(.045f,.05f,.052f),nullptr);
    Box({Face+3.4,HandleY,149.5},{.3,1.,1.},FLinearColor(.9f,.05f,.03f),nullptr);
    if(Box({Face+.4,NumberY,186.},{.8,18.,7.5},Plate,nullptr))
    {
        auto* Number=NewObject<UTextRenderComponent>(this);
        Number->SetupAttachment(&Parent);
        Number->SetRelativeLocation(Origin+FVector(Face+.95,NumberY,186.));
        Number->SetText(FText::FromString(TEXT("203")));
        Number->SetHorizontalAlignment(EHTA_Center);
        Number->SetVerticalAlignment(EVRTA_TextCenter);
        Number->SetWorldSize(5.5f);
        Number->SetTextRenderColor(FColor(24,20,16));
        Number->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Number->SetCastShadow(false);
        Number->RegisterComponent();
        Finish(Number);
    }
}

void AKMWednesdayNoiseRoom::SetupCorridorWindow()
{
    if(CorridorWindow || !CorridorMaterial || !Door || !Room)return;
    CorridorWindow=Part(*Room,Plane,ExitPosition+FVector(0,0,EscapeHeight*.5f),{(EscapeHeight-2.)/100.,(EscapeWidth-2.)/100.,1},8,FLinearColor::White);
    CorridorWindow->SetRelativeRotation(FRotator(90,0,0));
    CorridorView=CorridorWindow->CreateDynamicMaterialInstance(0,CorridorMaterial);
    CorridorWindow->SetVisibility(false);
    FIntPoint Size(1280,720);
    if(GEngine && GEngine->GameViewport)
    {
        FVector2D Viewport;
        GEngine->GameViewport->GetViewportSize(Viewport);
        if(Viewport.X>8.)Size=FIntPoint(FMath::Max(640,int32(Viewport.X*.6)),FMath::Max(360,int32(Viewport.Y*.6)));
    }
    CorridorTarget=NewObject<UTextureRenderTarget2D>(this);
    CorridorTarget->RenderTargetFormat=RTF_RGBA8;
    CorridorTarget->InitAutoFormat(Size.X,Size.Y);
    CorridorCapture=NewObject<USceneCaptureComponent2D>(this);
    CorridorCapture->SetupAttachment(RootComponent);
    CorridorCapture->SetUsingAbsoluteLocation(true);
    CorridorCapture->SetUsingAbsoluteRotation(true);
    CorridorCapture->bCaptureEveryFrame=false;
    CorridorCapture->bCaptureOnMovement=false;
    CorridorCapture->CaptureSource=SCS_FinalColorLDR;
    CorridorCapture->TextureTarget=CorridorTarget;
    CorridorCapture->ShowFlags.SetPostProcessMaterial(false);
    CorridorCapture->HiddenActors.Add(this);
    CorridorCapture->HiddenActors.Add(Door);
    CorridorCapture->bOverride_CustomNearClippingPlane=true;
    auto& Settings=CorridorCapture->PostProcessSettings;
    Settings.bOverride_AutoExposureMethod=true;
    Settings.AutoExposureMethod=AEM_Manual;
    Settings.bOverride_AutoExposureApplyPhysicalCameraExposure=true;
    Settings.AutoExposureApplyPhysicalCameraExposure=false;
    Settings.bOverride_AutoExposureBias=true;
    Settings.AutoExposureBias=CorridorExposureBias;
    CorridorCapture->PostProcessBlendWeight=1.f;
    CorridorCapture->RegisterComponent();
    if(CorridorView)CorridorView->SetTextureParameterValue(TEXT("Corridor"),CorridorTarget);
    if(CaptureCamera)CaptureCamera->HideComponent(CorridorWindow);
    UE_LOG(LogTemp,Display,TEXT("KM_NOISE_CORRIDOR_WINDOW_READY target=%dx%d"),Size.X,Size.Y);
}

void AKMWednesdayNoiseRoom::UpdateCorridorWindow(AKMStoryCharacter& Player)
{
    if(!CorridorWindow || !CorridorCapture || !Room || !Door)return;
    const bool bShow=Stage==EStage::Room && EscapeDoor && (EscapeDoor->bDoorOpen || EscapeDoor->IsMoving());
    if(CorridorWindow->IsVisible()!=bShow)
    {
        CorridorWindow->SetVisibility(bShow);
        UE_LOG(LogTemp,Display,TEXT("KM_NOISE_CORRIDOR_WINDOW shown=%d"),bShow);
    }
    auto* Controller=Cast<APlayerController>(Player.GetController());
    if(!bShow || !Controller || !Player.Camera)return;
    // Map the player's eye from the escape doorway to 203's doorway: the far side of the
    // escape door is the corridor, the player's side is the inside of 203.
    const FVector Eye=Player.Camera->GetComponentLocation();
    const FQuat Aim=Controller->GetControlRotation().Quaternion();
    const FTransform& RoomTransform=Room->GetComponentTransform();
    const FVector EscapeFloor=RoomTransform.TransformPosition(ExitPosition);
    const FVector EscapeNormal=RoomTransform.TransformVectorNoScale(FVector::ForwardVector);
    const FVector Beyond=FVector::DotProduct(Eye-EscapeFloor,EscapeNormal)>=0. ? -EscapeNormal:EscapeNormal;
    const FTransform Escape(FRotationMatrix::MakeFromXZ(Beyond,FVector::UpVector).ToQuat(),EscapeFloor);
    const FVector RealNormal=Door->GetActorForwardVector();
    const FVector RealFloor=Door->GetActorTransform().TransformPosition({0,-Door->DoorWidth*.5f,0});
    const FVector Outward=FVector::DotProduct(PullStart-RealFloor,RealNormal)>=0. ? RealNormal:-RealNormal;
    const FTransform Real(FRotationMatrix::MakeFromXZ(Outward,FVector::UpVector).ToQuat(),RealFloor);
    CorridorCapture->SetWorldLocationAndRotation(Real.TransformPosition(Escape.InverseTransformPosition(Eye)),
        Real.TransformRotation(Escape.InverseTransformRotation(Aim)));
    CorridorCapture->FOVAngle=Controller->PlayerCameraManager ? Controller->PlayerCameraManager->GetFOVAngle():90.f;
    // Clip what lies between the lens and the doorway, i.e. the inside of 203.
    const FVector View=Aim.GetForwardVector();
    double Nearest=TNumericLimits<double>::Max();
    for(const double Across:{-.5,.5})
        for(const double Up:{0.,1.})
            Nearest=FMath::Min(Nearest,FVector::DotProduct(
                Escape.TransformPosition({0.,Across*EscapeWidth,Up*EscapeHeight})-Eye,View));
    CorridorCapture->CustomNearClippingPlane=FMath::Max(10.,Nearest-8.);
    CorridorCapture->CaptureScene();
}
