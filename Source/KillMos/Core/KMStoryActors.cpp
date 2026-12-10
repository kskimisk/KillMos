#include "KMStoryActors.h"
#include "KMStoryMode.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Kismet/GameplayStatics.h"

namespace
{
const TCHAR* Cube = TEXT("/Engine/BasicShapes/Cube.Cube");
UStaticMeshComponent* Shape(AActor* Owner, FName Name, const TCHAR* Asset, FVector Position, FVector Size, FLinearColor Tint, bool Solid = false)
{
    auto* Mesh = Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
    Mesh->SetupAttachment(Owner->GetRootComponent());
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, Asset));
    Mesh->SetRelativeLocation(Position);
    Mesh->SetRelativeScale3D(Size / 100.f);
    Mesh->SetCollisionProfileName(Solid ? TEXT("BlockAll") : TEXT("NoCollision"));
    Mesh->ComponentTags.Add(FName(*Tint.ToString()));
    Mesh->SetMaterial(0, LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/Story/M_StorySurface.M_StorySurface")));
    return Mesh;
}
UStaticMeshComponent* Furnish(AActor* Owner,FName Name,const TCHAR* Asset,FVector Position,FRotator Rotation=FRotator::ZeroRotator)
{
    auto* Mesh=Owner->CreateDefaultSubobject<UStaticMeshComponent>(Name);
    Mesh->SetupAttachment(Owner->GetRootComponent());
    const FString Path=FString::Printf(TEXT("/Game/Story/Interior/SM_Story%s.SM_Story%s"),Asset,Asset);
    Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*Path));
    Mesh->SetRelativeLocation(Position); Mesh->SetRelativeRotation(Rotation);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    // The authored vertex palette contains the surface colours; don't tint it again.
    return Mesh;
}
void ColorMeshes(AActor* Actor)
{
    TArray<UStaticMeshComponent*> Meshes;
    Actor->GetComponents(Meshes);
    for (auto* Mesh : Meshes)
    {
        FLinearColor Color=FLinearColor::White;
        if (!Mesh->ComponentTags.IsEmpty() && Color.InitFromString(Mesh->ComponentTags[0].ToString()))
            if (auto* Mat = Mesh->CreateDynamicMaterialInstance(0)) Mat->SetVectorParameterValue(TEXT("Tint"),Color);
    }
}
}

AKMStoryPropActor::AKMStoryPropActor()
{
    PrimaryActorTick.bCanEverTick=true;
    RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
    Visual=Shape(this,TEXT("Visual"),Cube,FVector::ZeroVector,{1,1,.7},FLinearColor(.01,.01,.01));
    Patch=Shape(this,TEXT("TapePatch"),Cube,{0,-1,0},{6,.3,3.2},FLinearColor(.52,.4,.19));
    Patch->SetRelativeRotation({12,0,0});
    Patch->SetVisibility(false);
    Backing=Shape(this,TEXT("FrayedScreen"),Cube,{0,.8,0},{8,.3,10},FLinearColor(.7,.69,.56));
    for(int I=0; I<6; ++I)
    {
        auto* Fray=Shape(this,FName(*FString::Printf(TEXT("TornEdge%d"),I)),Cube,
            {(I%2 ? 1.f:-1.f)*(.6f+(I/2)*.35f),-.25f,-.8f+(I/2)*.8f},{1.6f,.18f,.13f},FLinearColor(.09,.08,.06));
        Fray->SetRelativeRotation({I%2 ? 25.f:-25.f,0,0}); Frays.Add(Fray);
    }
    for(int I=0; I<12; ++I)
    {
        auto* Detail=Shape(this,FName(*FString::Printf(TEXT("BreachSurface%d"),I)),Cube,
            FVector::ZeroVector,{.1,.1,.1},FLinearColor(.23,.27,.25));
        Detail->SetVisibility(false); SurfaceDetails.Add(Detail);
    }
    HandleInside=Shape(this,TEXT("InsideHandle"),Cube,{-13,28,145},{3,12,18},FLinearColor(.65,.63,.5));
    HandleOutside=Shape(this,TEXT("OutsideHandle"),Cube,{13,28,145},{3,12,18},FLinearColor(.65,.63,.5));
    HandleInside->SetVisibility(false); HandleOutside->SetVisibility(false);
    DoorDetail=Furnish(this,TEXT("DoorDetail"),TEXT("Door"),FVector::ZeroVector);
    DoorDetail->SetVisibility(false);
}
void AKMStoryPropActor::Configure(EKMStoryProp InKind)
{
    Kind=InKind;
    Backing->SetVisibility(Kind==EKMStoryProp::Breach);
    for(UStaticMeshComponent* Fray:Frays) Fray->SetVisibility(Kind==EKMStoryProp::Breach);
    if (Kind==EKMStoryProp::Tape || Kind==EKMStoryProp::Spray)
    {
        const TCHAR* Asset=Kind==EKMStoryProp::Tape ? TEXT("TapeRoll"):TEXT("SprayCan");
        const FString Path=FString::Printf(TEXT("/Game/Story/Interior/SM_Story%s.SM_Story%s"),Asset,Asset);
        Visual->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,*Path));
        Visual->SetRelativeScale3D(FVector::OneVector); Visual->ComponentTags.Empty();
    }
    if (Kind==EKMStoryProp::Bed || Kind==EKMStoryProp::Lamp) Visual->SetVisibility(false);
    if(Kind==EKMStoryProp::Door || Kind==EKMStoryProp::Exit)
    {
        HandleInside->SetVisibility(true); HandleOutside->SetVisibility(true);
        if(Kind==EKMStoryProp::Exit)
        {
            HandleInside->SetRelativeLocation({-13,-5,145});
            HandleOutside->SetRelativeLocation({13,-5,145});
        }
        Visual->SetRelativeLocation({0,-DoorWidth*.5f,DoorHeight*.5f}); Visual->SetRelativeScale3D({.06,DoorWidth/100.f,DoorHeight/100.f});
        DoorDetail->SetRelativeScale3D({1,DoorWidth/200.f,DoorHeight/230.f});
        HandleInside->SetVisibility(false); HandleOutside->SetVisibility(false);
        Visual->SetCollisionProfileName(TEXT("BlockAll"));
        Visual->SetVisibility(false); DoorDetail->SetVisibility(true);
    }
    ColorMeshes(this);
    if (Kind==EKMStoryProp::Tape || Kind==EKMStoryProp::Spray)
        if (auto* Mat=Visual->CreateDynamicMaterialInstance(0)) Mat->SetVectorParameterValue(TEXT("Tint"),Kind==EKMStoryProp::Tape ? FLinearColor(.72,.58,.22) : FLinearColor(.14,.37,.27));
}
void AKMStoryPropActor::ShowSeal()
{
    Patch->SetVisibility(true); Visual->SetVisibility(false);
    for(UStaticMeshComponent* Fray:Frays) Fray->SetVisibility(false);
}


