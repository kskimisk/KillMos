#include "Tests/KMGameplayReview.h"
#include "KMCommuteAuthoring.h"
#include "KMQuestScenes.h"
#include "KMStoryMessenger.h"
#include "KMPhoneDocuments.h"
#include "KMStorySave.h"
#include "Framework/Application/SlateApplication.h"
#include "KMSiteAuthoring.h"
#include "KMEvasionAuthoring.h"
#include "KMStoryCharacter.h"
#include "KMQuestFlow.h"
#include "AudioMixerBlueprintLibrary.h"
#include "AudioDeviceManager.h"
#include "AudioMixerDevice.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/LightComponent.h"
#include "Dom/JsonObject.h"
#include "Engine/GameViewportClient.h"
#include "Slate/SceneViewport.h"
#include "Widgets/SWindow.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/PlayerInput.h"
#include "InputCoreTypes.h"
#include "ImageUtils.h"
#include "InputKeyEventArgs.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/CommandLine.h"
#include "Misc/App.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/Parse.h"
#include "Misc/ScopeExit.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "DynamicRHI.h"
#include "RHIStats.h"
#include "HAL/FileManager.h"

namespace
{

void CaptureReviewFrame(UWorld* World, const FString& Filename)
{
 if(World->WorldType != EWorldType::PIE)
 {
  FScreenshotRequest::RequestScreenshot(Filename, true, false);
  return;
 }

 UGameViewportClient* Client = World->GetGameViewport();
 if(!Client || !Client->Viewport)
 {
  UE_LOG(LogTemp, Error, TEXT("KM_REVIEW_CAPTURE_FAILED no PIE viewport: %s"), *Filename);
  return;
 }

 // The editor and PIE share FScreenshotRequest. Listen to this game's draw
 // instead: OnDrawn fires after its player camera and Canvas HUD have rendered.
 TSharedRef<FDelegateHandle> Handle = MakeShared<FDelegateHandle>();
 *Handle = Client->OnDrawn().AddWeakLambda(Client, [Client, Handle, Filename]()
 {
  ON_SCOPE_EXIT { Client->OnDrawn().Remove(*Handle); };
  FViewport* Viewport = Client->Viewport;
  if(!Viewport || Viewport->GetClient() != Client)
  {
   UE_LOG(LogTemp, Error, TEXT("KM_REVIEW_CAPTURE_FAILED game viewport changed: %s"), *Filename);
   return;
  }
  const FIntPoint Size = Viewport->GetSizeXY();
  TArray<FColor> Pixels;
  if(Size.X <= 0 || Size.Y <= 0 || !GetViewportScreenShot(Viewport, Pixels, FIntRect(0, 0, Size.X, Size.Y)) ||
     Pixels.Num() != int64(Size.X) * Size.Y)
  {
   UE_LOG(LogTemp, Error, TEXT("KM_REVIEW_CAPTURE_FAILED could not read PIE frame: %s"), *Filename);
   return;
  }
  for(FColor& Pixel : Pixels) Pixel.A = 255;
  TArray64<uint8> Png;
  FImageUtils::PNGCompressImageArray(Size.X, Size.Y, Pixels, Png);
  IFileManager::Get().MakeDirectory(*FPaths::GetPath(Filename), true);
  if(Png.IsEmpty() || !FFileHelper::SaveArrayToFile(Png, *Filename))
  {
   UE_LOG(LogTemp, Error, TEXT("KM_REVIEW_CAPTURE_FAILED could not write %s"), *Filename);
   return;
  }
  UE_LOG(LogTemp, Display, TEXT("KM_REVIEW_CAPTURE_PIE %dx%d %s"), Size.X, Size.Y, *Filename);
 });
}
}

