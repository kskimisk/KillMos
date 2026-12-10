#include "KMSharedLayout.h"
#include "KMStoryEditableProp.h"
#include "KMVillaBlockout.h"
#include "KMRuleEscape.h"
#include "KMStoryCharacter.h"
#include "KMStoryMode.h"
#include "Components/StaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "Engine/LevelStreamingAlwaysLoaded.h"
#include "EngineUtils.h"
#include "Kismet/GameplayStatics.h"
#include "UObject/UnrealType.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#if WITH_EDITOR
#include "EditorLevelUtils.h"
#include "Misc/PackageName.h"
#endif

AKMSharedVisual::AKMSharedVisual()
{RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("SharedVisualRoot"));RootComponent->SetMobility(EComponentMobility::Movable);}
UStaticMeshComponent* AKMSharedVisual::AddMeshPart(UStaticMesh* Mesh,FTransform WorldPlacement,const TArray<UMaterialInterface*>& Materials,FName CollisionProfile,bool Visible,bool Shadow)
{
 auto* C=NewObject<UStaticMeshComponent>(this,NAME_None,RF_Transactional);AddInstanceComponent(C);C->SetupAttachment(RootComponent);C->SetMobility(EComponentMobility::Movable);
 C->SetStaticMesh(Mesh);for(int32 I=0;I<Materials.Num();++I)if(Materials[I])C->SetMaterial(I,Materials[I]);C->SetCollisionProfileName(CollisionProfile);C->SetVisibility(Visible);C->SetCastShadow(Shadow);
 C->SetWorldTransform(WorldPlacement);MeshParts.Add(C);return C;
}
ULightComponentBase* AKMSharedVisual::AddLightPart(TSubclassOf<ULightComponentBase> LightClass,FTransform WorldPlacement)
{
 if(!LightClass)return nullptr;auto* C=NewObject<ULightComponentBase>(this,LightClass,NAME_None,RF_Transactional);AddInstanceComponent(C);C->SetupAttachment(RootComponent);C->SetMobility(EComponentMobility::Movable);C->SetWorldTransform(WorldPlacement);LightParts.Add(C);return C;
}
void AKMSharedVisual::RegisterParts()
{for(auto& C:MeshParts)if(C && !C->IsRegistered())C->RegisterComponent();for(auto& C:LightParts)if(C && !C->IsRegistered())C->RegisterComponent();}
void AKMSharedVisual::PostInitializeComponents()
{RegisterParts();Super::PostInitializeComponents();}