void AKMStoryPropActor::SetDoorOpen(bool Open,bool Instant)
{
    bDoorOpen=Open;
    if(Instant) { DoorAngle=Open ? DoorOpenAngle:0.f; bDoorBlocked=false; UpdateDoorVisual(); }
}
void AKMStoryPropActor::Tick(float Dt)
{
    Super::Tick(Dt);
    if(Kind!=EKMStoryProp::Door && Kind!=EKMStoryProp::Exit) return;
    const float NextAngle=FMath::FInterpConstantTo(DoorAngle,bDoorOpen ? DoorOpenAngle:0.f,Dt,120);
    const FQuat LocalRotation=FRotator(0,NextAngle,0).Quaternion();
    const FQuat Rotation=GetActorQuat()*LocalRotation;
    const FVector Center=GetActorTransform().TransformPosition(LocalRotation.RotateVector(FVector(0,-DoorWidth*.5f,DoorHeight*.5f)));
    // A blocked leaf stays open/moving until the player steps out of its sweep.
    FCollisionObjectQueryParams Objects; Objects.AddObjectTypesToQuery(ECC_Pawn);
    bDoorBlocked=GetWorld()->OverlapAnyTestByObjectType(Center,Rotation,Objects,FCollisionShape::MakeBox(FVector(4,DoorWidth*.5f,DoorHeight*.5f)*GetActorScale3D().GetAbs()));
    if(bDoorBlocked) return;
    const bool JustClosed=FMath::Abs(DoorAngle)>.1f && FMath::Abs(NextAngle)<=.1f;
    DoorAngle=NextAngle;
    UpdateDoorVisual();
    if(JustClosed && !DoorCloseCue.IsNone())
        if(auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>()) Mode->PlayCue(*DoorCloseCue.ToString(),FocusLocation(),.4f);
}

FVector AKMStoryPropActor::FocusLocation(const FVector& ViewFrom) const
{
    const FVector LocalView=GetActorTransform().InverseTransformPosition(ViewFrom);
    return Kind==EKMStoryProp::Door || Kind==EKMStoryProp::Exit ? GetActorTransform().TransformPosition(FRotator(0,DoorAngle,0).RotateVector(FVector(LocalView.X>0 ? 8.f:-8.f,-DoorWidth*.5f,DoorHeight*.5f))):GetActorLocation();
}

void AKMStoryPropActor::UpdateDoorVisual()
{
    const FRotator Rotation(0,DoorAngle,0);
    Visual->SetRelativeLocation(Rotation.RotateVector({0,-DoorWidth*.5f,DoorHeight*.5f}));
    Visual->SetRelativeRotation(Rotation);
    DoorDetail->SetRelativeLocation(FVector::ZeroVector);
    DoorDetail->SetRelativeRotation(Rotation);
}
