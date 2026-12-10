#include "KMVisualEncounter.h"

#include "KMStoryCharacter.h"
#include "KMStoryMode.h"
#include "KMQuestFlow.h"
#include "Camera/CameraComponent.h"
#include "Components/SpotLightComponent.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/GameplayStatics.h"
#include "Sound/SoundBase.h"

AKMVisualEncounter::AKMVisualEncounter()
{
 PrimaryActorTick.bCanEverTick=true;
 PrimaryActorTick.TickInterval=.033f;
 SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Scene")));
 Light=CreateDefaultSubobject<USpotLightComponent>(TEXT("WorkLight"));
 Light->SetupAttachment(GetRootComponent());
 Light->SetMobility(EComponentMobility::Movable);
 Light->SetVisibility(false);
 Light->SetIntensity(2700);
 Light->SetAttenuationRadius(690);
 Light->SetInnerConeAngle(26);
 Light->SetOuterConeAngle(49);
 Light->SetCastShadows(true);
 Light->SetLightColor(FLinearColor(1.f,.89f,.72f));
}

void AKMVisualEncounter::BeginPlay()
{
 Super::BeginPlay();
 for (const AActor* Piece : Pieces)
  Origins.Add(Piece ? Piece->GetActorTransform() : FTransform::Identity);
 if (Encounter==EKMEncounterKind::Visitor || Encounter==EKMEncounterKind::WorkLight)
  for (int32 Index=0; Index<Pieces.Num(); ++Index) Show(Index, false);
 if (Encounter==EKMEncounterKind::RainWindow)
 {
  Show(1, false);
  Show(2, false);
  Show(3, false);
 }
}

void AKMVisualEncounter::Tick(float Delta)
{
 Super::Tick(Delta);
 auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 auto* Player=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
 if (!Mode || !Player || !Mode->QuestFlow) return;
 auto Fact=[Mode](FName Name) {return !Name.IsNone() && Mode->QuestFlow->GetFact(Name)>0;};
 if (!ActiveFact.IsNone() && !Fact(ActiveFact))
 {
  if (Encounter==EKMEncounterKind::RainWindow && Pieces.IsValidIndex(0) && Pieces[0])
  {
   const FRotator Opening=Origins[0].Rotator();
   const FRotator Closed=Opening+FRotator(0,-48.f,0);
   Pieces[0]->SetActorRotation(FMath::RInterpTo(Pieces[0]->GetActorRotation(),
                                Fact(ReadyFact) ? Closed : Opening,Delta,6.f));
  }
  return;
 }
 if (!bWasActive)
 {
  bWasActive=true;
  UE_LOG(LogTemp, Display, TEXT("KM_VISUAL_BEGIN %s"), *GetName());
 }
 Age+=Delta;
 const bool bActed=Fact(ActionFact);
 const bool bFinished=Fact(FinalFact);
 switch (Encounter)
 {
 case EKMEncounterKind::WorkLight: WorkLight(*Player,bActed,bFinished,Delta); break;
 case EKMEncounterKind::Visitor: Visitor(*Player); break;
 case EKMEncounterKind::RainWindow: RainWindow(bActed,Delta); break;
 case EKMEncounterKind::Restaurant: Restaurant(*Player,bActed,bFinished,Delta); break;
 case EKMEncounterKind::Core: Core(*Mode,*Player,bActed,bFinished,Delta); break;
 }
}

void AKMVisualEncounter::MovePiece(int32 Index, FVector Destination)
{
 if (Pieces.IsValidIndex(Index) && Pieces[Index]) Pieces[Index]->SetActorLocation(Destination);
}

void AKMVisualEncounter::Show(int32 Index, bool bVisible, bool bSolid)
{
 if (!Pieces.IsValidIndex(Index) || !Pieces[Index]) return;
 AActor* Piece=Pieces[Index];
 if (Piece->IsHidden()==bVisible)
 {
  Piece->SetActorHiddenInGame(!bVisible);
  TArray<AActor*> AttachedPieces;
  Piece->GetAttachedActors(AttachedPieces,true,true);
  for (AActor* Attached : AttachedPieces) Attached->SetActorHiddenInGame(!bVisible);
 }
 if (Piece->GetActorEnableCollision()!=(bVisible && bSolid)) Piece->SetActorEnableCollision(bVisible && bSolid);
}