AKMGameplayReview::AKMGameplayReview()
{
 PrimaryActorTick.bCanEverTick=true;
 PrimaryActorTick.bTickEvenWhenPaused=true;
}
void AKMGameplayReview::BeginPlay()
{
 Super::BeginPlay(); FString Relative,Body;
 if(!FParse::Value(FCommandLine::Get(),TEXT("KMGameplayRoute="),Relative)) {SetActorTickEnabled(false);return;}
 FString Path=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/Relative);
 if(!FPaths::IsUnderDirectory(Path,FPaths::ConvertRelativePathToFull(FPaths::ProjectDir())) || !FFileHelper::LoadFileToString(Body,*Path)) {Finish(false,TEXT("invalid route file"));return;}
 TSharedPtr<FJsonObject> ScreenConfig;
 if(FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body),ScreenConfig))
 {
  FString Command;
  if(ScreenConfig->TryGetStringField(TEXT("screen_commands"),Command))
  {
   ScreenCommandPath=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/Command);
   if(!FPaths::IsUnderDirectory(ScreenCommandPath,FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir())))
   {Finish(false,TEXT("screen input path outside Saved"));return;}
   ScreenAckPath=FPaths::GetPath(ScreenCommandPath)/TEXT("ack.json");
   ScreenConfig->TryGetBoolField(TEXT("pause_between_inputs"),bScreenPauseBetween);
   // Screen inspection uses explicit relative camera commands. Physical mouse
   // movement in other desktop work must not silently steer this review.
   if(auto* ScreenPC=UGameplayStatics::GetPlayerController(this,0))ScreenPC->SetIgnoreLookInput(true);
   UE_LOG(LogTemp,Display,TEXT("KM_SCREEN_INSPECTION relative_input_only=1 route_coordinates=0 quest_writes=0 time_rate=1"));
  }
 }
 TSharedPtr<FJsonObject> Root;
 if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body),Root) || !Root.IsValid()) {Finish(false,TEXT("invalid route JSON"));return;}
 const FString Map=UGameplayStatics::GetCurrentLevelName(this,true);
 const TArray<TSharedPtr<FJsonValue>>* Found=nullptr;
 if(!Root->TryGetArrayField(Map,Found)) {Finish(false,TEXT("no route for map ")+Map);return;}
 Steps=*Found;
 FString MetricsPath;
 if(FParse::Value(FCommandLine::Get(),TEXT("KMReviewMetricsDir="),MetricsPath))
 {
  MetricsDirectory=FPaths::ConvertRelativePathToFull(FPaths::ProjectDir()/MetricsPath);
  if(!FPaths::IsUnderDirectory(MetricsDirectory,FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir())))MetricsDirectory.Empty();
  else IFileManager::Get().MakeDirectory(*MetricsDirectory,true);
 }
 float ReviewRate=1;
 if(FParse::Value(FCommandLine::Get(),TEXT("KMReviewRate="),ReviewRate))
  UGameplayStatics::SetGlobalTimeDilation(this,FMath::Clamp(ReviewRate,1.f,4.f));
 if(auto* P=UGameplayStatics::GetPlayerPawn(this,0)) Previous=P->GetActorLocation();
 UE_LOG(LogTemp,Display,TEXT("KM_GAMEPLAY_REVIEW_START map=%s steps=%d normal_input=1 teleport=0 forced_facts=0"),*Map,Steps.Num());
 if(FParse::Param(FCommandLine::Get(),TEXT("KMReviewAudio")))
 {
  // A hidden review window is unfocused. Keep its recorder audible without
  // changing normal play, user preferences, story state or the source assets.
  FApp::SetUnfocusedVolumeMultiplier(1.f);
  FApp::SetVolumeMultiplier(1.f);
  UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_AUDIO_FOCUS volume=%.2f unfocused=%.2f"),FApp::GetVolumeMultiplier(),FApp::GetUnfocusedVolumeMultiplier());
  AudioName=TEXT("Gameplay-")+Map;
  // A recorded silence still occupies time in the video. Keep this dedicated
  // review mix clock running across quiet beats until the WAV is closed.
  if(auto* Device=FAudioDeviceManager::GetAudioMixerDeviceFromWorldContext(this))
  {
   USoundSubmix& Main=Device->GetMainSubmixObject();
   Device->SetSubmixAutoDisable(&Main,false);
  }
  UAudioMixerBlueprintLibrary::StartRecordingOutput(this,900.f);bRecording=true;
  UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_AUDIO_START utc=%s"),*FDateTime::UtcNow().ToIso8601());
 }
}
void AKMGameplayReview::ReleaseKey()
{
 if(HeldKey.IsValid()) if(auto* PC=UGameplayStatics::GetPlayerController(this,0)) PC->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,HeldKey,IE_Released,0.0f,false,FPlatformTime::Cycles64()));
 HeldKey=FKey();ReleaseAt=0;
}
void AKMGameplayReview::Press(const FKey& Key,float Duration)
{
 ReleaseKey();HeldKey=Key;ReleaseAt=Age+Duration;
 if(auto* PC=UGameplayStatics::GetPlayerController(this,0)) PC->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,Key,IE_Pressed,1.0f,false,FPlatformTime::Cycles64()));
}
void AKMGameplayReview::EndPlay(const EEndPlayReason::Type Reason)
{
 const auto HeldScreenKeys=ScreenHeld;for(FKey Key:HeldScreenKeys)ScreenKey(Key,false);
 ReleaseKey();
 if(!MetricsDirectory.IsEmpty() && MeasuredFrameMs.Num())
 {
  const FString Map=UGameplayStatics::GetCurrentLevelName(this,true);
  FString Raw=TEXT("frame_ms,gpu_ms\n");Raw.Reserve(MeasuredFrameMs.Num()*25);
  for(int32 I=0;I<MeasuredFrameMs.Num();++I)Raw+=FString::Printf(TEXT("%.4f,%.4f\n"),MeasuredFrameMs[I],MeasuredGpuMs[I]);
  FFileHelper::SaveStringToFile(Raw,*(MetricsDirectory/(Map+FString::Printf(TEXT("-%llu-frames.csv"),GFrameCounter))),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
  MeasuredFrameMs.Sort();MeasuredGpuMs.Sort();const int32 P95=int32((MeasuredFrameMs.Num()-1)*.95);
  UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_METRICS map=%s frames=%d frame_p95_ms=%.4f frame_max_ms=%.4f gpu_p95_ms=%.4f gpu_max_ms=%.4f scope=after_first_three_seconds_includes_captures"),*Map,MeasuredFrameMs.Num(),MeasuredFrameMs[P95],MeasuredFrameMs.Last(),MeasuredGpuMs[P95],MeasuredGpuMs.Last());
 }
 if(bRecording)
 {
  UAudioMixerBlueprintLibrary::StopRecordingOutput(this,EAudioRecordingExportType::WavFile,AudioName,FPaths::ConvertRelativePathToFull(FPaths::ProjectSavedDir()/TEXT("PlayReview-2026-11-06")));
  if(auto* Device=FAudioDeviceManager::GetAudioMixerDeviceFromWorldContext(this))
  {
   USoundSubmix& Main=Device->GetMainSubmixObject();
   Device->SetSubmixAutoDisable(&Main,Main.bAutoDisable);
  }
  bRecording=false;
 }
 Super::EndPlay(Reason);
}
void AKMGameplayReview::Finish(bool Success,const FString& Reason)
{
 if(bFinished)return;bFinished=true;ReleaseKey();
 if(Success) {UE_LOG(LogTemp,Display,TEXT("KM_GAMEPLAY_REVIEW_PASS seconds=%.2f %s"),Age,*Reason);}
 else {UE_LOG(LogTemp,Error,TEXT("KM_GAMEPLAY_REVIEW_FAIL step=%d waypoint=%d seconds=%.2f %s"),Step,Waypoint,Age,*Reason);}
 if(Success && FParse::Param(FCommandLine::Get(),TEXT("KMReviewHandoff")))
 {
  UGameplayStatics::SetGlobalTimeDilation(this,1.f);
  SetActorTickEnabled(false);
  if(auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0))) P->GetCharacterMovement()->StopMovementImmediately();
  if(auto* PC=UGameplayStatics::GetPlayerController(this,0)) PC->SetInputMode(FInputModeGameOnly());
  if(auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>(); M && !M->ActiveConversation.IsValid())
   M->SayStoryText(NAME_None,TEXT("현장 확인 준비 완료. 자동 이동이 끝났습니다. WASD와 마우스로 직접 확인하세요."),8.f);
  UE_LOG(LogTemp,Display,TEXT("KM_GAMEPLAY_REVIEW_HANDOFF map=%s rate=1 normal_control=1"),*UGameplayStatics::GetCurrentLevelName(this,true));
  return;
 }
 UKismetSystemLibrary::QuitGame(this,nullptr,EQuitPreference::Quit,false);
}
void AKMGameplayReview::Tick(float Dt)
{
 Super::Tick(Dt);if(bFinished)return;
 if(UGameplayStatics::IsGamePaused(this))
 {
  auto* Player=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
  FString CloseKey;
  if(!Player || !Player->HasLaundryRuleNote() || !Steps.IsValidIndex(Step) ||
     !Steps[Step]->AsObject()->TryGetStringField(TEXT("laundry_note_close"),CloseKey))return;
  const double RealNow=FPlatformTime::Seconds();
  if(LaundryNoteProbeStarted==0.)
  {
   ReleaseKey();
   LaundryNoteProbeStarted=RealNow;
   LaundryNoteWorldTime=GetWorld()->GetTimeSeconds();
   LaundryNotePawnLocation=Player->GetActorLocation();
  }
  if(CompletedLaundryNoteStep==Step)
  {
   if(RealNow-LaundryNoteProbeStarted>2.)Finish(false,TEXT("laundry rule input did not unpause the game"));
   return;
  }
  if(RealNow-LaundryNoteProbeStarted<.65)return;
  if(!FMath::IsNearlyEqual(double(GetWorld()->GetTimeSeconds()),LaundryNoteWorldTime,.0001) ||
     !Player->GetActorLocation().Equals(LaundryNotePawnLocation,.01))
  {Finish(false,TEXT("laundry rule did not freeze world time and player location"));return;}
  const FString Shot=Steps[Step]->AsObject()->GetStringField(TEXT("laundry_note_shot"));
  CaptureReviewFrame(GetWorld(),FPaths::ProjectSavedDir()/TEXT("PlayReview/DoorWallWalk")/(Shot+TEXT(".png")));
  UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_LAUNDRY_RULE shot=%s frozen_seconds=%.2f close=%s"),
         *Shot,RealNow-LaundryNoteProbeStarted,*CloseKey);
  CompletedLaundryNoteStep=Step;
  Press(FKey(*CloseKey),.1f);
  return;
 }
 LaundryNoteProbeStarted=0.;
 Age+=Dt;StepAge+=Dt;
 if(!MetricsDirectory.IsEmpty() && Age>=3 && MeasuredFrameMs.Num()<500000)
 {MeasuredFrameMs.Add(FApp::GetDeltaTime()*1000.f);MeasuredGpuMs.Add(FPlatformTime::ToMilliseconds(RHIGetGPUFrameCycles()));}
 if(ReleaseAt>0 && Age>=ReleaseAt) ReleaseKey();
 if(!ScreenCommandPath.IsEmpty()) {TickScreenInput(Dt);return;}
 if(Age<3)return;
 auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 auto* P=Cast<AKMStoryCharacter>(UGameplayStatics::GetPlayerPawn(this,0));
 auto* PC=UGameplayStatics::GetPlayerController(this,0);
 if(!M || !M->QuestFlow || !P || !PC)return;
 // Route reviews use the same document-event keys as a player. Screen-driven
 // inspection returns above and never automatically accepts phone interactions.
 FString ReviewPhone;
 const bool KeepPhone=Steps.IsValidIndex(Step) && Steps[Step]->AsObject()->TryGetStringField(TEXT("phone"),ReviewPhone);
 const bool bDocumentStep=Steps.IsValidIndex(Step) && Steps[Step]->AsObject()->HasField(TEXT("phone_page"));
 if(P->PhoneDocuments->IsOpen() && !bDocumentStep && !(KeepPhone && (P->PhoneDocuments->Page()==EKMPhoneDocumentPage::Home || P->PhoneDocuments->Page()==EKMPhoneDocumentPage::Gallery)))
 {
  ReleaseKey();P->GetCharacterMovement()->StopMovementImmediately();
  if(Age>=NextInput)
  {
   auto* Phone=P->PhoneDocuments.Get();
   if(Phone->Page()!=EKMPhoneDocumentPage::Capture || Phone->CanCapture())
   {
    const FKey K=Phone->Page()==EKMPhoneDocumentPage::Capture?EKeys::F:EKeys::Escape;
    UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_PHONE_KEY %s"),*K.ToString());
    FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(K,FModifierKeysState(),0,false,0,0));
    FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(K,FModifierKeysState(),0,false,0,0));
    NextInput=Age+.4f;
   }
  }
  return;
 }
 const bool bDoorAudit=FParse::Param(FCommandLine::Get(),TEXT("KMReviewDoorAudit"));
 if (Step == 0 && !bLoggedCaptureWindow && GetWorld()->WorldType == EWorldType::PIE && FParse::Param(FCommandLine::Get(),TEXT("KMReviewWindow")))
 {
  UGameViewportClient* Client = GetWorld()->GetGameViewport();
  FSceneViewport* Viewport = Client ? Client->GetGameViewport() : nullptr;
  const TSharedPtr<SWindow> Window = Client ? Client->GetWindow() : nullptr;
  if (Viewport && Window.IsValid() && Window->GetNativeWindow().IsValid())
  {
   const FGeometry& Geometry = Viewport->GetCachedGeometry();
   const FVector2D Start = Geometry.LocalToAbsolute(FVector2D::ZeroVector);
   const FVector2D End = Geometry.LocalToAbsolute(Geometry.GetLocalSize());
   if (End.X - Start.X > 100 && End.Y - Start.Y > 100)
   {
    UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_WINDOW hwnd=%llu rect=%d,%d,%d,%d"),uint64(UPTRINT(Window->GetNativeWindow()->GetOSWindowHandle())),
     FMath::RoundToInt(Start.X),FMath::RoundToInt(Start.Y),FMath::RoundToInt(End.X),FMath::RoundToInt(End.Y));
    bLoggedCaptureWindow = true;
   }
  }
 }
 const bool bArtAudit=FParse::Param(FCommandLine::Get(),TEXT("KMReviewArt"));
 const FString CaptureDirectory=FPaths::ProjectSavedDir()/(bArtAudit ? TEXT("PlayReview/DetailedMeshWalk"):
  bDoorAudit ? TEXT("PlayReview/DoorWallWalk"):TEXT("PlayReview-2026-11-06"));
 if(!Steps.IsValidIndex(Step))
 {
  Finish(true,M->QuestFlow->DebugSummary());
  return;
 }
 auto S=Steps[Step]->AsObject();const FName Quest(*S->GetStringField(TEXT("quest")));
 // Optional first-person framing for recorded walks. Movement, door checks,
 // and the final aim required to press F still use the ordinary play path.
 if(FramedStep != Step)
 {
  FramedStep = Step;
  double StepRate=1.;
  if(S->TryGetNumberField(TEXT("review_rate"),StepRate))
  {
   const float Rate=FMath::Clamp(float(StepRate),1.f,4.f);
   UGameplayStatics::SetGlobalTimeDilation(this,Rate);
   UE_LOG(LogTemp,Display,TEXT("KM_GAMEPLAY_REVIEW_RATE quest=%s rate=%.2f"),*Quest.ToString(),Rate);
  }
  FramedActor.Reset();
  FString SubjectLabel;
  if(S->TryGetStringField(TEXT("frame_actor"), SubjectLabel))
  {
   for(TActorIterator<AActor> It(GetWorld()); It; ++It)
   {
    if(It->GetActorNameOrLabel() != SubjectLabel) continue;
    FramedActor = *It;
    break;
   }
   if(!FramedActor.IsValid())
   {
    Finish(false, TEXT("recording subject missing: ") + SubjectLabel);
    return;
   }
  }
 }
 TOptional<FVector> FramingPoint;
 double FirstFramedWaypoint = 0;
 double LastFramedWaypoint = MAX_int32;
 S->TryGetNumberField(TEXT("frame_from_waypoint"), FirstFramedWaypoint);
 S->TryGetNumberField(TEXT("frame_until_waypoint"), LastFramedWaypoint);
 if(Waypoint >= FirstFramedWaypoint && Waypoint <= LastFramedWaypoint)
 {
  if(FramedActor.IsValid() && !FramedActor->IsHidden())
  {
   double Height = 0;
   S->TryGetNumberField(TEXT("frame_height"), Height);
   FramingPoint = FramedActor->GetActorLocation() + FVector(0, 0, Height);
  }
  else
  {
   const TArray<TSharedPtr<FJsonValue>>* Point = nullptr;
   if(S->TryGetArrayField(TEXT("frame_point"), Point) && Point->Num() == 3)
    FramingPoint = FVector((*Point)[0]->AsNumber(), (*Point)[1]->AsNumber(), (*Point)[2]->AsNumber());
  }
 }
 if(FramingPoint.IsSet())
 {
  const FRotator DesiredView = (FramingPoint.GetValue() - P->Camera->GetComponentLocation()).Rotation();
  PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(), DesiredView, Dt, 8.f));
 }
 if(KeepPhone && !P->IsPhoneVisible() && !M->ActiveConversation.IsValid() && !M->QuestFlow->IsQuestComplete(Quest))
 {
  const FKey K=ReviewPhone==TEXT("gallery")?EKeys::G:EKeys::Tab;
  if(K==EKeys::G) {Press(EKeys::Tab,.05f);NextInput=Age+.1f;return;}
  Press(K,.05f);NextInput=Age+.2f;return;
 }
 if(KeepPhone && ReviewPhone==TEXT("gallery") && P->PhoneDocuments->IsOpen() && P->PhoneDocuments->Page()!=EKMPhoneDocumentPage::Gallery)
 {
  FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(EKeys::G,FModifierKeysState(),0,false,0,0));
  FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(EKeys::G,FModifierKeysState(),0,false,0,0));
  NextInput=Age+.2f;return;
 }
 FString SkipFact;
 if(S->TryGetStringField(TEXT("skip_if_fact"),SkipFact) && M->QuestFlow->GetFact(FName(*SkipFact))>0)
 {ReleaseKey();++Step;Waypoint=0;StepAge=0;Stalled=0;ObservedReplies.Reset();NextInput=Age+.05f;return;}
 // Optional authored review tactic: walk away from a warning, wait, then walk back.
 // This uses ordinary CharacterMovement; it never changes hazard or quest facts.
 const TSharedPtr<FJsonObject>* Hazard=nullptr;
 if(S->TryGetObjectField(TEXT("hazard"),Hazard) && P->CanControlStoryWorld() && !M->ActiveConversation.IsValid())
 {
  const bool Danger=M->QuestFlow->GetFact(FName(*(*Hazard)->GetStringField(TEXT("fact"))))>0;
  if(Danger && !bHazardRetreating)
  {bHazardRetreating=true;bHazardReturning=false;ReleaseKey();NextInput=Age;UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_HAZARD_RETREAT quest=%s"),*Quest.ToString());}
  const TArray<TSharedPtr<FJsonValue>>* Recovery=nullptr;
  const auto& Resume=(*Hazard)->GetArrayField(TEXT("resume"));
  if(P->GetActorLocation().Z<Resume[2]->AsNumber()-100 && (*Hazard)->TryGetArrayField(TEXT("recover"),Recovery))
  {
   if(Danger)return;
   if(Recovery->IsValidIndex(RecoveryWaypoint))
   {
    const auto& V=(*Recovery)[RecoveryWaypoint]->AsArray();const FVector Goal(V[0]->AsNumber(),V[1]->AsNumber(),V[2]->AsNumber());const FVector Delta=Goal-P->GetActorLocation();
    if(Delta.Size2D()<30 && FMath::Abs(Delta.Z)<50){++RecoveryWaypoint;return;}
    PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(),FRotator(0,Delta.Rotation().Yaw,0),Dt,7));P->AddMovementInput(Delta.GetSafeNormal2D(),FMath::Clamp(Delta.Size2D()/100.f,.25f,1.f));return;
   }
  }
  else RecoveryWaypoint=0;
  if(bHazardRetreating || bHazardReturning)
  {
   const auto& V=(*Hazard)->GetArrayField(bHazardRetreating ? TEXT("safe"):TEXT("resume"));
   const FVector Goal(V[0]->AsNumber(),V[1]->AsNumber(),V[2]->AsNumber());const FVector Delta=Goal-P->GetActorLocation();
   if(Delta.Size2D()>30)
   {PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(),FRotator(0,Delta.Rotation().Yaw,0),Dt,7));P->AddMovementInput(Delta.GetSafeNormal2D(),FMath::Clamp(Delta.Size2D()/100.f,.25f,1.f));return;}
   if(bHazardRetreating && Danger)return;
   if(bHazardRetreating){bHazardRetreating=false;bHazardReturning=true;return;}
   bHazardReturning=false;
  }
 }
 const TSharedPtr<FJsonObject>* Ui=nullptr;
 bool bUiDone=false;
 if(S->TryGetObjectField(TEXT("messenger"),Ui))
 {
  auto* C=P->Messenger.Get();const FString Action=(*Ui)->GetStringField(TEXT("action"));FString IdText,ThreadText;
  (*Ui)->TryGetStringField(TEXT("id"),IdText);(*Ui)->TryGetStringField(TEXT("thread"),ThreadText);
  const FName Id(*IdText),Thread(*ThreadText);FKMMessageState State;const bool Received=C->GetMessageState(Id,State);
  auto UiKey=[](FKey Key){FSlateApplication::Get().ProcessKeyDownEvent(FKeyEvent(Key,FModifierKeysState(),0,false,0,0));FSlateApplication::Get().ProcessKeyUpEvent(FKeyEvent(Key,FModifierKeysState(),0,false,0,0));};
  if(StepAge>35){Finish(false,TEXT("messenger timeout ")+Action+TEXT(" entry=")+IdText+TEXT(" active=")+C->ActiveReply().ToString());return;}
  if(Age<NextInput)return;
  if(Action==TEXT("received"))
  {
   bUiDone=Received;
   if(Received && KeepPhone && !P->IsPhoneVisible()){Finish(false,TEXT("expected receipt with phone visible"));return;}
  }
  else if(Action==TEXT("closed")) {if(C->IsOpen()){UiKey(EKeys::Escape);NextInput=Age+.5f;return;}bUiDone=true;}
  else
  {
   if(!C->IsOpen()){Press(EKeys::M,.1f);NextInput=Age+.7f;return;}
   if(!Thread.IsNone() && C->SelectedThread!=Thread){UiKey(EKeys::Right);NextInput=Age+.5f;return;}
   if(Action==TEXT("open"))bUiDone=true;
   else if(!Received)return;
   else if(Action==TEXT("read")){bUiDone=State.bRead;if(!bUiDone){UiKey(EKeys::End);NextInput=Age+.5f;return;}}
   else if(Action==TEXT("click_reply"))
   {
    bUiDone=State.bSent;
#if !UE_BUILD_SHIPPING
    if(!bUiDone && State.bRead && C->CanReply(Id))
    {
     if(!P->IsPhoneCursorActive() || !PC->bShowMouseCursor){Finish(false,TEXT("phone opened without its cursor"));return;}
     auto* Viewport=GetWorld()->GetGameViewport();
     auto Window=Viewport ? Viewport->GetWindow() : nullptr;
     const auto ClickPoint=C->ReviewReplyClickPoint();
     if(!Window || !ClickPoint.IsSet())return;
     const FVector2D Position=ClickPoint.GetValue();
     const FModifierKeysState NoModifiers;
     const TSet<FKey> Down={EKeys::LeftMouseButton};
     const TSet<FKey> Up;
     auto& Slate=FSlateApplication::Get();
     const FPointerEvent Move(0,Position,Slate.GetCursorPos(),Up,EKeys::Invalid,0.f,NoModifiers);
     const FPointerEvent Press(0,Position,Position,Down,EKeys::LeftMouseButton,0.f,NoModifiers);
     const FPointerEvent Release(0,Position,Position,Up,EKeys::LeftMouseButton,0.f,NoModifiers);
     Slate.ProcessMouseMoveEvent(Move);
     const bool bPressed=Slate.ProcessMouseButtonDownEvent(Window->GetNativeWindow(),Press);
     const bool bReleased=Slate.ProcessMouseButtonUpEvent(Release);
     UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_PHONE_CLICK id=%s alt=0 mouse_down=%d mouse_up=%d"),
        *Id.ToString(),bPressed,bReleased);
     NextInput=Age+.7f;return;
    }
#endif
   }
    else if(Action==TEXT("response_visible"))bUiDone=State.bResponseSeen;
    else if(Action==TEXT("sent"))
   {bUiDone=State.bSent;if(!bUiDone){double Choice=1;(*Ui)->TryGetNumberField(TEXT("choice"),Choice);UiKey(Choice==1 ? EKeys::One:Choice==2 ? EKeys::Two:EKeys::Three);NextInput=Age+.7f;return;}}
   else if(Action==TEXT("ack"))
   {bUiDone=State.bAcknowledged;if(!bUiDone){UiKey(State.bResponseSeen ? EKeys::Enter:EKeys::End);NextInput=Age+.7f;return;}}
   else if(Action==TEXT("ack_again"))
   {if(!bUiKeySent){UiKey(EKeys::Enter);bUiKeySent=true;NextInput=Age+.7f;return;}bUiDone=State.bAcknowledged;}
   else {Finish(false,TEXT("unknown messenger action"));return;}
  }
  if(!bUiDone)return;
  const TSharedPtr<FJsonObject>* Expected=nullptr;
  if((*Ui)->TryGetObjectField(TEXT("facts"),Expected))for(const auto& Pair:(*Expected)->Values)
   if(M->QuestFlow->GetFact(FName(*Pair.Key))!=int32(Pair.Value->AsNumber()))
   {Finish(false,FString::Printf(TEXT("messenger altered/missed fact %s"),*Pair.Key));return;}
  bool ExpectedRead=false;
  if((*Ui)->TryGetBoolField(TEXT("read"),ExpectedRead) && (!Received || State.bRead!=ExpectedRead)){Finish(false,TEXT("unexpected read receipt"));return;}
  for(const TCHAR* Field:{TEXT("sent"),TEXT("acknowledged"),TEXT("action_complete")})
  {
   bool Want=false;if(!(*Ui)->TryGetBoolField(Field,Want))continue;
   const bool Have=FCString::Strcmp(Field,TEXT("sent"))==0 ? State.bSent:FCString::Strcmp(Field,TEXT("acknowledged"))==0 ? State.bAcknowledged:State.bActionComplete;
   if(!Received || Have!=Want){Finish(false,FString(TEXT("unexpected messenger state "))+Field);return;}
  }
  UE_LOG(LogTemp,Display,TEXT("KM_MESSENGER_REVIEW action=%s id=%s read=%d sent=%d ack=%d phone=%d"),*Action,*IdText,State.bRead,State.bSent,State.bAcknowledged,P->IsPhoneVisible());
 }
 bool Sprint=false;S->TryGetBoolField(TEXT("sprint"),Sprint);
 if(PC->IsInputKeyDown(EKeys::LeftShift)!=Sprint)
  PC->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,EKeys::LeftShift,Sprint ? IE_Pressed:IE_Released,Sprint ? 1.f:0.f,false,FPlatformTime::Cycles64()));
 PeakStepSpeed=FMath::Max(PeakStepSpeed,P->GetVelocity().Size2D());
 bool bTravel=false;
 S->TryGetBoolField(TEXT("travel"),bTravel);
 FString Fact,TargetLabel,Ending,RequiredFact;
 double FactValue=1;
 S->TryGetStringField(TEXT("fact"),Fact);
 S->TryGetNumberField(TEXT("value"),FactValue);
 S->TryGetStringField(TEXT("target"),TargetLabel);
 S->TryGetStringField(TEXT("ending"),Ending);
 S->TryGetStringField(TEXT("required_fact"),RequiredFact);
 const TArray<TSharedPtr<FJsonValue>>* Replies=nullptr;
 S->TryGetArrayField(TEXT("replies"),Replies);
 bool Done=Ui ? bUiDone:Fact.IsEmpty() ? M->QuestFlow->IsQuestComplete(Quest):M->QuestFlow->GetFact(FName(*Fact))==int32(FactValue);
 double SelectedSlot=0.;
 if(S->TryGetNumberField(TEXT("selected_inventory_slot"),SelectedSlot))
  Done=P->IsInventorySlotSelected(int32(SelectedSlot)-1);
 if(S->HasField(TEXT("laundry_note_close")))Done=CompletedLaundryNoteStep==Step && !P->HasLaundryRuleNote();
 FString PhonePage;
 if(S->TryGetStringField(TEXT("phone_page"),PhonePage))
 {
  auto* Docs=P->PhoneDocuments.Get();
  Done=PhonePage==TEXT("closed")?!P->IsPhoneVisible():
       PhonePage==TEXT("messages")?P->Messenger->IsOpen():
       Docs->IsOpen() && (PhonePage==TEXT("capture")? Docs->Page()==EKMPhoneDocumentPage::Capture:
       PhonePage==TEXT("gallery")?Docs->Page()==EKMPhoneDocumentPage::Gallery:
       PhonePage==TEXT("home")?Docs->Page()==EKMPhoneDocumentPage::Home:
       PhonePage==TEXT("detail") && Docs->Page()==EKMPhoneDocumentPage::Detail);
  if(Done && (PhonePage==TEXT("capture") || PhonePage==TEXT("detail")))
   Done=Docs->SelectedImage() && !Docs->IsImageLoading();
  double Delay=0.;
  if(S->TryGetNumberField(TEXT("phone_delay"),Delay))Done=Done && StepAge>=Delay;
  if(Done)
  {
   FString ExpectedId;
   if(S->TryGetStringField(TEXT("photo_id"),ExpectedId) &&
      (Docs->Selected()!=FName(*ExpectedId) || !Docs->HasPhoto(FName(*ExpectedId))))
   {Finish(false,TEXT("wrong album page or no recorded photo"));return;}
   if(PhonePage==TEXT("capture") || PhonePage==TEXT("detail"))
    if(const auto* Page=Docs->Document(Docs->Selected()))
     UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_PHONE_DOCUMENT id=%s mode=%s body=%s"),
      *Docs->Selected().ToString(),*PhonePage,*Docs->DocumentBody(*Page));
  }
 }
 // Review-only movement stages may finish at their last waypoint or at an
 // authored recovery position. These read world state; they never set facts.
 bool WalkOnly=false;S->TryGetBoolField(TEXT("walk_only"),WalkOnly);
 if(WalkOnly) Done=Waypoint>=S->GetArrayField(TEXT("walk")).Num() && !M->ActiveConversation.IsValid();
 double WaitSeconds=0;if(WalkOnly && S->TryGetNumberField(TEXT("wait_seconds"),WaitSeconds))Done=Done && StepAge>=WaitSeconds;
 double WalkProbeYaw=0;
 if(S->TryGetNumberField(TEXT("walk_input_yaw"),WalkProbeYaw))
 {
  // Exercise the same mouse and W bindings used by a player. A camera aimed or
  // a pawn moved directly by the route driver would mask a real input lock.
  if(FramingPoint.IsSet() || M->ActiveConversation.IsValid() || PC->GetViewTarget()!=P)
  {Finish(false,TEXT("free movement check requires the player's camera after dialogue"));return;}
  if(WalkProbeStep!=Step)
  {
   WalkProbeStep=Step;WalkProbeOrigin=P->GetActorLocation();
   WalkProbeInitialYaw=PC->GetControlRotation().Yaw;bWalkProbeKeySent=false;
  }
  const float YawError=FMath::FindDeltaAngleDegrees(PC->GetControlRotation().Yaw,float(WalkProbeYaw));
  if(StepAge>6.f) {Finish(false,TEXT("mouse look did not reach the requested heading"));return;}
  if(!bWalkProbeKeySent)
  {
   if(FMath::Abs(YawError)>3.f)
   {
    const float MouseDelta=FMath::Clamp(YawError*2.f,-25.f,25.f);
    PC->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,EKeys::MouseX,IE_Axis,MouseDelta,false,FPlatformTime::Cycles64()));
    return;
   }
   Press(EKeys::W,.48f);bWalkProbeKeySent=true;return;
  }
  if(HeldKey.IsValid())return;
  const float Moved=FVector::Dist2D(P->GetActorLocation(),WalkProbeOrigin);
  const float Turned=FMath::Abs(FMath::FindDeltaAngleDegrees(WalkProbeInitialYaw,PC->PlayerCameraManager->GetCameraRotation().Yaw));
  if(Moved<35.f || Turned<25.f) {Finish(false,TEXT("mouse look or W input was blocked after dialogue"));return;}
  UE_LOG(LogTemp,Display,TEXT("KM_FREE_LOOK_WALK quest=%s mouse_yaw_deg=%.1f key=W moved_cm=%.1f"),*Quest.ToString(),Turned,Moved);
  Done=true;
 }
 const TSharedPtr<FJsonObject>* DoorState=nullptr;
 if(S->TryGetObjectField(TEXT("door_state"),DoorState))
 {
  Done=false;const FString Label=(*DoorState)->GetStringField(TEXT("label"));const bool Open=(*DoorState)->GetBoolField(TEXT("open"));
  for(TActorIterator<AKMStoryEditableProp> I(GetWorld());I;++I)if(I->GetActorNameOrLabel()==Label){Done=I->bDoorOpen==Open && !I->IsMoving();break;}
 }
 const TArray<TSharedPtr<FJsonValue>>* ExpectedArrival=nullptr;
 if(S->TryGetArrayField(TEXT("expect_arrival"),ExpectedArrival) && ExpectedArrival->Num()==3)
 {
  double AfterWaypoint=0;S->TryGetNumberField(TEXT("after_waypoint"),AfterWaypoint);
  const FVector Expected((*ExpectedArrival)[0]->AsNumber(),(*ExpectedArrival)[1]->AsNumber(),(*ExpectedArrival)[2]->AsNumber());
  Done=Waypoint>=int32(AfterWaypoint) && FVector::Dist2D(P->GetActorLocation(),Expected)<40 && FMath::Abs(P->GetActorLocation().Z-Expected.Z)<50;
 }
 double WalletAfter=0;const bool CheckWallet=S->TryGetNumberField(TEXT("wallet_after"),WalletAfter);
 if(CheckWallet)
 {
  const auto* Session=GetGameInstance()->GetSubsystem<UKMStorySession>();
  double Count=0;FString Product;S->TryGetStringField(TEXT("shop_product"),Product);S->TryGetNumberField(TEXT("shop_count"),Count);
  Done=Session && Session->Wallet==int32(WalletAfter) && (Product.IsEmpty() || Session->ShopReceipts.FindRef(FName(*Product))==int32(Count)) && !M->ActiveConversation.IsValid();
  bool RequireSelection=false;S->TryGetBoolField(TEXT("require_selection"),RequireSelection);
  if(RequireSelection)Done=Done && !Fact.IsEmpty() && M->QuestFlow->GetFact(FName(*Fact))==int32(FactValue);
 }
 bool WaitForEnding=false;
 if(!Ending.IsEmpty() && S->TryGetBoolField(TEXT("wait_for_ending"),WaitForEnding) && WaitForEnding)
  Done=M->bAuthoredEndingComplete;
 if(!Done && Ending.IsEmpty() && !M->AuthoredEndingId.IsNone())
 {Finish(false,TEXT("ending reached before the requested action"));return;}
 if(Done)
 {
  FString HiddenActorLabel;
  if(S->TryGetStringField(TEXT("expect_hidden_nonblocking_actor"), HiddenActorLabel))
  {
   AActor* Subject=nullptr;
   for(TActorIterator<AActor> It(GetWorld());It;++It)
    if(It->GetActorNameOrLabel()==HiddenActorLabel) {Subject=*It;break;}
   if(!Subject || !Subject->IsHidden() || Subject->GetActorEnableCollision())
   {Finish(false,TEXT("actor should be offstage: ")+HiddenActorLabel);return;}
   UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_OFFSTAGE actor=%s quest=%s"),*HiddenActorLabel,*Quest.ToString());
  }
  FString SubtitleKey;
  if(S->TryGetStringField(TEXT("expect_subtitle_key"), SubtitleKey))
  {
   const FString Expected = M->GetStoryText(FName(*SubtitleKey), FString());
   if(Expected.IsEmpty() || M->Subtitle != Expected || GetWorld()->GetTimeSeconds() >= M->SubtitleUntil)
   {
    Finish(false, FString::Printf(TEXT("subtitle missing or expired after %s: expected key=%s actual=%s"),
                                  *Quest.ToString(), *SubtitleKey, *M->Subtitle));
    return;
   }
   UE_LOG(LogTemp, Display, TEXT("KM_GAMEPLAY_REVIEW_SUBTITLE quest=%s key=%s text=%s"),
          *Quest.ToString(), *SubtitleKey, *M->Subtitle);
  }
  const TSharedPtr<FJsonObject>* ExpectedFacts=nullptr;
  if(S->TryGetObjectField(TEXT("expect_facts"),ExpectedFacts))for(const auto& Pair:(*ExpectedFacts)->Values)
   if(M->QuestFlow->GetFact(FName(*Pair.Key))!=int32(Pair.Value->AsNumber()))
   {Finish(false,FString::Printf(TEXT("unexpected world fact after walk: %s"),*Pair.Key));return;}
  // Ending completion is published before the camera blend has settled. The
  // normal input delay must also apply to completed steps before screenshots.
  if(!Ending.IsEmpty() && Age<NextInput) return;
  if(!RequiredFact.IsEmpty() && M->QuestFlow->GetFact(FName(*RequiredFact))<=0)
  {Finish(false,TEXT("missing companion fact: ")+RequiredFact);return;}
  double MinSpeed=0,MaxSpeed=0;
  if(S->TryGetNumberField(TEXT("min_peak_speed"),MinSpeed) && PeakStepSpeed<MinSpeed)
  {Finish(false,TEXT("movement did not reach requested speed"));return;}
  if(S->TryGetNumberField(TEXT("max_peak_speed"),MaxSpeed) && PeakStepSpeed>MaxSpeed+1)
  {Finish(false,TEXT("movement exceeded requested speed"));return;}
  UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_SPEED quest=%s sprint=%d peak=%.1f"),*Quest.ToString(),Sprint,PeakStepSpeed);
  if(!Ending.IsEmpty() && (M->AuthoredEndingId!=FName(*Ending) || !M->bAuthoredEndingComplete))
  {Finish(false,TEXT("incorrect ending ")+Ending);return;}
  if(FParse::Param(FCommandLine::Get(),TEXT("KMReviewEndingSceneAudit")) && Ending==TEXT("E_INHERIT"))
  {
   UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_END_VIEW location=%s rotation=%s target=%s"),*PC->PlayerCameraManager->GetCameraLocation().ToString(),*PC->PlayerCameraManager->GetCameraRotation().ToString(),*GetNameSafe(PC->GetViewTarget()));
   for(TActorIterator<AActor> I(GetWorld());I;++I)
   {
    const FString Label=I->GetActorNameOrLabel();
    if(!Label.Contains(TEXT("Management")) && Label!=TEXT("Office desk fill")) continue;
    UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_END_ACTOR label=%s hidden=%d pos=%s"),*Label,I->IsHidden(),*I->GetActorLocation().ToString());
    TArray<UStaticMeshComponent*> Meshes;I->GetComponents(Meshes);
    for(auto* C:Meshes) UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_END_MESH component=%s visible=%d hidden=%d pos=%s"),*C->GetName(),C->IsVisible(),C->bHiddenInGame,*C->GetComponentLocation().ToString());
    TArray<ULightComponent*> Lights;I->GetComponents(Lights);
    for(auto* C:Lights) UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_END_LIGHT component=%s visible=%d intensity=%.2f pos=%s"),*C->GetName(),C->IsVisible(),C->Intensity,*C->GetComponentLocation().ToString());
   }
  }
  if(Replies) for(const auto& Reply:*Replies)
   if(!ObservedReplies.Contains(FName(*Reply->AsString())))
   {Finish(false,TEXT("response was not displayed: ")+Reply->AsString());return;}
  bool ExpectedCarry=false;
  if(S->TryGetBoolField(TEXT("carrying_after"),ExpectedCarry))
  {
   bool Carrying=false;
   for(TActorIterator<AKMQuestCarryPresentation> I(GetWorld());I;++I)
    if(I->IsCarrying()) {Carrying=true;break;}
   if(Carrying!=ExpectedCarry) {Finish(false,TEXT("unexpected carried item after ")+Quest.ToString());return;}
   UE_LOG(LogTemp,Display,TEXT("KM_GAMEPLAY_REVIEW_CARRY quest=%s carrying=%d"),*Quest.ToString(),Carrying);
  }
  UE_LOG(LogTemp,Display,TEXT("KM_GAMEPLAY_REVIEW_QUEST %s seconds=%.2f player=%s"),*Quest.ToString(),StepAge,*P->GetActorLocation().ToString());
  if(FParse::Param(FCommandLine::Get(),TEXT("KMReviewScreenshots"))) CaptureReviewFrame(GetWorld(), CaptureDirectory/(Quest.ToString()+TEXT(".png")));
  double InputDelay=1.0;
  S->TryGetNumberField(TEXT("next_input_delay"),InputDelay);
  ReleaseKey();ObservedReplies.Reset();++Step;Waypoint=0;StepAge=0;Stalled=0;PeakStepSpeed=0;bUiKeySent=false;bHazardRetreating=false;bHazardReturning=false;RecoveryWaypoint=0;
  NextInput=Age+FMath::Max(0.0,InputDelay);return;
 }
 // Authored underground routes use a lower floor; retain the original guard by default.
 double MinimumPlayerZ=-100;
 S->TryGetNumberField(TEXT("minimum_player_z"),MinimumPlayerZ);
 if(StepAge>180 || P->GetActorLocation().Z < MinimumPlayerZ)
 {
  for(TActorIterator<AKMInspectionCompanion> It(GetWorld());It;++It)
   UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_COMPANION actor=%s quest=%s atStation=%d location=%s"),
       *It->GetActorNameOrLabel(),*It->CurrentQuest.ToString(),It->bAtStation,*It->GetActorLocation().ToString());
  Finish(false,TEXT("timeout or falling; ")+Quest.ToString()+TEXT(" pos=")+P->GetActorLocation().ToString());
  return;
 }
 FString InitialObjectiveKey,DelayedObjectiveKey;
 double ObjectiveWait=0;
 if(S->TryGetNumberField(TEXT("objective_wait"),ObjectiveWait) &&
    S->TryGetStringField(TEXT("objective_before"),InitialObjectiveKey) &&
    S->TryGetStringField(TEXT("objective_after"),DelayedObjectiveKey))
 {
  if(StepAge<=Dt && M->Objective()!=M->GetStoryText(FName(*InitialObjectiveKey),FString()))
  {Finish(false,TEXT("initial objective was not shown: ")+InitialObjectiveKey);return;}
  if(StepAge<ObjectiveWait)return;
  if(StepAge-Dt<ObjectiveWait)
  {
   if(M->Objective()!=M->GetStoryText(FName(*DelayedObjectiveKey),FString()))
   {Finish(false,TEXT("delayed objective was not shown: ")+DelayedObjectiveKey);return;}
   UE_LOG(LogTemp,Display,TEXT("KM_GAMEPLAY_REVIEW_DELAYED_OBJECTIVE %s at %.2f"),*Quest.ToString(),StepAge);
  }
 }
 if(Age<NextInput)return;
 if(!P->CanAct())
 {
  FString EndingInput;
  if(M->bAuthoredEndingComplete && S->TryGetStringField(TEXT("press_key"),EndingInput) && EndingInput==TEXT("Enter"))
  {
   Press(EKeys::Enter,.12f);
   NextInput=Age+1.f;
  }
  return;
 }
 // During a conversation only the player's existing F action advances/acknowledges pages.
 if(M->ActiveConversation.IsValid())
 {
  if(FParse::Param(FCommandLine::Get(),TEXT("KMReviewSpeakerAudit")))
  {
   const FString Speaker=M->ActiveConversation->CurrentSpeaker;
   const FString CaptureKey=Quest.ToString()+TEXT("-")+Speaker;
   if(!Speaker.IsEmpty() && !SpeakerCaptures.Contains(CaptureKey))
   {
    SpeakerCaptures.Add(CaptureKey);
    CaptureReviewFrame(GetWorld(), CaptureDirectory/FString::Printf(TEXT("speaker-%d.png"),SpeakerCaptures.Num()));
    UE_LOG(LogTemp,Display,TEXT("KM_SPEAKER_CAPTURE quest=%s speaker=%s"),*Quest.ToString(),*Speaker);
    NextInput=Age+.5f;return;
   }
  }
  bool CheckLock=false;
  if(S->TryGetBoolField(TEXT("check_dialogue_movement_lock"),CheckLock) && CheckLock && !MovementLockChecked.Contains(Quest))
  {
   if(MovementLockQuest!=Quest)
   {MovementLockQuest=Quest;MovementLockOrigin=P->GetActorLocation();Press(EKeys::W,.5f);NextInput=Age+.8f;return;}
   const float Drift=FVector::Dist(P->GetActorLocation(),MovementLockOrigin);
   if(Drift>1.f){Finish(false,TEXT("dialogue movement drift ")+LexToString(Drift));return;}
   MovementLockChecked.Add(Quest);UE_LOG(LogTemp,Display,TEXT("KM_DIALOGUE_MOVEMENT_LOCK_PASS quest=%s drift=%.3f"),*Quest.ToString(),Drift);
  }
  if(auto* Choice=Cast<AKMQuestChoice>(M->ActiveConversation.Get()); Choice && Choice->WaitingForChoice())
  {
   double Answer=0;
   const FKey Options[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five};
   if(!S->TryGetNumberField(TEXT("choice"),Answer) || Answer<1 || Answer>UE_ARRAY_COUNT(Options))
   {Finish(false,TEXT("missing answer for ")+Quest.ToString());return;}
   Press(Options[int32(Answer)-1],.12f);
   NextInput=Age+1.2f;return;
  }
  if(Replies) for(const auto& Reply:*Replies)
  {
   const FName Key(*Reply->AsString());
   FString Body=M->GetStoryText(Key,FString());
   int32 Colon=INDEX_NONE;
   if(Body.FindChar(TEXT(':'),Colon) && Colon>0 && Colon<24) Body=Body.Mid(Colon+1).TrimStart();
   if(!Body.IsEmpty() && M->Subtitle==Body) ObservedReplies.Add(Key);
  }
  Press(EKeys::F,.1f);NextInput=Age+FMath::Max(1.2f,M->Subtitle.Len()/12.f);return;
 }
 const auto& Points=S->GetArrayField(TEXT("walk"));
 if(Points.IsValidIndex(Waypoint))
 {
  const auto& V=Points[Waypoint]->AsArray();const FVector Goal(V[0]->AsNumber(),V[1]->AsNumber(),V[2]->AsNumber());
  const FVector Delta=Goal-P->GetActorLocation();
  double ReachRadius=32;S->TryGetNumberField(TEXT("reach_radius"),ReachRadius);
  if(Delta.Size2D()<FMath::Clamp(float(ReachRadius),4.f,32.f) && FMath::Abs(Delta.Z)<50)
  {
   if(bDoorAudit)
    UE_LOG(LogTemp,Display,TEXT("KM_GAMEPLAY_REVIEW_WAYPOINT quest=%s index=%d goal=%s player=%s"),*Quest.ToString(),Waypoint,*Goal.ToString(),*P->GetActorLocation().ToString());
   const TSharedPtr<FJsonObject>* Capture=nullptr;
   const bool bCaptureFrame=FParse::Param(FCommandLine::Get(),TEXT("KMReviewScreenshots"));
   if((bCaptureFrame || FParse::Param(FCommandLine::Get(),TEXT("KMReviewAimOnly"))) &&
      S->TryGetObjectField(TEXT("capture"),Capture) && (*Capture)->GetIntegerField(TEXT("waypoint"))==Waypoint)
   {
    const auto& Look=(*Capture)->GetArrayField(TEXT("look"));
    if(Look.Num()==3)
    {
     const FVector LookAt(Look[0]->AsNumber(),Look[1]->AsNumber(),Look[2]->AsNumber());
     PC->SetControlRotation((LookAt-P->Camera->GetComponentLocation()).Rotation());
     if(bCaptureFrame)CaptureReviewFrame(GetWorld(), CaptureDirectory/((*Capture)->GetStringField(TEXT("name"))+TEXT(".png")));
     NextInput=Age+.35f;
    }
   }
   ++Waypoint;Stalled=0;return;
  }
  // Open only a visible reachable door lying ahead, using the same focused F action.
  for(TActorIterator<AKMStoryEditableProp> I(GetWorld());I;++I)
   {
    if(I->Action!=EKMEditableAction::Door || I->bDoorOpen || !I->QuestAllowsUse(M) ||
       FVector::Dist2D(I->GetActorLocation(),P->GetActorLocation())>=210)continue;
    const FTransform DoorTransform=I->GetActorTransform();
    const FVector Start=DoorTransform.InverseTransformPosition(P->GetActorLocation());
    const FVector End=DoorTransform.InverseTransformPosition(Goal);
    // The same XY positions can hold doors on different floors. Only aim at a
    // door when the current route segment actually crosses its opening.
    if(Start.X*End.X>=0)continue;
    const FVector Crossing=FMath::Lerp(Start,End,Start.X/(Start.X-End.X));
    if(Crossing.Z<0 || Crossing.Z>I->DoorHeight || Crossing.Y>0 || Crossing.Y<-I->DoorWidth)continue;
    PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(),(I->FocusLocation(P->Camera->GetComponentLocation())-P->Camera->GetComponentLocation()).Rotation(),Dt,8));
    if(P->FocusedProp()==*I)
    {
     if(bDoorAudit)
      UE_LOG(LogTemp,Display,TEXT("KM_GAMEPLAY_REVIEW_DOOR_INPUT quest=%s door=%s phone=%d"),*Quest.ToString(),*I->GetActorNameOrLabel(),P->IsPhoneVisible());
     Press(EKeys::F,.1f);NextInput=Age+.8f;
    }
    else if(Stalled>4) {Finish(false,TEXT("door cannot be focused ")+I->GetName());}
    Stalled+=Dt;return;
   }
  FRotator WalkView(0,Delta.Rotation().Yaw,0);
  const TArray<TSharedPtr<FJsonValue>>* WalkLook=nullptr;
  if(S->TryGetArrayField(TEXT("walk_look"),WalkLook) && WalkLook->Num()==3)
   WalkView=(FVector((*WalkLook)[0]->AsNumber(),(*WalkLook)[1]->AsNumber(),(*WalkLook)[2]->AsNumber())-P->Camera->GetComponentLocation()).Rotation();
  if(!FramingPoint.IsSet())
   PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(),WalkView,Dt,7));
  P->AddMovementInput(Delta.GetSafeNormal2D(),FMath::Clamp(Delta.Size2D()/110.f,.2f,1.f));
  Stalled=FVector::Dist2D(Previous,P->GetActorLocation())<Dt*8 ? Stalled+Dt:0;Previous=P->GetActorLocation();
  if(Stalled>5)
  {
   TArray<FHitResult> Hits;
   FCollisionQueryParams Params(SCENE_QUERY_STAT(KMReviewBlocked),false,P);
   const FVector From=P->GetActorLocation();
   FVector Direction=Goal-From;Direction.Z=0;Direction=Direction.GetSafeNormal();
   P->GetWorld()->SweepMultiByChannel(Hits,From,From+Direction*80,FQuat::Identity,ECC_Pawn,FCollisionShape::MakeCapsule(28,87),Params);
   for(const FHitResult& Hit:Hits) if(Hit.bBlockingHit)
    UE_LOG(LogTemp,Warning,TEXT("KM_REVIEW_BLOCKER actor=%s component=%s impact=%s"),*GetNameSafe(Hit.GetActor()),*GetNameSafe(Hit.GetComponent()),*Hit.ImpactPoint.ToString());
   Finish(false,TEXT("blocked ")+Quest.ToString()+TEXT(" goal=")+Goal.ToString()+TEXT(" player=")+P->GetActorLocation().ToString());
  }
  return;
 }
 FString ActionKey;
 if(S->TryGetStringField(TEXT("press_key"),ActionKey))
 {
  if(ActionKey==TEXT("Alt+S"))
  {
   const FModifierKeysState Alt(false,false,false,false,true,false,false,false,false);
   const FKeyEvent Event(EKeys::S,Alt,0,false,0,0);
   FSlateApplication::Get().ProcessKeyDownEvent(Event);
   FSlateApplication::Get().ProcessKeyUpEvent(Event);
  }
  else if(P->IsPhoneVisible())
  {
   const FKeyEvent Event(FKey(*ActionKey),FModifierKeysState(),0,false,0,0);
   FSlateApplication::Get().ProcessKeyDownEvent(Event);
   FSlateApplication::Get().ProcessKeyUpEvent(Event);
  }
  else Press(FKey(*ActionKey),.12f);
  NextInput=Age+1.f;return;
 }
 bool AwaitAutomaticDialogue=false;
 if(S->TryGetBoolField(TEXT("await_automatic_dialogue"),AwaitAutomaticDialogue) && AwaitAutomaticDialogue)
  return; // Only proximity may initiate; the ordinary F handler above acknowledges pages.
 AActor* Target=nullptr;
 const FName CompanionFact(*RequiredFact);
 for(TActorIterator<AKMQuestArrival> I(GetWorld());I;++I)
 if(!DoorState && TargetLabel.IsEmpty() && I->RequiredQuest==Quest && (CompanionFact.IsNone() || I->CompletionFact!=CompanionFact))
 {
  if(I->LookAtActor) PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(),(I->LookAtActor->GetActorLocation()-P->Camera->GetComponentLocation()).Rotation(),Dt,7));
  return; // Arrival/observation must be satisfied by the authored area/line-of-sight conditions.
 }
 for(TActorIterator<AKMStoryEditableProp> I(GetWorld());I;++I)
  if((I->RequiredQuest==Quest || (I->RequiredQuest.IsNone() && !TargetLabel.IsEmpty())) && (!I->bCompleted || !I->bOneShot) && (TargetLabel.IsEmpty() || I->GetActorNameOrLabel()==TargetLabel))
  {Target=*I;break;}
 if(!Target || (!DoorState && !CheckWallet && PhonePage.IsEmpty() && !M->QuestFlow->IsQuestActive(Quest)))return;
 auto* Prop=Cast<AKMStoryPropActor>(Target);
 const FVector Aim=Prop ? Prop->FocusLocation(P->Camera->GetComponentLocation()):Target->GetActorLocation();
 const FRotator Rotation=(Aim-P->Camera->GetComponentLocation()).Rotation();
 PC->SetControlRotation(FMath::RInterpTo(PC->GetControlRotation(),Rotation,Dt,7));
 const FRotator AimError=(PC->GetControlRotation()-Rotation).GetNormalized();
 if(FMath::Abs(AimError.Yaw)>2 || FMath::Abs(AimError.Pitch)>2) return;
 if(P->FocusedProp()!=Prop)
 {
  bool bProbeFocus=false;
  if(S->TryGetBoolField(TEXT("probe_focus"),bProbeFocus) && bProbeFocus && !bUiKeySent)
  {
   bUiKeySent=true;
   FHitResult Trace;
   FCollisionQueryParams Query(SCENE_QUERY_STAT(KMGameplayReview),false,P);
   GetWorld()->LineTraceSingleByChannel(Trace,P->Camera->GetComponentLocation(),Aim,ECC_Visibility,Query);
   UE_LOG(LogTemp,Display,TEXT("KM_REVIEW_FOCUS_PROBE target=%s hidden=%d actual=%s obstruction=%s player=%s eye=%s aim=%s prompt=%s"),
      *Target->GetActorNameOrLabel(),Target->IsHidden(),*GetNameSafe(P->FocusedProp()),*GetNameSafe(Trace.GetActor()),
      *P->GetActorLocation().ToString(),*P->Camera->GetComponentLocation().ToString(),*Aim.ToString(),*M->Prompt(Prop));
  }
  if(StepAge>30)
  {
   FHitResult Hit;
   FCollisionQueryParams Params(SCENE_QUERY_STAT(KMGameplayReview),false,P);
   GetWorld()->LineTraceSingleByChannel(Hit,P->Camera->GetComponentLocation(),Aim,ECC_Visibility,Params);
   Finish(false,FString::Printf(TEXT("target not focusable %s player=%s target=%s obstruction=%s focused=%s"),
      *Quest.ToString(),*P->GetActorLocation().ToString(),*Aim.ToString(),*GetNameSafe(Hit.GetActor()),*GetNameSafe(P->FocusedProp())));
  }
  return;
 }
 const auto* Editable=Cast<AKMStoryEditableProp>(Target);
 if(const auto* Physical=Cast<AKMQuestPhysicalAction>(Target))
 {
  if(Physical->bRequiresStrike) {Press(EKeys::LeftMouseButton,.2f);NextInput=Age+1.5f;return;}
  if(Physical->HoldSeconds>0)
  {
   double Hold=Physical->HoldSeconds+.25f;
   S->TryGetNumberField(TEXT("hold"),Hold);
   Press(EKeys::F,float(Hold));NextInput=Age+float(Hold)+.3f;return;
  }
 }
 if(bTravel)
 {
  if(!Cast<AKMQuestMapExit>(Target)) {Finish(false,TEXT("travel target is not a map exit"));return;}
  UE_LOG(LogTemp,Display,TEXT("KM_GAMEPLAY_REVIEW_TRAVEL %s seconds=%.2f elapsed=%.2f"),*Quest.ToString(),StepAge,Age);
 }
 double Hold=Editable && Editable->Action==EKMEditableAction::Repair ? 5.:.1;
 S->TryGetNumberField(TEXT("hold"),Hold);
 Press(EKeys::F,float(Hold));
 NextInput=Age+FMath::Max(float(Hold)+.2f,1.5f);
}
