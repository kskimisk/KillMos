#include "KMWednesdayMop.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ConstructorHelpers.h"

AKMWednesdayMop::AKMWednesdayMop()
{
    static ConstructorHelpers::FObjectFinder<UStaticMesh> PadMesh(TEXT("/Engine/BasicShapes/Cube"));
    static ConstructorHelpers::FObjectFinder<UStaticMesh> PoleMesh(TEXT("/Engine/BasicShapes/Cylinder"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> PadMaterial(TEXT("/Game/Story/Week35/Monday/Laundry/M_LaundryEnamel"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> PoleMaterial(TEXT("/Game/Story/Week35/Monday/Laundry/M_LaundrySteel"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> GripMaterial(TEXT("/Game/Story/Week35/Monday/Laundry/M_LaundrySeal"));
    InteractionMesh=PadMesh.Object;
    InteractionMaterial=PadMaterial.Object;
    Shaft=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Shaft"));
    Grip=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Grip"));
    for(UStaticMeshComponent* Part : {Shaft.Get(),Grip.Get()})
    {
        Part->SetupAttachment(GetRootComponent());
        Part->SetStaticMesh(PoleMesh.Object);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    }
    Shaft->SetRelativeLocation(FVector(0,0,2));
    Shaft->SetRelativeScale3D(FVector(.023,.023,1.12));
    Shaft->SetMaterial(0,PoleMaterial.Object);
    Grip->SetRelativeLocation(FVector(0,0,51));
    Grip->SetRelativeScale3D(FVector(.035,.035,.17));
    Grip->SetMaterial(0,GripMaterial.Object);
    bShowInHands=true;
}

void AKMWednesdayMop::ShapePad()
{
    Visual->SetRelativeLocation(FVector(0,0,-55));
    Visual->SetRelativeScale3D(FVector(.12,.36,.033));
}

void AKMWednesdayMop::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    ShapePad();
}

void AKMWednesdayMop::BeginPlay()
{
    Super::BeginPlay();
    ShapePad();
}

bool AKMWednesdayMop::UseIndependently(AKMStoryMode* Mode)
{
    if(!Super::UseIndependently(Mode))return false;
    SetActorRelativeLocation(FVector(57,33,-43));
    SetActorRelativeRotation(FRotator(30,0,3));
    return true;
}

void AKMWednesdayMop::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(!IsCarried())return;
    auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
    if(!Mode || !Mode->QuestFlow)return;
    if(Mode->QuestFlow->GetFact(TEXT("wed.work.wiping"))>0)
    {
        WipeSeconds+=DeltaSeconds;
        const float Sweep=FMath::Sin(WipeSeconds*10.f);
        SetActorRelativeLocation(FVector(67,25+Sweep*16,-53));
        SetActorRelativeRotation(FRotator(36,0,6+Sweep*8));
    }
    else if(WipeSeconds>0.f)
    {
        WipeSeconds=0.f;
        SetActorRelativeLocation(FVector(57,33,-43));
        SetActorRelativeRotation(FRotator(30,0,3));
    }
}