void AKMVisualEncounter::Retreat(AKMStoryCharacter& Player)
{
 if (Recovery && Player.CanControlStoryWorld())
 {
  Player.GetCharacterMovement()->StopMovementImmediately();
  Player.TeleportTo(Recovery->GetActorLocation(),Recovery->GetActorRotation(),false,true);
  if (AController* Controller=Player.GetController()) Controller->SetControlRotation(Recovery->GetActorRotation());
 }
}

void AKMVisualEncounter::WorkLight(AKMStoryCharacter& Player, bool bActed, bool bFinished, float Delta)
{
 Light->SetVisibility(!bFinished);
 if (bFinished)
 {
  for (int32 Index=0; Index<Pieces.Num(); ++Index) Show(Index,false);
  SetActorTickEnabled(false);
  return;
 }
 if (bActed)
 {
  const FRotator View=Player.Camera->GetComponentRotation();
  Light->SetWorldLocation(Player.Camera->GetComponentLocation()+View.RotateVector(FVector(22,19,-25)));
  Light->SetWorldRotation(FRotator(FMath::Clamp(View.Pitch-28.f,-67.f,-20.f),View.Yaw,0));
 }
 else Light->SetWorldLocationAndRotation(GetActorLocation(),GetActorRotation());
 Show(0,true);
 const float Radius=bActed ? 690.f : 337.f;
 if (Light->AttenuationRadius!=Radius) Light->SetAttenuationRadius(Radius);
 const FVector Direction=Light->GetForwardVector();
 for (int32 Index=1; Index<Pieces.Num(); ++Index)
 {
  if (!Pieces[Index]) continue;
  const FVector Origin=Origins[Index].GetLocation();
  const FVector Offset=Origin-Light->GetComponentLocation();
  const bool bLit=Offset.Size()<Radius-32.f && FVector::DotProduct(Direction,Offset.GetSafeNormal())>.60f;
  const float Target=Origin.Z+(bLit ? -67.f : 0.f);
  FVector Location=Origin;
  Location.Z=FMath::FInterpTo(Pieces[Index]->GetActorLocation().Z,Target,Delta,bLit ? 8.f : 2.5f);
  Show(Index,true);
  MovePiece(Index,Location);
  if (!bActed && !bLit && FVector::Dist2D(Player.GetActorLocation(),Origin)<52 &&
      FMath::Abs(Player.GetActorLocation().Z-Origin.Z-60)<85) Retreat(Player);
 }
 if (bActed && Pieces.IsValidIndex(0) && Pieces[0])
 {
  MovePiece(0,Light->GetComponentLocation()+Player.Camera->GetRightVector()*15.f);
  Pieces[0]->SetActorRotation(Light->GetComponentRotation());
 }
}

void AKMVisualEncounter::Visitor(AKMStoryCharacter& Player)
{
 const float Pull=FMath::SmoothStep(0.f,1.f,FMath::Clamp((Age-7.f)/3.f,0.f,1.f));
 for (int32 Index=0; Index<Pieces.Num(); ++Index)
 {
  if (!Pieces[Index]) continue;
  const FVector Origin=Origins[Index].GetLocation();
  const float Sway=FMath::Sin(Age*3.f+Index)*12.f*(1.f-Pull);
  MovePiece(Index,Origin+Alternate*Pull+FVector(Sway,0,-90.f*Pull));
  Show(Index,Pull<1.f);
 }
 if (Sound && LastBeat==INDEX_NONE)
 {
  LastBeat=0;
  UGameplayStatics::PlaySoundAtLocation(this,Sound,GetActorLocation(),.6f);
 }
 if (Pull<1.f && FVector::Dist2D(Player.GetActorLocation(),GetActorLocation())<65.f) Retreat(Player);
 if (Pull>=1.f) SetActorTickEnabled(false);
}