UKMSharedPlacementComponent* UKMSharedPlacementComponent::BindActor(AActor* Target,FName Id,FTransform Relative)
{
 if(!Target)return nullptr;
 auto* C=Target->FindComponentByClass<UKMSharedPlacementComponent>();
 if(!C)
 {
  C=NewObject<UKMSharedPlacementComponent>(Target,TEXT("SharedLayoutAttachment"),RF_Transactional);
  Target->AddInstanceComponent(C);C->RegisterComponent();
 }
 C->SourceId=Id;C->LocalPlacement=Relative;C->bInitialized=false;return C;
}
FTransform UKMSharedPlacementComponent::SourceTransform() const
{
 if(auto* A=Cast<AKMSharedLayoutAnchor>(SourceActor.Get()))return A->BindingTransform();
 return SourceActor.IsValid()?SourceActor->GetActorTransform():FTransform::Identity;
}
void UKMSharedPlacementComponent::DisableProxyRendering()
{
 if(!bVisualProxy || !GetOwner())return;
 TArray<UStaticMeshComponent*> Meshes;GetOwner()->GetComponents(Meshes);
 for(auto* C:Meshes){C->SetStaticMesh(nullptr);C->SetCollisionEnabled(ECollisionEnabled::NoCollision);}
 TArray<ULightComponentBase*> Lights;GetOwner()->GetComponents(Lights);
 for(auto* C:Lights)C->SetVisibility(false);
 bAppliedProxy=true;
}
void UKMSharedPlacementComponent::InitializeBinding(AActor* Source,bool bEditor)
{
 SourceActor=Source;bInitialized=false;bAppliedProxy=false;
 if(!Source || !GetOwner())return;
 if(bVisualProxy && GetOwner()->GetRootComponent())GetOwner()->GetRootComponent()->SetMobility(EComponentMobility::Movable);
 ApplyPlacement(bEditor);bInitialized=true;
 // Do not hide the actor: quest controllers still own its visibility state.
 DisableProxyRendering();
}
void UKMSharedPlacementComponent::ApplyPlacement(bool bEditor)
{
 auto* Owner=GetOwner();if(!Owner || !SourceActor.IsValid())return;
 const FTransform Destination=LocalPlacement*SourceTransform();
 if(!Owner->GetActorTransform().Equals(Destination,.001f))
 {
#if WITH_EDITOR
  if(bEditor)Owner->Modify();
#endif
  Owner->SetActorTransform(Destination,false,nullptr,ETeleportType::TeleportPhysics);
 }
 if(bDoorDimensions)if(auto* Mount=Cast<AKMSharedLayoutAnchor>(SourceActor.Get()))
 {
  if(auto* Door=Cast<AKMStoryEditableProp>(Owner))
  {
   bool Changed=!FMath::IsNearlyEqual(Door->DoorWidth,Mount->DoorWidth) || !FMath::IsNearlyEqual(Door->DoorHeight,Mount->DoorHeight);
   Door->DoorWidth=Mount->DoorWidth;Door->DoorHeight=Mount->DoorHeight;
   if(Mount->LeafMaterial)
   {
    if(auto* Sliding=Cast<AKMVillaBlockoutDoor>(Door)){Changed|=Sliding->BlockoutMaterial!=Mount->LeafMaterial;Sliding->BlockoutMaterial=Mount->LeafMaterial;}
    else if(auto* Rule=Cast<AKMRuleDoor>(Door)){Changed|=Rule->LeafMaterial!=Mount->LeafMaterial;Rule->LeafMaterial=Mount->LeafMaterial;}
    else {Changed|=Door->InteractionMaterial!=Mount->LeafMaterial;Door->InteractionMaterial=Mount->LeafMaterial;}
   }
   if(Changed || !bInitialized)
   {
    Door->RefreshAppearance();
    if(auto* Sliding=Cast<AKMVillaBlockoutDoor>(Door))Sliding->RefreshBlockout();
    else if(auto* Rule=Cast<AKMRuleDoor>(Door))Rule->RefreshRuleLeaf();
   }
   ApplyLeafMaterial();
   Mount->PreviewLeaf->SetVisibility(false);
  }
 }
 LastSource=SourceTransform();LastOwner=Owner->GetActorTransform();
}
void UKMSharedPlacementComponent::ApplyLeafMaterial()
{
 auto* Mount=Cast<AKMSharedLayoutAnchor>(SourceActor.Get());auto* Door=Cast<AKMStoryEditableProp>(GetOwner());
 if(!bDoorDimensions || !Mount || !Door)return;
 if(Mount->LeafPresentationMesh)
 {
  if(!MountedLeafVisual)
  {
   MountedLeafVisual=NewObject<UStaticMeshComponent>(Door,NAME_None,RF_Transient|RF_DuplicateTransient|RF_TextExportTransient);
   MountedLeafVisual->SetupAttachment(Door->Visual);
   MountedLeafVisual->SetMobility(EComponentMobility::Movable);
   MountedLeafVisual->SetAbsolute(false,false,true);
   MountedLeafVisual->SetCollisionProfileName(TEXT("NoCollision"));
   MountedLeafVisual->SetCanEverAffectNavigation(false);
   MountedLeafVisual->SetStaticMesh(Mount->LeafPresentationMesh);
   MountedLeafVisual->RegisterComponent();
  }
  else if(MountedLeafVisual->GetStaticMesh()!=Mount->LeafPresentationMesh)
   MountedLeafVisual->SetStaticMesh(Mount->LeafPresentationMesh);
  // Blockout doors rebuild their components in BeginPlay and can hide an already mounted leaf.
  MountedLeafVisual->SetVisibility(true,false);
  const FVector Scale=FVector(1,Door->DoorWidth/100.f,Door->DoorHeight/225.f)*Door->GetActorScale3D();
  if(!MountedLeafVisual->GetComponentScale().Equals(Scale))MountedLeafVisual->SetWorldScale3D(Scale);
  for(auto* Original:{Door->Visual.Get(),Door->DoorDetail.Get(),Door->HandleInside.Get(),Door->HandleOutside.Get()})
   if(Original && Original->IsVisible())Original->SetVisibility(false,false);
  return;
 }
 if(MountedLeafVisual)
 {
  MountedLeafVisual->DestroyComponent();MountedLeafVisual=nullptr;
  Door->RefreshAppearance();
  if(auto* Sliding=Cast<AKMVillaBlockoutDoor>(Door))Sliding->RefreshBlockout();
  else if(auto* Rule=Cast<AKMRuleDoor>(Door))Rule->RefreshRuleLeaf();
 }
 if(!Mount->LeafMaterial)return;
 for(auto* Leaf:{Door->Visual.Get(),Door->DoorDetail.Get()})if(Leaf && Leaf->GetMaterial(0)!=Mount->LeafMaterial)Leaf->SetMaterial(0,Mount->LeafMaterial);
}
void UKMSharedPlacementComponent::UpdateBinding(bool bEditor)
{
 auto* Owner=GetOwner();auto* Source=SourceActor.Get();if(!Owner || !Source)return;
 if(bEditor)
 {
  // Moving the source propagates; moving an event actor edits its own offset.
  if(!SourceTransform().Equals(LastSource,.001f)){ApplyPlacement(true);return;}
  if(!Owner->GetActorTransform().Equals(LastOwner,.001f))
  {
#if WITH_EDITOR
   Modify();
#endif
   LocalPlacement=Owner->GetActorTransform().GetRelativeTransform(SourceTransform());LastOwner=Owner->GetActorTransform();
  }
  if(bDoorDimensions)ApplyPlacement(true);
  return;
 }
 ApplyLeafMaterial();
 if(!bAppliedProxy)DisableProxyRendering();
 if(bMirrorTransform && !Source->GetActorTransform().Equals(Owner->GetActorTransform(),.001f))
 {
  if(FParse::Param(FCommandLine::Get(),TEXT("KMSharedAudit")) && (SourceId.ToString().Contains(TEXT("F1_flightA_step_1")) || SourceId.ToString().Contains(TEXT("night_sky"))))
   UE_LOG(LogTemp,Display,TEXT("KM_SHARED_MIRROR id=%s sourceActor=%s source=%s owner=%s ownerclass=%s root=%s ownerTransform=%s lastOwner=%s"),*SourceId.ToString(),*Source->GetName(),*Source->GetActorTransform().ToString(),*Owner->GetName(),*Owner->GetClass()->GetName(),*GetNameSafe(Owner->GetRootComponent()),*Owner->GetActorTransform().ToString(),*LastOwner.ToString());
  Source->SetActorTransform(Owner->GetActorTransform(),false,nullptr,ETeleportType::TeleportPhysics);
 }
 if(bMirrorVisibility && Source->IsHidden()!=Owner->IsHidden())Source->SetActorHiddenInGame(Owner->IsHidden());
 if(bMirrorCollision && Source->GetActorEnableCollision()!=Owner->GetActorEnableCollision())Source->SetActorEnableCollision(Owner->GetActorEnableCollision());
 if(bMirrorMaterials)
 {
  auto* From=Owner->FindComponentByClass<UStaticMeshComponent>();auto* To=Source->FindComponentByClass<UStaticMeshComponent>();
  if(From && To)for(int32 I=0;I<FMath::Max(From->OverrideMaterials.Num(),To->GetNumMaterials());++I)if(From->GetMaterial(I) && From->GetMaterial(I)!=To->GetMaterial(I))To->SetMaterial(I,From->GetMaterial(I));
 }
 if(bMirrorLight)
 {
  auto* From=Owner->FindComponentByClass<ULightComponentBase>();auto* To=Source->FindComponentByClass<ULightComponentBase>();
  if(From && To && !FMath::IsNearlyEqual(From->Intensity,To->Intensity))
  {
   if(auto* Light=Cast<ULightComponent>(To))Light->SetIntensity(From->Intensity);
   else if(auto* Sky=Cast<USkyLightComponent>(To))Sky->SetIntensity(From->Intensity);
  }
 }
}
AKMSharedLayoutAnchor::AKMSharedLayoutAnchor()
{
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("CommonMount"));
 RootComponent->SetMobility(EComponentMobility::Static);
 auto Add=[&](const TCHAR* Name){auto* C=CreateDefaultSubobject<UStaticMeshComponent>(Name);C->SetupAttachment(RootComponent);C->SetMobility(EComponentMobility::Static);return C;};
 PreviewLeaf=Add(TEXT("EditorDoorPreview"));FrameHinge=Add(TEXT("DoorFrameHinge"));FrameLatch=Add(TEXT("DoorFrameLatch"));FrameHead=Add(TEXT("DoorFrameHead"));
 PreviewLeaf->SetHiddenInGame(true);PreviewLeaf->SetCollisionEnabled(ECollisionEnabled::NoCollision);
 Sign=CreateDefaultSubobject<UTextRenderComponent>(TEXT("DoorSign"));Sign->SetupAttachment(RootComponent);Sign->SetMobility(EComponentMobility::Static);Sign->SetCollisionEnabled(ECollisionEnabled::NoCollision);
}
FTransform AKMSharedLayoutAnchor::BindingTransform() const
{return FTransform(FQuat::Identity,FVector(0,OpeningShift,0))*GetActorTransform();}
void AKMSharedLayoutAnchor::RefreshAssembly(){OnConstruction(GetActorTransform());}
void AKMSharedLayoutAnchor::OnConstruction(const FTransform& Transform)
{
 Super::OnConstruction(Transform);auto* Cube=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
 auto Part=[&](UStaticMeshComponent* C,FVector At,FVector Size,UMaterialInterface* Material)
 {
  C->SetStaticMesh((bDoorway || bWindowAssembly)?Cube:nullptr);C->SetRelativeLocation(At);C->SetRelativeScale3D(Size/100.f);if(Material)C->SetMaterial(0,Material);
  if(C!=PreviewLeaf)C->SetCollisionProfileName(TEXT("BlockAll"));
 };
 Part(PreviewLeaf,FVector(0,OpeningShift-DoorWidth*.5f,DoorHeight*.5f),FVector(8,DoorWidth,DoorHeight),LeafMaterial);
 if(bDoorway && LeafPresentationMesh)
 {
  PreviewLeaf->SetStaticMesh(LeafPresentationMesh);PreviewLeaf->EmptyOverrideMaterials();
  PreviewLeaf->SetRelativeScale3D(FVector(1,DoorWidth/100.f,DoorHeight/225.f));
 }
 Part(FrameHinge,FVector(0,OpeningShift+4,DoorHeight*.5f),FVector(24,8,DoorHeight),FrameMaterial);
 Part(FrameLatch,FVector(0,OpeningShift-DoorWidth-4,DoorHeight*.5f),FVector(24,8,DoorHeight),FrameMaterial);
 Part(FrameHead,FVector(0,OpeningShift-DoorWidth*.5f,DoorHeight+4),FVector(24,DoorWidth+16,8),FrameMaterial);
 PreviewLeaf->SetHiddenInGame(!bWindowAssembly);PreviewLeaf->SetCollisionEnabled(bWindowAssembly?ECollisionEnabled::QueryAndPhysics:ECollisionEnabled::NoCollision);
 FString Number=SourceId.ToString().RightChop(5);
 const FText Text=!SignText.IsEmpty()?SignText:(bDoorway && Number.IsNumeric()?FText::FromString(Number):FText::GetEmpty());
 Sign->SetText(Text);Sign->SetWorldSize(18);Sign->SetTextRenderColor(FColor(36,43,38));
 Sign->SetRelativeLocation(FVector(bSignOnReverseSide ? -15.f:15.f,OpeningShift-DoorWidth*.5f,DoorHeight+22));
 Sign->SetRelativeRotation(FRotator(0,bSignOnReverseSide ? 180.f:0.f,0));
}
AKMSharedLayoutRoot::AKMSharedLayoutRoot()
{
 RootComponent=CreateDefaultSubobject<USceneComponent>(TEXT("SharedArchitecture"));PrimaryActorTick.bCanEverTick=true;PrimaryActorTick.TickInterval=.05f;
}
void AKMSharedLayoutRoot::RefreshBindings()
{
 Sources.Reset();Bindings.Reset();auto* World=GetWorld();if(!World)return;
 const bool Editor=!World->IsGameWorld();
 for(TActorIterator<AActor> I(World);I;++I)
 {
  FName Id;
  if(auto* Mount=Cast<AKMSharedLayoutAnchor>(*I))Id=Mount->SourceId;
  for(FName Tag:I->Tags)if(Tag.ToString().StartsWith(TEXT("KMCommon:")))Id=FName(*Tag.ToString().RightChop(9));
  if(!Id.IsNone())
  {
   if(Sources.Contains(Id))UE_LOG(LogTemp,Error,TEXT("KM_SHARED_DUPLICATE id=%s"),*Id.ToString());
   Sources.Add(Id,*I);
  }
 }
 int32 Missing=0;TSet<FName> Bound;
 for(TActorIterator<AActor> I(World);I;++I)
 {
  TArray<UKMSharedPlacementComponent*> Components;I->GetComponents(Components);
  for(auto* C:Components)
  {
   AActor* Source=Sources.FindRef(C->SourceId).Get();
   if(!Source){++Missing;UE_LOG(LogTemp,Error,TEXT("KM_SHARED_MISSING id=%s owner=%s"),*C->SourceId.ToString(),*I->GetActorNameOrLabel());continue;}
   C->InitializeBinding(Source,Editor);Bindings.Add(C);Bound.Add(C->SourceId);
  }
 }
 if(!Editor)for(FName Id:HideUnlessBound)if(!Bound.Contains(Id))if(auto* Source=Sources.FindRef(Id).Get()){Source->SetActorHiddenInGame(true);Source->SetActorEnableCollision(false);}
 if(Editor)for(const auto& Pair:Sources)if(auto* Mount=Cast<AKMSharedLayoutAnchor>(Pair.Value.Get()))if(Mount->bDoorway)Mount->PreviewLeaf->SetVisibility(!Bound.Contains(Pair.Key));
 bReady=true;UE_LOG(LogTemp,Display,TEXT("KM_SHARED_LAYOUT_READY sources=%d bindings=%d missing=%d editor=%d"),Sources.Num(),Bindings.Num(),Missing,Editor);
 if(!Editor && FParse::Param(FCommandLine::Get(),TEXT("KMSharedAudit")))
  for(const auto& Pair:Sources)if(Pair.Key.ToString().Contains(TEXT("F1_flightA_step_1")) || Pair.Key.ToString().Contains(TEXT("night_sky")) || Pair.Key.ToString().Contains(TEXT("Annex_outer_right_0")))
   if(auto* Source=Pair.Value.Get())
   {
    TArray<UStaticMeshComponent*> Parts;Source->GetComponents(Parts);
    UE_LOG(LogTemp,Display,TEXT("KM_SHARED_RENDER id=%s actor=%s hidden=%d parts=%d pos=%s"),*Pair.Key.ToString(),*Source->GetClass()->GetName(),Source->IsHidden(),Parts.Num(),*Source->GetActorLocation().ToString());
    for(auto* Part:Parts)UE_LOG(LogTemp,Display,TEXT("KM_SHARED_PART mesh=%s reg=%d visible=%d hidden=%d pos=%s scale=%s"),*GetNameSafe(Part->GetStaticMesh()),Part->IsRegistered(),Part->IsVisible(),Part->bHiddenInGame,*Part->GetComponentLocation().ToString(),*Part->GetComponentScale().ToString());
   }
}
void AKMSharedLayoutRoot::PrepareWorld(UObject* WorldContext)
{
 if(auto* World=WorldContext?WorldContext->GetWorld():nullptr)for(TActorIterator<AKMSharedLayoutRoot> I(World);I;++I)I->RefreshBindings();
}
void AKMSharedLayoutRoot::Tick(float Delta)
{
 Super::Tick(Delta);if(!bReady)RefreshBindings();const bool Editor=GetWorld() && !GetWorld()->IsGameWorld();
 AuditAge+=Delta;
 if(!Editor && !bMaterialAudited && AuditAge>1 && FParse::Param(FCommandLine::Get(),TEXT("KMReviewSourceMaterials")))
 {
  bMaterialAudited=true;
  for(auto& Weak:Bindings)if(auto* C=Weak.Get())if(C->bDoorDimensions)
   if(auto* Mount=Cast<AKMSharedLayoutAnchor>(Sources.FindRef(C->SourceId).Get()))if(Mount->LeafMaterial)
    if(auto* Door=Cast<AKMStoryEditableProp>(C->GetOwner()))
    {
     auto* Leaf=Door->DoorDetail->IsVisible()?Door->DoorDetail.Get():Door->Visual.Get();
     UE_LOG(LogTemp,Display,TEXT("KM_SHARED_MATERIAL_CHECK id=%s render=%s matches=%d"),*C->SourceId.ToString(),*GetNameSafe(Leaf),Leaf->GetMaterial(0)==Mount->LeafMaterial);
    }
 }
 if(!Editor && AuditAge>=AuditNext && FParse::Param(FCommandLine::Get(),TEXT("KMSharedAudit")))
 {
  AuditNext=AuditAge+5;auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
  UE_LOG(LogTemp,Display,TEXT("KM_SHARED_TICK age=%.2f player=%s canact=%d paused=%d ended=%d"),AuditAge,P?*P->GetActorLocation().ToString():TEXT("none"),P?P->CanAct():false,UGameplayStatics::IsGamePaused(this),Mode?int32(Mode->bAuthoredEndingComplete):-1);
  if(AuditAge<7)for(const auto& Pair:Sources)if(Pair.Key.ToString().Contains(TEXT("F1_flightA_step_1")) || Pair.Key.ToString().Contains(TEXT("night_sky")))if(auto* A=Pair.Value.Get())
  {TArray<UStaticMeshComponent*> Parts;A->GetComponents(Parts);for(auto* C:Parts)UE_LOG(LogTemp,Display,TEXT("KM_SHARED_LATE id=%s hidden=%d reg=%d render=%d visible=%d componentHidden=%d main=%d bounds=%s pos=%s scale=%s mesh=%s"),*Pair.Key.ToString(),A->IsHidden(),C->IsRegistered(),C->IsRenderStateCreated(),C->IsVisible(),C->bHiddenInGame,C->bRenderInMainPass,*C->Bounds.Origin.ToString(),*C->GetComponentLocation().ToString(),*C->GetComponentScale().ToString(),*GetNameSafe(C->GetStaticMesh()));}
 }
 for(auto& Weak:Bindings)if(auto* C=Weak.Get())C->UpdateBinding(Editor);
}
void AKMSharedLayoutRoot::EndPlay(const EEndPlayReason::Type Reason)
{Bindings.Reset();Sources.Reset();Super::EndPlay(Reason);}
TArray<AActor*> AKMSharedLayoutRoot::CopyToSharedLevel(UObject* WorldContext,const TArray<AActor*>& Actors,const FString& PackageName)
{
 TArray<AActor*> Copied;
#if WITH_EDITOR
 auto* World=WorldContext?WorldContext->GetWorld():nullptr;if(!World || World->IsGameWorld())return Copied;
 ULevelStreaming* Streaming=nullptr;
 for(auto* S:World->GetStreamingLevels())if(S && S->GetWorldAssetPackageName()==PackageName){Streaming=S;break;}
 if(!Streaming)Streaming=FPackageName::DoesPackageExist(PackageName)?UEditorLevelUtils::AddLevelToWorld(World,*PackageName,ULevelStreamingAlwaysLoaded::StaticClass(),FTransform::Identity):UEditorLevelUtils::CreateNewStreamingLevelForWorld(*World,ULevelStreamingAlwaysLoaded::StaticClass(),FPackageName::LongPackageNameToFilename(PackageName,FPackageName::GetMapPackageExtension()),false,nullptr,false);
 if(Streaming && !Streaming->GetLoadedLevel())World->FlushLevelStreaming(EFlushLevelStreamingType::Full);
 if(!Streaming || !Streaming->GetLoadedLevel()){UE_LOG(LogTemp,Error,TEXT("KM_SHARED_COPY_NO_LEVEL package=%s streaming=%d"),*PackageName,Streaming!=nullptr);return Copied;}
 // Actor templates duplicate instanced components without clipboard/selection,
 // which is also deterministic in an unattended editor commandlet.
 for(auto* Original:Actors)if(IsValid(Original))
 {
  FActorSpawnParameters Params;Params.OverrideLevel=Streaming->GetLoadedLevel();Params.Template=Original;Params.ObjectFlags|=RF_Transactional;Params.OverrideActorGuid=FGuid::NewGuid();
  Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
  if(auto* Clone=World->SpawnActor<AActor>(Original->GetClass(),Original->GetActorTransform(),Params))
  {Clone->SetActorTransform(Original->GetActorTransform(),false,nullptr,ETeleportType::TeleportPhysics);Clone->SetActorLabel(Original->GetActorLabel());Copied.Add(Clone);}
 }
 UE_LOG(LogTemp,Display,TEXT("KM_SHARED_COPY_RESULT package=%s requested=%d out=%d"),*PackageName,Actors.Num(),Copied.Num());
 for(auto* A:Copied)if(A->GetAttachParentActor() && !Copied.Contains(A->GetAttachParentActor()))A->DetachFromActor(FDetachmentTransformRules::KeepWorldTransform);
#endif
 return Copied;
}
AActor* AKMSharedLayoutRoot::PresentationSource(AActor* Actor)
{
 if(auto* C=Actor?Actor->FindComponentByClass<UKMSharedPlacementComponent>():nullptr)return C->PresentationSource();
 return Actor;
}
void AKMSharedLayoutRoot::RenewSharedActorGuids(UObject* WorldContext)
{
#if WITH_EDITOR
 if(auto* World=WorldContext?WorldContext->GetWorld():nullptr)
  for(TActorIterator<AActor> I(World);I;++I)for(FName Tag:I->Tags)if(Tag.ToString().StartsWith(TEXT("KMCommon:")))
  {I->Modify();if(auto* Property=FindFProperty<FStructProperty>(AActor::StaticClass(),TEXT("ActorGuid")))*Property->ContainerPtrToValuePtr<FGuid>(*I)=FGuid::NewGuid();break;}
#endif
}
bool AKMSharedLayoutRoot::AddSharedLevel(UObject* WorldContext,const FString& PackageName)
{
#if WITH_EDITOR
 auto* World=WorldContext?WorldContext->GetWorld():nullptr;
 if(World)for(auto* S:World->GetStreamingLevels())if(S && S->GetWorldAssetPackageName()==PackageName)return true;
 return World && !World->IsGameWorld() && UEditorLevelUtils::AddLevelToWorld(World,*PackageName,ULevelStreamingAlwaysLoaded::StaticClass(),FTransform::Identity)!=nullptr;
#else
 return false;
#endif
}
AActor* AKMSharedLayoutRoot::SpawnSharedActor(UObject* WorldContext,const FString& PackageName,TSubclassOf<AActor> ActorClass,FTransform Transform)
{
#if WITH_EDITOR
 auto* World=WorldContext?WorldContext->GetWorld():nullptr;if(!World || World->IsGameWorld() || !ActorClass)return nullptr;
 ULevelStreaming* Found=nullptr;
 for(auto* S:World->GetStreamingLevels())if(S && S->GetWorldAssetPackageName()==PackageName){Found=S;break;}
 if(!Found || !Found->GetLoadedLevel())return nullptr;
 FActorSpawnParameters Params;Params.OverrideLevel=Found->GetLoadedLevel();Params.ObjectFlags|=RF_Transactional;
 return World->SpawnActor<AActor>(ActorClass,Transform,Params);
#else
 return nullptr;
#endif
}
