#include "KMIdentityAuthoring.h"
#include "KMStorySettings.h"
#include "Components/AudioComponent.h"
#include "Engine/World.h"
#include "Sound/SoundBase.h"

AKMQuestConditionalVoice::AKMQuestConditionalVoice()
{
 PrimaryActorTick.bCanEverTick=true;
 Audio=CreateDefaultSubobject<UAudioComponent>(TEXT("PositionedVoice"));SetRootComponent(Audio);Audio->bAutoActivate=false;
 Audio->bOverrideAttenuation=true;Audio->bAllowSpatialization=true;
 Audio->AttenuationOverrides.bAttenuate=true;Audio->AttenuationOverrides.bSpatialize=true;
 Audio->AttenuationOverrides.AttenuationShapeExtents=FVector(100);Audio->AttenuationOverrides.FalloffDistance=1800;
}
void AKMQuestConditionalVoice::Tick(float Dt)
{
 Super::Tick(Dt);auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 if(!M || !Clip || Conditions.IsEmpty())return;
 const bool Enabled=M->QuestFlow->Requirements(Conditions);
 if(!Enabled){if(bEnabled)Audio->FadeOut(.15f,0);bEnabled=false;Age=0;return;}
 if(!bEnabled){bEnabled=true;Age=IntervalSeconds;}
 if(bPlayed && !bRepeat)return;
 Age+=Dt;if(Age<IntervalSeconds || Audio->IsPlaying())return;
 Age=0;bPlayed=true;Audio->SetSound(Clip);
 if(auto* Settings=UKMStorySettingsSubsystem::Get(this))Settings->AttachAudio(Audio);
 Audio->SetVolumeMultiplier(Volume);Audio->Play();
 if(!PlayedFact.IsNone())M->QuestFlow->SetFact(PlayedFact,1);
 if(!CaptionKey.IsNone() && !M->ActiveConversation.IsValid())M->SayStoryText(CaptionKey,FString(),3);
 UE_LOG(LogTemp,Display,TEXT("KM_POSITIONED_VOICE actor=%s clip=%s location=%s"),*GetActorNameOrLabel(),*GetNameSafe(Clip),*GetActorLocation().ToString());
}