void AKMVisualEncounter::RainWindow(bool bClosed,float Delta)
{
 const float Gust=.42f*FMath::Square(FMath::Max(0.f,FMath::Sin(Age*1.55f)));
 Blend=FMath::FInterpTo(Blend,bClosed ? 1.f : Gust,Delta,bClosed ? 7.f : 5.f);
 if (Pieces.IsValidIndex(0) && Pieces[0])
 {
  const FRotator Opening=Origins[0].Rotator();
  Pieces[0]->SetActorRotation(Opening+FRotator(0,-48.f*Blend,0));
 }
 if (Origins.IsValidIndex(1))
 {
  MovePiece(1,Origins[1].GetLocation()+Alternate*Blend);
  Show(1,Blend<.87f,true);
 }
 if (Origins.IsValidIndex(2))
 {
  MovePiece(2,Origins[2].GetLocation()+FVector(0,0,-FMath::Fmod(Age*91.f,28.f)));
  Show(2,Blend<.78f);
 }
 if (Origins.IsValidIndex(3))
 {
  MovePiece(3,Origins[3].GetLocation()+FVector(FMath::Sin(Age*.65f)*16.f,0,0));
  Show(3,Blend<.78f);
 }
 if (bClosed && Blend>.995f) SetActorTickEnabled(false);
}

void AKMVisualEncounter::Restaurant(AKMStoryCharacter& Player, bool bTaken, bool bDecoy, float Delta)
{
 if (Origins.Num()<4) return;
 const float Time=FMath::Fmod(Age,9.f);
 if (bDecoy && DecoyUntil==0.f) DecoyUntil=Age+4.f;
 const float Goal=bTaken || Age<DecoyUntil || Time>=3.6f ? 1.f : 0.f;
 Blend=FMath::FInterpTo(Blend,Goal,Delta,4.5f);
 const FVector Organ=FMath::Lerp(Origins[0].GetLocation(),Alternate,Blend);
 MovePiece(0,Organ);
 Show(0,true,Blend<.62f);
 MovePiece(1,Origins[1].GetLocation()+FVector(0,0,FMath::Sin(Age*37.f)*1.7f));
 MovePiece(2,Origins[2].GetLocation()+GetActorQuat().RotateVector(FVector(0,FMath::Sin(Age*37.f)*2.f,0)));
 Show(1,!bTaken);
 Show(2,true);
 const bool bPlateTime=Time>3.3f && Time<5.6f;
 MovePiece(3,Origins[3].GetLocation()+FVector(0,0,bPlateTime ? FMath::Sin(Age*36.f)*5.f:0.f));
 const int32 Beat=FMath::FloorToInt(Age/9.f);
 if (bPlateTime && Beat!=LastBeat && Sound)
 {
  LastBeat=Beat;
  UGameplayStatics::PlaySoundAtLocation(this,Sound,Origins[3].GetLocation(),.65f);
 }
 if (Blend<.61f && FVector::Dist2D(Player.GetActorLocation(),Organ)<88.f) Retreat(Player);
}

void AKMVisualEncounter::Core(AKMStoryMode& Mode,AKMStoryCharacter& Player,bool bSevered,bool bFinished,float Delta)
{
 if (Origins.Num()<4) return;
 const float Cycle=FMath::Fmod(Age,6.5f);
 const float Packet=FMath::Clamp((Cycle-.5f)/2.1f,0.f,1.f);
 if (!bSevered) MovePiece(0,FMath::Lerp(Origins[0].GetLocation(),Origins[1].GetLocation(),Packet));
 Show(0,!bSevered && !bFinished && Packet<1.f);
 Show(1,!bFinished);
 const float Gap=bSevered ? 37.f : 37.f*(1.f-FMath::SmoothStep(0.f,1.f,FMath::Clamp((Cycle-2.5f)/.55f,0.f,1.f)));
 const FVector OpeningOffset=GetActorQuat().RotateVector(FVector(0,Gap,0));
 MovePiece(1,Origins[1].GetLocation()+OpeningOffset);
 MovePiece(2,Origins[2].GetLocation()-OpeningOffset);
 Show(2,!bFinished);
 Show(4,!bSevered && !bFinished);
 const float Push=FMath::SmoothStep(0.f,1.f,FMath::Clamp((Cycle-3.6f)/2.1f,0.f,1.f));
 const FVector Wave=FMath::Lerp(Origins[3].GetLocation(),Alternate,Push);
 MovePiece(3,Wave);
 Show(3,!bSevered && Cycle>3.5f && Cycle<6.25f);
 if (!bSevered && Cycle>4.4f && Cycle<6.15f && FVector::Dist2D(Player.GetActorLocation(),Wave)<88.f) Retreat(Player);
 if (bSevered && !ReadyFact.IsNone() && Mode.QuestFlow->GetFact(ReadyFact)==0)
 {
  Blend+=Delta;
  if (Blend>.75f) Mode.QuestFlow->SetFact(ReadyFact,1);
 }
}
