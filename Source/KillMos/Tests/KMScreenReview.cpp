#include "Tests/KMGameplayReview.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonSerializer.h"
#include "UnrealClient.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"

void AKMGameplayReview::ScreenKey(FKey Key,bool Down)
{
 if(auto* PC=UGameplayStatics::GetPlayerController(this,0))
  PC->InputKey(FInputKeyEventArgs(nullptr,INPUTDEVICEID_NONE,Key,Down ? IE_Pressed:IE_Released,Down ? 1.f:0.f,false,FPlatformTime::Cycles64()));
 if(Down)ScreenHeld.AddUnique(Key);else ScreenHeld.Remove(Key);
}
void AKMGameplayReview::TickScreenInput(float Dt)
{
 auto* PC=UGameplayStatics::GetPlayerController(this,0);if(!PC || Age<3)return;
 if(!bScreenPerfStarted && FParse::Param(FCommandLine::Get(),TEXT("KMReviewPerf")))
 {
  PC->ConsoleCommand(TEXT("csvprofile start"));bScreenPerfStarted=true;
 }
 if(ScreenStopAt>0)
 {
  if(Age>=ScreenStopAt)UKismetSystemLibrary::QuitGame(this,nullptr,EQuitPreference::Quit,false);
  return;
 }
 if(bScreenPending)
 {
  if(ScreenLookEnd>ScreenLookStart && Age<=ScreenLookEnd)
   PC->SetControlRotation(FMath::LerpRange(ScreenLookFrom,ScreenLookTo,FMath::Clamp((Age-ScreenLookStart)/(ScreenLookEnd-ScreenLookStart),0.f,1.f)));
  if(Age<ScreenBusyUntil)return;
  for(FKey Key:ScreenPulsed)ScreenKey(Key,false);ScreenPulsed.Empty();
  if(ScreenCaptureAt<=0)
  {
   ScreenLookEnd=ScreenLookStart=0;
   const FString Image=FPaths::GetPath(ScreenCommandPath)/FString::Printf(TEXT("Screen-%04d.png"),ScreenCommandId);
   FScreenshotRequest::RequestScreenshot(Image,true,false);ScreenCaptureAt=Age+.2f;return;
  }
  if(Age<ScreenCaptureAt)return;
  const FString Ack=FString::Printf(TEXT("{\"id\":%d,\"complete\":true,\"engine_seconds\":%.3f,\"image\":\"Screen-%04d.png\"}"),ScreenCommandId,Age,ScreenCommandId);
  if(bScreenPauseBetween && !ScreenHeld.Contains(EKeys::Tab))ScreenKey(EKeys::Tab,true);
  FFileHelper::SaveStringToFile(Ack,*ScreenAckPath);bScreenPending=false;ScreenCaptureAt=0;return;
 }
 // Losing window focus may flush synthetic held keys. Reassert the ordinary
 // notes key while awaiting the next inspection action, rather than allowing
 // pursuit to continue for tool/network latency.
 if(bScreenPauseBetween && !PC->IsInputKeyDown(EKeys::Tab))ScreenKey(EKeys::Tab,true);
 if(Age<ScreenPollAt)return;ScreenPollAt=Age+.05f;
 FString Raw;if(!FFileHelper::LoadFileToString(Raw,*ScreenCommandPath))return;
 TSharedPtr<FJsonObject> C;if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Raw),C))return;
 double Id=0;if(!C->TryGetNumberField(TEXT("id"),Id) || Id<=ScreenCommandId)return;
 ScreenCommandId=int32(Id);FString Kind;C->TryGetStringField(TEXT("action"),Kind);
 if(bScreenPauseBetween && ScreenHeld.Contains(EKeys::Tab))ScreenKey(EKeys::Tab,false);
 if(Kind==TEXT("stop"))
 {
  if(FParse::Param(FCommandLine::Get(),TEXT("KMReviewPerf")))
  {
   PC->ConsoleCommand(TEXT("csvprofile stop"));
   ScreenKey(EKeys::Tab,true);ScreenStopAt=Age+2.f;
  }
  else UKismetSystemLibrary::QuitGame(this,nullptr,EQuitPreference::Quit,false);
  return;
 }
 static const TSet<FString> Allowed={TEXT("W"),TEXT("A"),TEXT("S"),TEXT("D"),TEXT("LeftShift"),TEXT("F"),TEXT("M"),TEXT("Tab"),TEXT("Escape"),TEXT("One"),TEXT("Two"),TEXT("Three")};
 const TArray<TSharedPtr<FJsonValue>>* Keys=nullptr;
 if(C->TryGetArrayField(TEXT("keys"),Keys))for(const auto& V:*Keys)
 {
  const FString K=V->AsString();if(!Allowed.Contains(K))continue;
  FKey Key(*K);ScreenKey(Key,Kind!=TEXT("up"));
  if(Kind==TEXT("press"))ScreenPulsed.AddUnique(Key);
 }
 double Seconds=.1;C->TryGetNumberField(TEXT("seconds"),Seconds);Seconds=FMath::Clamp(Seconds,.05,4.);
 ScreenLookFrom=PC->GetControlRotation().GetNormalized();ScreenLookTo=ScreenLookFrom;
 double Yaw=0,Pitch=0;
 C->TryGetNumberField(TEXT("yaw"),Yaw);C->TryGetNumberField(TEXT("pitch"),Pitch);
 ScreenLookTo.Yaw+=float(FMath::Clamp(Yaw,-180.,180.));ScreenLookTo.Pitch=FMath::Clamp(ScreenLookTo.Pitch+float(Pitch),-70.f,70.f);
 const bool ChangeLook=Kind==TEXT("look") || !FMath::IsNearlyZero(Yaw) || !FMath::IsNearlyZero(Pitch);
 ScreenLookStart=ChangeLook ? Age:0;ScreenLookEnd=ChangeLook ? Age+Seconds:0;ScreenBusyUntil=Age+Seconds;ScreenCaptureAt=0;bScreenPending=true;
 FFileHelper::SaveStringToFile(Raw+TEXT("\n"),*(FPaths::GetPath(ScreenCommandPath)/TEXT("inputs.jsonl")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM,&IFileManager::Get(),FILEWRITE_Append);
 UE_LOG(LogTemp,Display,TEXT("KM_SCREEN_INPUT id=%d kind=%s seconds=%.2f yaw=%.1f pitch=%.1f"),ScreenCommandId,*Kind,Seconds,Yaw,Pitch);
}
