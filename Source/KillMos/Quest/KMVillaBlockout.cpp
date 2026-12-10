#include "KMVillaBlockout.h"
#include "KMStoryCharacter.h"
#include "KMCommuteAuthoring.h"
#include "KMSharedLayout.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/CapsuleComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Engine/World.h"
#include "Engine/Canvas.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "InputKeyEventArgs.h"
#include "UnrealClient.h"

AKMVillaBlockoutDoor::AKMVillaBlockoutDoor()
{
 Action=EKMEditableAction::Door;bOneShot=false;DoorOpenAngle=90;
 SlidingGrip=CreateDefaultSubobject<UStaticMeshComponent>(TEXT("SlidingGrip"));
 SlidingGrip->SetupAttachment(RootComponent);
 SlidingGrip->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
}
void AKMVillaBlockoutDoor::Appearance()
{
 TArray<UStaticMeshComponent*> Parts;GetComponents(Parts);
 for(auto* C:Parts)if(C!=Visual && C!=SlidingGrip){C->SetVisibility(false);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);}
 Visual->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube")));
 // Hinged safety sweep in the reusable door uses a 4 cm half-thickness.
 Visual->SetRelativeScale3D(FVector(bSliding ? .04:.08,DoorWidth/100,DoorHeight/100));
 Visual->SetVisibility(true);Visual->SetCollisionProfileName(TEXT("BlockAll"));
 if(BlockoutMaterial)Visual->SetMaterial(0,BlockoutMaterial);
 SlidingGrip->SetRelativeScale3D(FVector(.28,.12,.12));
 SlidingGrip->SetRelativeLocation(FVector(0,-4-SlideDistance*DoorAngle/90,100));
 SlidingGrip->SetVisibility(bSliding);
 SlidingGrip->SetCollisionEnabled(bSliding ? ECollisionEnabled::QueryOnly:ECollisionEnabled::NoCollision);
 SlidingGrip->SetCollisionResponseToAllChannels(ECR_Ignore);SlidingGrip->SetCollisionResponseToChannel(ECC_Visibility,ECR_Block);
 if(BlockoutMaterial)SlidingGrip->SetMaterial(0,BlockoutMaterial);
 UpdateDoorVisual();
}
void AKMVillaBlockoutDoor::OnConstruction(const FTransform& Transform)
{Super::OnConstruction(Transform);Appearance();}
void AKMVillaBlockoutDoor::BeginPlay(){Super::BeginPlay();Appearance();}
void AKMVillaBlockoutDoor::Tick(float Dt)
{
 if(!bSliding){Super::Tick(Dt);return;}
 AActor::Tick(Dt);
 const float Next=FMath::FInterpConstantTo(DoorAngle,bDoorOpen ? DoorOpenAngle:0.f,Dt,120);
 const FVector Local(0,-DoorWidth*.5f-SlideDistance*Next/90,DoorHeight*.5f);
 FCollisionObjectQueryParams Objects;Objects.AddObjectTypesToQuery(ECC_Pawn);
 bDoorBlocked=GetWorld()->OverlapAnyTestByObjectType(GetActorTransform().TransformPosition(Local),GetActorQuat(),Objects,FCollisionShape::MakeBox(FVector(2,DoorWidth*.5f,DoorHeight*.5f)));
 if(bDoorBlocked)return;
 DoorAngle=Next;Visual->SetRelativeLocation(Local);Visual->SetRelativeRotation(FRotator::ZeroRotator);
 SlidingGrip->SetRelativeLocation(FVector(0,-4-SlideDistance*DoorAngle/90,100));
}
FVector AKMVillaBlockoutDoor::FocusLocation(const FVector& ViewFrom) const
{
 if(!bSliding)return Super::FocusLocation(ViewFrom);
 const float Side=GetActorTransform().InverseTransformPosition(ViewFrom).X>0 ? 13.5f:-13.5f;
 return GetActorTransform().TransformPosition(FVector(Side,-4-SlideDistance*DoorAngle/90,100));
}

