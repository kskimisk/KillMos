#include "KMStoryMessenger.h"
#include "KMPhoneDocuments.h"
#include "KMPhoneStyle.h"
#include "KMCommuteAuthoring.h"
#include "KMStoryCharacter.h"
#include "KMStoryMode.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/Paths.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "Fonts/CompositeFont.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Input/SButton.h"
#include "Framework/Application/SlateApplication.h"
#include "Styling/CoreStyle.h"

namespace
{
int32 MessengerLiveViews=0;
AKMStoryMode* MessageMode(const UActorComponent* C) { return C->GetWorld() ? C->GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr; }
class SKMMessenger : public SCompoundWidget
{
public:
 SKMMessenger(){++MessengerLiveViews;}
 virtual ~SKMMessenger() override {--MessengerLiveViews;}
#if !UE_BUILD_SHIPPING
 TOptional<FVector2D> ReplyClickPoint() const
 {
  const auto Button=FirstReplyButton.Pin();
  if(!Button || !Button->IsEnabled())return {};
  const auto& Bounds=Button->GetCachedGeometry();
  if(Bounds.GetLocalSize().X<1.f)return {};
  return FVector2D(Bounds.LocalToAbsolute(Bounds.GetLocalSize()*.5f));
 }
#endif
 SLATE_BEGIN_ARGS(SKMMessenger) {} SLATE_ARGUMENT(UKMStoryMessengerComponent*,Messenger) SLATE_END_ARGS()
 void Construct(const FArguments& Args)
 {
  Owner=Args._Messenger;
  Font=KMPhoneStyle::Font(20);Small=KMPhoneStyle::Font(16);
  SetVisibility(EVisibility::SelfHitTestInvisible);
  SAssignNew(Root,SVerticalBox);
  ChildSlot[KMPhoneStyle::Handset(Frame,Root.ToSharedRef())];
  Rebuild();
 }
 virtual bool SupportsKeyboardFocus() const override { return true; }
 FVector4 Area() const {const auto G=GetCachedGeometry();const auto O=G.GetAbsolutePosition(),S=G.GetAbsoluteSize();const auto R=Frame->GetCachedGeometry().GetRenderBoundingRect();return S.X>0&&S.Y>0?FVector4((R.Left-O.X)/S.X,(R.Top-O.Y)/S.Y,(R.Right-O.X)/S.X,(R.Bottom-O.Y)/S.Y):FVector4();}
 virtual FReply OnPreviewKeyDown(const FGeometry&,const FKeyEvent& E) override
 {
  auto* C=Owner.Get();if(!C)return FReply::Unhandled();const auto Key=E.GetKey();
  if(Key==EKeys::Escape || Key==EKeys::M || Key==EKeys::Tab || Key==EKeys::P) {C->Close();return FReply::Handled();}
  if(Key==EKeys::H || Key==EKeys::G || Key==EKeys::Q)
  {if(auto* P=Cast<AKMStoryCharacter>(C->GetOwner())){C->Close();if(Key==EKeys::G)P->PhoneDocuments->OpenGallery();else if(Key==EKeys::Q)P->PhoneDocuments->OpenRules();else P->PhoneDocuments->OpenHome();}return FReply::Handled();}
  if(Key==EKeys::Left || Key==EKeys::Right)
  {
   const auto Ts=C->Threads();if(Ts.Num()) {const int32 At=Ts.IndexOfByKey(C->SelectedThread);C->SelectThread(Ts[(At+(Key==EKeys::Left ? Ts.Num()-1:1))%Ts.Num()]);}return FReply::Handled();
  }
  if(Key==EKeys::One || Key==EKeys::Two || Key==EKeys::Three)
  {C->SendReply(C->ActiveReply(),Key==EKeys::One ? 0:Key==EKeys::Two ? 1:2);return FReply::Handled();}
  if(Key==EKeys::Enter) {C->Acknowledge(C->ActiveReply());return FReply::Handled();}
  if(Key==EKeys::End) {bScrollToLatest=true;return FReply::Handled();}
  if(Key==EKeys::Home) {bScrollToLatest=false;if(Scroll)Scroll->ScrollToStart();return FReply::Handled();}
  if(Key==EKeys::PageDown || Key==EKeys::PageUp)
  {bScrollToLatest=false;if(Scroll)Scroll->SetScrollOffset(FMath::Max(0.f,Scroll->GetScrollOffset()+(Key==EKeys::PageDown ? 240.f:-240.f)));return FReply::Handled();}
  return FReply::Unhandled();
 }
 virtual void Tick(const FGeometry& G,double Time,float Dt) override
 {
  SCompoundWidget::Tick(G,Time,Dt);auto* C=Owner.Get();if(!C)return;
  if(OpenAge<.18f){OpenAge=FMath::Min(.18f,OpenAge+Dt);Frame->SetRenderTransform(FSlateRenderTransform(FVector2D(460.f*FMath::Square(1.f-OpenAge/.18f),0)));}
  if(Seen!=C->Revision) {Rebuild();return;}
  if(bRevealContact)
  {
   if(auto Contact=SelectedContact.Pin();Contact && Contact->GetCachedGeometry().GetLocalSize().X>1)
   {ContactScroll->ScrollDescendantIntoView(Contact,false);bRevealContact=false;}
  }
  if(!Scroll || Scroll->GetCachedGeometry().GetLocalSize().Y<=1.f)return;
  if(bScrollToLatest)
  {
   if(Scroll->GetScrollOffsetOfEnd()-Scroll->GetScrollOffset()>1.f)
   {Scroll->ScrollToEnd();return;}
   bScrollToLatest=false;
   return;
  }
  const auto Clip=Scroll->GetCachedGeometry();const FVector2D Top=Clip.GetAbsolutePosition(),Bottom=Top+Clip.GetAbsoluteSize();
  for(const auto& P:Readable)
  {
   const auto W=P.Value.Pin();if(!W)continue;const auto Geo=W->GetCachedGeometry();const FVector2D A=Geo.GetAbsolutePosition(),B=A+Geo.GetAbsoluteSize();
   if(Geo.GetAbsoluteSize().Y>1 && B.Y>Top.Y+1 && B.Y<=Bottom.Y+1)
   {if(P.Key.StartsWith(TEXT("response:")))C->MarkResponseSeen(FName(*P.Key.Mid(9)));else C->MarkRead(FName(*P.Key));}
  }
 }
private:
 TWeakObjectPtr<UKMStoryMessengerComponent> Owner;
 TSharedPtr<SVerticalBox> Root;
 TSharedPtr<SBorder> Frame;
 float OpenAge=0;
 TSharedPtr<SScrollBox> Scroll;
 TSharedPtr<SScrollBox> ContactScroll;
 TWeakPtr<SWidget> SelectedContact;
#if !UE_BUILD_SHIPPING
 TWeakPtr<SWidget> FirstReplyButton;
#endif
 bool bRevealContact=false;
 TMap<FString,TWeakPtr<SWidget>> Readable;
 FSlateFontInfo Font,Small;
 int32 Seen=-1;
 int32 SeenScroll=-1;
 bool bScrollToLatest=false;
 TSharedRef<SWidget> Label(const FString& T,bool Quiet=false)
 {return SNew(STextBlock).Text(FText::FromString(T)).Font(Quiet ? Small:Font).ColorAndOpacity(Quiet ? KMPhoneStyle::Muted():KMPhoneStyle::Ink()).AutoWrapText(true);}
 TSharedRef<SWidget> Button(const FString& T,TFunction<FReply()> Callback,bool Enabled=true)
 {return SNew(SButton).ButtonStyle(&KMPhoneStyle::ButtonStyle()).IsFocusable(false).IsEnabled(Enabled)
   .ContentPadding(FMargin(12,9)).OnClicked_Lambda(MoveTemp(Callback))[Label(T)];}
 void Rebuild()
 {
  auto* C=Owner.Get();if(!C || !C->Definition)return;
  const float Offset=Scroll ? Scroll->GetScrollOffset():0;
  bScrollToLatest|=SeenScroll!=C->ScrollRevision || (Scroll && Scroll->GetScrollOffsetOfEnd()-Offset<=1.f);
  SeenScroll=C->ScrollRevision;Seen=C->Revision;Readable.Empty();SelectedContact.Reset();bRevealContact=false;Root->ClearChildren();
#if !UE_BUILD_SHIPPING
  FirstReplyButton.Reset();
#endif
  auto* D=C->Definition.Get();
  Root->AddSlot().AutoHeight().Padding(0,4,0,20)
   [SNew(STextBlock).Text(FText::FromString(TEXT("문자"))).Font(KMPhoneStyle::Font(30,true)).ColorAndOpacity(KMPhoneStyle::Ink())];
  TSharedPtr<SHorizontalBox> Contacts;TSharedPtr<SVerticalBox> Body;
  Root->AddSlot().AutoHeight().Padding(0,0,0,12)
   [SAssignNew(ContactScroll,SScrollBox).Orientation(Orient_Horizontal).ScrollBarVisibility(EVisibility::Visible)
    +SScrollBox::Slot()[SAssignNew(Contacts,SHorizontalBox)]];
  Root->AddSlot().FillHeight(1)[SAssignNew(Body,SVerticalBox)];
  const auto Ts=C->Threads();
  for(FName T:Ts)
  {
   const auto Ids=C->Messages(T);int32 Unread=0;for(FName Id:Ids)if(C->WantsAttention(Id))++Unread;
   const auto* R=Ids.Num() ? C->Row(Ids[0]):nullptr;FString Name=R ? C->Text(R->ContactKey):T.ToString();
   if(Unread)Name+=FString::Printf(TEXT("  · %d"),Unread);
   const bool bSelected=T==C->SelectedThread;
   const TSharedRef<SWidget> Contact=SNew(SButton).ButtonStyle(&KMPhoneStyle::ButtonStyle(bSelected)).IsFocusable(false).ContentPadding(FMargin(12,9))
    .OnClicked_Lambda([Weak=Owner,T](){if(Weak.IsValid())Weak->SelectThread(T);return FReply::Handled();})
    [SNew(STextBlock).Text(FText::FromString(Name)).Font(Font).ColorAndOpacity(bSelected?KMPhoneStyle::Accent():KMPhoneStyle::Ink()).AutoWrapText(false)];
   Contacts->AddSlot().AutoWidth().Padding(0,0,4,0)[Contact];
   if(T==C->SelectedThread){SelectedContact=Contact;bRevealContact=true;}
  }
  const auto Ids=C->Messages(C->SelectedThread);
  if(Ids.IsEmpty())Body->AddSlot().AutoHeight()[Label(C->Text(D->EmptyKey))];
  Body->AddSlot().FillHeight(1)[SAssignNew(Scroll,SScrollBox)];
  for(FName Id:Ids)
  {
   const auto* R=C->Row(Id);FKMMessageState S;if(!R || !C->GetMessageState(Id,S))continue;
   const FString TimeLabel=C->Text(R->TimeKey);
   if(!TimeLabel.IsEmpty())Scroll->AddSlot().HAlign(HAlign_Center).Padding(0,10,12,6)[Label(TimeLabel,true)];
   if(!R->OutgoingAttachmentKey.IsNone())
    Scroll->AddSlot().Padding(40,0,12,10)
     [SNew(SBorder).BorderImage(KMPhoneStyle::Card()).BorderBackgroundColor(KMPhoneStyle::Selected()).Padding(14)
      [SNew(SVerticalBox)
       +SVerticalBox::Slot().AutoHeight()[SNew(SBorder).BorderBackgroundColor(FLinearColor(.84f,.81f,.73f)).Padding(16)[SNew(SBox).HeightOverride(84)]]
       +SVerticalBox::Slot().AutoHeight().Padding(0,8,0,0)[Label(C->Text(R->OutgoingAttachmentKey),true)]]];
   TSharedPtr<SWidget> Last;
   if(!R->IncomingKeys.IsEmpty())
   {
    TSharedPtr<SVerticalBox> Incoming;
    Scroll->AddSlot().Padding(0,0,34,10)[SNew(SBorder).BorderImage(KMPhoneStyle::Card()).BorderBackgroundColor(KMPhoneStyle::Panel()).Padding(14)[SAssignNew(Incoming,SVerticalBox)]];
    for(FName K:R->IncomingKeys){Last=Label(C->Text(K));Incoming->AddSlot().AutoHeight().Padding(0,2)[Last.ToSharedRef()];}
    Readable.Add(Id.ToString(),Last);
   }
   if(S.bSent && R->Replies.IsValidIndex(S.ReplyIndex))
   {
    const auto& Reply=R->Replies[S.ReplyIndex];
    Scroll->AddSlot().Padding(40,0,12,10)[SNew(SBorder).BorderImage(KMPhoneStyle::Card()).BorderBackgroundColor(KMPhoneStyle::Selected()).Padding(14)[Label(C->Text(Reply.SentTextKey))]];
    if(!Reply.ResponseKeys.IsEmpty())
    {
     TSharedPtr<SVerticalBox> Response;
     Scroll->AddSlot().Padding(0,0,34,10)[SNew(SBorder).BorderImage(KMPhoneStyle::Card()).BorderBackgroundColor(KMPhoneStyle::Panel()).Padding(14)[SAssignNew(Response,SVerticalBox)]];
     for(FName K:Reply.ResponseKeys){Last=Label(C->Text(K));Response->AddSlot().AutoHeight().Padding(0,2)[Last.ToSharedRef()];}
     Readable.Add(TEXT("response:")+Id.ToString(),Last);
    }
   }
   const FString Status=S.bActionComplete ? C->Text(R->ActionCompleteKey):!R->ActionPendingKey.IsNone() ? C->Text(R->ActionPendingKey):FString();
   FString State=C->Text(S.bAcknowledged ? D->ConfirmedKey:S.bSent ? D->SentKey:S.bRead ? D->ReadKey:D->UnreadKey);
   if(S.bResolved)State+=TEXT(" · ")+C->Text(R->ResolvedKey);
   if(!Status.IsEmpty())State+=TEXT(" · ")+Status;
   if(S.bSent || !R->IncomingKeys.IsEmpty())Scroll->AddSlot().Padding(0,0,12,16)[Label(State,true)];
  }
  const FName Active=C->ActiveReply();const auto* R=C->Row(Active);FKMMessageState S;
  if(R && C->GetMessageState(Active,S))
  {
   if(S.bSent)
   {
    if(R->bRequireExplicitConfirmation)Body->AddSlot().AutoHeight().Padding(0,12,0,0)[Button(TEXT("회신 확인 · Enter"),[Weak=Owner,Active](){if(Weak.IsValid())Weak->Acknowledge(Active);return FReply::Handled();},S.bResponseSeen)];
   }
   else for(int32 I=0;I<R->Replies.Num();++I)
   {
    const auto Reply=Button(FString::Printf(TEXT("%d · %s"),I+1,*C->Text(R->Replies[I].LabelKey)),
        [Weak=Owner,Active,I](){if(Weak.IsValid())Weak->SendReply(Active,I);return FReply::Handled();},S.bRead);
#if !UE_BUILD_SHIPPING
    if(I==0)FirstReplyButton=Reply;
#endif
    Body->AddSlot().AutoHeight().Padding(0,8,0,0)[Reply];
   }
  }
  Root->AddSlot().AutoHeight().Padding(0,12,0,0)[Label(TEXT("← / → 연락처"),true)];
  TSharedPtr<SHorizontalBox> Navigation;
  Root->AddSlot().AutoHeight().Padding(0,9,0,0)[SAssignNew(Navigation,SHorizontalBox)];
  if(auto* P=Cast<AKMStoryCharacter>(C->GetOwner());P && P->PhoneDocuments->Definition)
   Navigation->AddSlot().FillWidth(1).Padding(0,0,6,0)
    [Button(TEXT("홈 · H"),[Weak=Owner](){if(auto* C=Weak.Get())if(auto* P=Cast<AKMStoryCharacter>(C->GetOwner())){C->Close();P->PhoneDocuments->OpenHome();}return FReply::Handled();})];
  Navigation->AddSlot().FillWidth(1)[Button(TEXT("닫기 · Tab"),[Weak=Owner](){if(Weak.IsValid())Weak->Close();return FReply::Handled();})];
  if(bScrollToLatest)Scroll->ScrollToEnd();else Scroll->SetScrollOffset(Offset);
 }
};
}

UKMStoryMessengerComponent::UKMStoryMessengerComponent()
{
 PrimaryComponentTick.bCanEverTick=true;
 static ConstructorHelpers::FObjectFinder<USoundBase> Sound(TEXT("/Game/Story/Shared/PhoneDocuments/A_PhoneMessage.A_PhoneMessage"));
 NotificationSound=Sound.Object;
}
int32 UKMStoryMessengerComponent::LiveViewCount(){return MessengerLiveViews;}
UKMMessengerSession* UKMStoryMessengerComponent::Session() const
{return GetWorld() && GetWorld()->GetGameInstance() ? GetWorld()->GetGameInstance()->GetSubsystem<UKMMessengerSession>():nullptr;}
const FKMMessageRow* UKMStoryMessengerComponent::Row(FName Id) const
{return Definition && Definition->Messages ? Definition->Messages->FindRow<FKMMessageRow>(Id,TEXT("Messenger"),false):nullptr;}
FString UKMStoryMessengerComponent::Text(FName Key,const FString& Fallback) const
{const auto* M=MessageMode(this);return M && !Key.IsNone() ? M->GetStoryText(Key,Fallback):Fallback;}
bool UKMStoryMessengerComponent::Validate()
{
 if(!Definition || !Definition->Messages || Definition->Messages->GetRowStruct()!=FKMMessageRow::StaticStruct())return false;
 for(FName Id:Definition->Messages->GetRowNames())
 {
  const auto* R=Row(Id);if(!R || R->Thread.IsNone() || R->ContactKey.IsNone() || R->Night<1 || R->Replies.Num()>3)return false;
  if(R->IncomingKeys.IsEmpty() && (R->Replies.IsEmpty() || !R->OutgoingAttachmentKey.IsNone()))return false;
  for(const auto& Reply:R->Replies)
  {
   if(Reply.LabelKey.IsNone() || Reply.SentTextKey.IsNone())return false;
   for(const auto& F:Reply.AcknowledgedFacts)
   {
    if(F.Fact.IsNone() || !Definition->AllowedCommunicationFacts.Contains(F.Fact))return false;
    for(const auto& Physical:R->ActionCompleteConditions)if(Physical.Fact==F.Fact)return false;
   }
  }
  if(!R->ReadFact.IsNone() && !Definition->AllowedCommunicationFacts.Contains(R->ReadFact))return false;
 }
 return true;
}
bool UKMStoryMessengerComponent::CanOpen() const
{
 const auto* M=MessageMode(this);const auto* P=Cast<AKMStoryCharacter>(GetOwner());
 if(!bValid || !M || !P || !P->CanAct() || P->HasPauseMenu() || M->ActiveConversation.IsValid() || !M->AuthoredEndingId.IsNone())return false;
 for(FName Q:Definition->BlockedQuests)if(M->QuestFlow->IsQuestActive(Q))return false;
 return true;
}
void UKMStoryMessengerComponent::Toggle()
{
 if(IsOpen()){Close();return;}if(!CanOpen())return;
 auto* P=Cast<AKMStoryCharacter>(GetOwner());auto* PC=Cast<APlayerController>(P->GetController());auto* V=GetWorld()->GetGameViewport();if(!PC || !V)return;
 P->PhoneDocuments->Close();
 P->Tool->Cancel();
 // Prefer the most recent actionable contact instead of reopening an unrelated old thread.
 FName Preferred;int32 Rank=MIN_int32;
 for(FName T:Threads())for(FName Id:Messages(T))if(WantsAttention(Id))
 {const auto* R=Row(Id);FKMMessageState S;GetMessageState(Id,S);const int32 Score=(S.bSent ? 100000:0)+R->Night*1000+R->Order;if(Score>Rank){Rank=Score;Preferred=T;}}
 if(!Preferred.IsNone())SelectedThread=Preferred;
 if(SelectedThread.IsNone()){const auto Ts=Threads();if(Ts.Num())SelectedThread=Ts.Last();}
 View=SNew(SKMMessenger).Messenger(this);V->AddViewportWidgetContent(View.ToSharedRef(),80);
 P->RefreshPhoneInput();
 UE_LOG(LogTemp,Display,TEXT("KM_MESSENGER_OPEN unread=%d"),UnreadCount());
}
void UKMStoryMessengerComponent::Close()
{
 if(!IsOpen())return;
 if(auto* V=GetWorld() ? GetWorld()->GetGameViewport():nullptr)V->RemoveViewportWidgetContent(View.ToSharedRef());View.Reset();
 if(auto* P=Cast<AKMStoryCharacter>(GetOwner()))P->RefreshPhoneInput();
 UE_LOG(LogTemp,Display,TEXT("KM_MESSENGER_CLOSED"));
}
void UKMStoryMessengerComponent::EndPlay(const EEndPlayReason::Type R){Close();Super::EndPlay(R);}
bool UKMStoryMessengerComponent::HandlePhoneKey(const FKeyEvent& E){return View && View->OnPreviewKeyDown(View->GetCachedGeometry(),E).IsEventHandled();}
FVector4 UKMStoryMessengerComponent::ScreenFraction() const {return View?StaticCastSharedPtr<SKMMessenger>(View)->Area():FVector4();}
#if !UE_BUILD_SHIPPING
TOptional<FVector2D> UKMStoryMessengerComponent::ReviewReplyClickPoint() const
{return View?StaticCastSharedPtr<SKMMessenger>(View)->ReplyClickPoint():TOptional<FVector2D>();}
#endif
bool UKMStoryMessengerComponent::GetMessageState(FName Id,FKMMessageState& State) const
{if(const auto* S=Session())if(const auto* Found=S->History.Find(Id)){State=*Found;return true;}return false;}
TArray<FName> UKMStoryMessengerComponent::Messages(FName Thread) const
{
 TArray<FName> Out;if(!Definition || !Definition->Messages || !Session())return Out;
 for(FName Id:Definition->Messages->GetRowNames())if(const auto* R=Row(Id);R && R->Thread==Thread && Session()->History.Contains(Id))Out.Add(Id);
 Out.Sort([this](FName A,FName B){const auto* X=Row(A);const auto* Y=Row(B);return X->Night==Y->Night ? (X->Order==Y->Order ? A.LexicalLess(B):X->Order<Y->Order):X->Night<Y->Night;});return Out;
}
TArray<FName> UKMStoryMessengerComponent::Threads() const
{
 TArray<FName> Out;if(Definition && Definition->Messages && Session())for(FName Id:Definition->Messages->GetRowNames())if(const auto* R=Row(Id);R && Session()->History.Contains(Id))Out.AddUnique(R->Thread);
 Out.Sort(FNameLexicalLess());return Out;
}
void UKMStoryMessengerComponent::SelectThread(FName T){if(Threads().Contains(T)){SelectedThread=T;++Revision;++ScrollRevision;}}
bool UKMStoryMessengerComponent::WantsAttention(FName Id) const
{
 FKMMessageState S;const auto* R=Row(Id);const auto* M=Cast<AKMCommutePrototypeMode>(MessageMode(this));
 return R && M && R->Night==M->PrototypeDay && R->bNotify && GetMessageState(Id,S) && !S.bResolved &&
  ((!S.bRead && !S.bActionComplete) || (S.bSent && !S.bAcknowledged && CanReply(Id)));
}
int32 UKMStoryMessengerComponent::UnreadCount() const
{int32 N=0;if(const auto* S=Session())for(const auto& P:S->History)if(WantsAttention(P.Key) && !P.Value.bRead)++N;return N;}
FString UKMStoryMessengerComponent::Badge() const
{
 if(!bValid || IsOpen() || !CanOpen())return FString();
 if(const auto* S=Session())for(const auto& P:S->History)if(WantsAttention(P.Key) && P.Value.bSent && !P.Value.bAcknowledged)
  return TEXT("문자 회신 확인 · Tab 휴대전화");
 const int32 N=UnreadCount();return N>0?FString::Printf(TEXT("새 문자 %d개 · Tab 휴대전화"),N):FString();
}
bool UKMStoryMessengerComponent::CanReply(FName Id) const
{
 FKMMessageState S;const auto* R=Row(Id);const auto* M=MessageMode(this);const auto* C=Cast<AKMCommutePrototypeMode>(M);
 return R && M && C && C->PrototypeDay==R->Night && GetMessageState(Id,S) && !S.bAcknowledged && !S.bResolved && !S.bActionComplete &&
  !R->Replies.IsEmpty() && (R->ReplyQuest.IsNone() || M->QuestFlow->IsQuestActive(R->ReplyQuest)) && M->QuestFlow->Requirements(R->ReplyConditions);
}
FName UKMStoryMessengerComponent::ActiveReply() const
{const auto Ids=Messages(SelectedThread);for(int32 I=Ids.Num()-1;I>=0;--I)if(CanReply(Ids[I]))return Ids[I];return NAME_None;}
bool UKMStoryMessengerComponent::MarkRead(FName Id)
{
 if(!IsOpen() || !Row(Id) || Row(Id)->Thread!=SelectedThread || !Session())return false;
 auto* S=Session()->History.Find(Id);if(!S || S->bRead)return false;
 S->bRead=true;++Revision;
 if(const FName ReadFact=Row(Id)->ReadFact;!ReadFact.IsNone())MessageMode(this)->QuestFlow->SetFact(ReadFact,1);
 MessageRead(Id);UE_LOG(LogTemp,Display,TEXT("KM_MESSAGE_READ %s"),*Id.ToString());return true;
}
bool UKMStoryMessengerComponent::ShareAttachment(FName Id)
{
 const auto* R=Row(Id);
 auto* Mode=MessageMode(this);
 if(!CanOpen() || !Session() || !Mode || !R || R->OutgoingAttachmentKey.IsNone() ||
    !Mode->QuestFlow->Requirements(R->ReceiveConditions))return false;
 Session()->History.FindOrAdd(Id);
 ++Revision;++ScrollRevision;
 SelectedThread=R->Thread;
 if(!IsOpen())Toggle();
 SelectThread(R->Thread);
 UE_LOG(LogTemp,Display,TEXT("KM_MESSAGE_ATTACHMENT %s"),*Id.ToString());
 return true;
}
bool UKMStoryMessengerComponent::SendReply(FName Id,int32 Index)
{
 if(!IsOpen() || !CanReply(Id) || !Row(Id)->Replies.IsValidIndex(Index))return false;
 auto* S=Session()->History.Find(Id);if(!S || !S->bRead || S->bSent)return false;
 S->bSent=true;S->ReplyIndex=Index;++Revision;++ScrollRevision;UE_LOG(LogTemp,Display,TEXT("KM_MESSAGE_SENT %s option=%d"),*Id.ToString(),Index+1);
 if(Row(Id)->Replies[Index].ResponseKeys.IsEmpty())
 {
  S->bResponseSeen=true;
  Acknowledge(Id);
 }
 else if(Row(Id)->bNotify)PlayNotification();
 return true;
}
bool UKMStoryMessengerComponent::MarkResponseSeen(FName Id)
{
 if(!IsOpen() || !Row(Id) || Row(Id)->Thread!=SelectedThread || !Session())return false;
 auto* S=Session()->History.Find(Id);if(!S || !S->bSent)return false;
 const bool Changed=!S->bResponseSeen;if(Changed){S->bResponseSeen=true;++Revision;}
 if(!Row(Id)->bRequireExplicitConfirmation && !S->bAcknowledged)Acknowledge(Id);
 return Changed;
}
bool UKMStoryMessengerComponent::Acknowledge(FName Id)
{
 if(!IsOpen() || !CanReply(Id))return false;auto* S=Session()->History.Find(Id);const auto* R=Row(Id);auto* M=MessageMode(this);
 if(!S || !S->bRead || !S->bSent || !S->bResponseSeen || !R->Replies.IsValidIndex(S->ReplyIndex))return false;
 const int32 Index=S->ReplyIndex;S->bAcknowledged=true;++Revision;
 for(const auto& F:R->Replies[Index].AcknowledgedFacts)M->QuestFlow->SetFact(F.Fact,F.Value);
 ReplyAcknowledged(Id,Index);UE_LOG(LogTemp,Display,TEXT("KM_MESSAGE_ACK %s option=%d"),*Id.ToString(),Index+1);return true;
}
void UKMStoryMessengerComponent::TickComponent(float Dt,ELevelTick T,FActorComponentTickFunction* F)
{
 Super::TickComponent(Dt,T,F);auto* M=MessageMode(this);
 if(!bValidated && Definition && M && M->UsesQuestDefinition())
 {
  bValid=Validate();bValidated=true;
  if(bValid)M->QuestFlow->OnQuestCompleted.AddDynamic(this,&UKMStoryMessengerComponent::QuestCompleted);
  else UE_LOG(LogTemp,Error,TEXT("KM_MESSENGER_DEFINITION_INVALID"));
 }
 if(IsOpen() && !CanOpen())Close();
 RefreshMessages();
 if(PendingAutoOpen.IsNone() || !M || !CanOpen())return;
 const double Now=GetWorld()->GetTimeSeconds();
 if(Now<AutoOpenAt || M->SubtitleUntil>Now)return;
 if(!bAutoOpenLineShown)
 {
  constexpr float ReactionSeconds=1.f;
  M->SayStoryText(TEXT("movein.phone.received"), FString(), ReactionSeconds);
  AutoOpenAt=Now+ReactionSeconds;
  bAutoOpenLineShown=true;
  return;
 }
 if(!IsOpen())Toggle();
 SelectThread(PendingAutoOpen);
 UE_LOG(LogTemp,Display,TEXT("KM_MESSAGE_AUTO_OPEN contact=%s"),*PendingAutoOpen.ToString());
 PendingAutoOpen=NAME_None;
}
void UKMStoryMessengerComponent::QuestCompleted(FName Id)
{
 // Travel can follow completion in the same frame, before the pawn's next tick.
 // Latch observed physical completion before the next map captures night history.
 RefreshMessages();
}
void UKMStoryMessengerComponent::PlayNotification()
{
 const double Now=GetWorld()->GetTimeSeconds();
 if(!NotificationSound || Now-LastNotificationTime<.24)return;
 LastNotificationTime=Now;
 UGameplayStatics::PlaySound2D(this,NotificationSound,.72f);
 UE_LOG(LogTemp,Display,TEXT("KM_MESSAGE_NOTIFICATION played"));
}
void UKMStoryMessengerComponent::RefreshMessages()
{
 auto* M=MessageMode(this);const auto* C=Cast<AKMCommutePrototypeMode>(M);auto* S=Session();
 if(!bValid || !C || !C->UsesQuestDefinition() || !S)return;
 for(FName Id:Definition->Messages->GetRowNames())
 {
  const auto* R=Row(Id);
  if(auto* State=S->History.Find(Id);State && !State->bActionComplete && R->ActionCompleteOnNight>R->Night && R->ActionCompleteOnNight==C->PrototypeDay)
  {State->bActionComplete=true;++Revision;UE_LOG(LogTemp,Display,TEXT("KM_MESSAGE_ACTION_COMPLETE_ON_ARRIVAL %s"),*Id.ToString());}
  if(R->Night!=C->PrototypeDay)continue;
  if(R->OutgoingAttachmentKey.IsNone() && !S->History.Contains(Id))
  {
   const bool Resolved=R->bSuppressResolvedBeforeReceive && !R->ResolvedConditions.IsEmpty() && M->QuestFlow->Requirements(R->ResolvedConditions);
   const bool Quiet=CanOpen() && M->SubtitleUntil<=GetWorld()->GetTimeSeconds();
   const bool Eligible=!Resolved && Quiet && M->QuestFlow->Requirements(R->ReceiveConditions) && (R->ReceiveQuest.IsNone() || M->QuestFlow->IsQuestActive(R->ReceiveQuest));
   if(!Eligible)EligibleSince.Remove(Id);
   else
   {
    const double Now=GetWorld()->GetTimeSeconds();const double* At=EligibleSince.Find(Id);
    if(!At)EligibleSince.Add(Id,Now);
    else if(Now-*At>=R->ReceiveDelaySeconds)
    {
     FKMMessageState Initial;
     Initial.bRead=R->IncomingKeys.IsEmpty();
     S->History.Add(Id,Initial);EligibleSince.Remove(Id);++Revision;
     if(R->Thread==SelectedThread)++ScrollRevision;
     if(R->bNotify)PlayNotification();
     if(R->bOpenOnReceive)
     {
      PendingAutoOpen=R->Thread;
      AutoOpenAt=Now+.25;
      bAutoOpenLineShown=false;
     }
     MessageReceived(Id);
     UE_LOG(LogTemp,Display,TEXT("KM_MESSAGE_RECEIVED %s quiet=1"),*Id.ToString());
    }
   }
  }
  if(auto* State=S->History.Find(Id);State && !State->bAcknowledged && !State->bResolved && !R->ResolvedConditions.IsEmpty() && M->QuestFlow->Requirements(R->ResolvedConditions))
  {State->bResolved=true;++Revision;}
  if(auto* State=S->History.Find(Id);State && !State->bActionComplete && !R->ActionCompleteConditions.IsEmpty() && M->QuestFlow->Requirements(R->ActionCompleteConditions,R->bAnyActionComplete))
  {State->bActionComplete=true;++Revision;UE_LOG(LogTemp,Display,TEXT("KM_MESSAGE_ACTION_COMPLETE %s"),*Id.ToString());}
 }
}
