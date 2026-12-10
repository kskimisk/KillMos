#include "KMPhoneDocuments.h"
#include "KMStorySettings.h"
#include "KMPhoneStyle.h"
#include "KMCommuteAuthoring.h"
#include "KMStoryCharacter.h"
#include "KMStoryMessenger.h"
#include "KMStoryMode.h"
#include "Engine/AssetManager.h"
#include "Engine/StreamableManager.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/Texture2D.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Text/STextBlock.h"
#include "Styling/CoreStyle.h"

const FKMPhoneDocument* UKMPhoneDocumentCatalog::Find(FName Id) const
{return Documents.FindByPredicate([Id](const auto& D){return D.Id==Id;});}
bool UKMPhoneDocumentCatalog::Validate(FString& Error) const
{
 TSet<FName> Seen;
 if(Documents.IsEmpty() || Documents.Num()>32){Error=TEXT("catalog size");return false;}
 for(const auto& D:Documents)
 {
  const bool ValidSource=D.RuleDay>0 ? !D.TitleKey.IsNone() && !D.BodyKeys.IsEmpty() :
   !D.SubjectQuest.IsNone() && !D.CompletionFact.IsNone() && !D.Title.IsEmpty();
  if(D.Id.IsNone() || Seen.Contains(D.Id) || !ValidSource || D.Body.Len()>4096 || D.Image.IsNull() || D.Thumbnail.IsNull())
  {Error=D.Id.ToString();return false;}
  Seen.Add(D.Id);
 }
 return true;
}
void UKMPhoneAlbumSession::Initialize(FSubsystemCollectionBase& C)
{
 Super::Initialize(C);Slot=TEXT("Cheongsol_DocumentAlbum_v1");
 FString TestSlot;if(FParse::Value(FCommandLine::Get(),TEXT("KMPhoneAlbumSlot="),TestSlot) && TestSlot.Len()<=48 && !TestSlot.IsEmpty())
 {bool Safe=true;for(TCHAR Ch:TestSlot)Safe&=FChar::IsAlnum(Ch)||Ch==TEXT('_');if(Safe)Slot=TestSlot;}
 const int64 Bytes=IFileManager::Get().FileSize(*(FPaths::ProjectSavedDir()/TEXT("SaveGames")/(Slot+TEXT(".sav"))));
 if(Bytes<0){bReady=true;return;}
 if(Bytes>65536){bReady=true;bSaveFailed=true;return;}
 UGameplayStatics::AsyncLoadGameFromSlot(Slot,0,FAsyncLoadGameFromSlotDelegate::CreateWeakLambda(this,[this](const FString&,int32,USaveGame* Raw)
 {
  auto* S=Cast<UKMPhoneAlbumSave>(Raw);TSet<FName> Seen;
  if(S && S->Version==1 && S->Entries.Num()<=MaxEntries) {
   for(const auto& E:S->Entries)if(!E.Id.IsNone() && E.Id.ToString().Len()<=64 && !Seen.Contains(E.Id))
   {FKMPhonePhotoEntry V;V.Id=E.Id;V.Order=Entries.Num();Entries.Add(V);Seen.Add(E.Id);}
   for(FName Id:S->RevealedPages)if(!Id.IsNone() && Id.ToString().Len()<=64 && RevealedPages.Num()<MaxEntries)
    RevealedPages.AddUnique(Id);
  } else bSaveFailed=true;
  bReady=true;++Revision;SavedRevision=Revision;
 }));
}
void UKMPhoneAlbumSession::Deinitialize(){ActiveSave=nullptr;Super::Deinitialize();}
bool UKMPhoneAlbumSession::Has(FName Id) const{return Entries.ContainsByPredicate([Id](const auto& E){return E.Id==Id;});}
bool UKMPhoneAlbumSession::Add(FName Id)
{
 if(!bReady || Id.IsNone() || Id.ToString().Len()>64 || Has(Id) || Entries.Num()>=MaxEntries)return false;
 FKMPhonePhotoEntry E;E.Id=Id;E.Order=Entries.Num();Entries.Add(E);++Revision;Save();return true;
}
bool UKMPhoneAlbumSession::RevealPage(FName Id)
{
 if(!bReady || Id.IsNone() || RevealedPages.Num()>=MaxEntries || HasPage(Id))return false;
 RevealedPages.Add(Id);++Revision;Save();return true;
}
void UKMPhoneAlbumSession::Save()
{
 if(bSaving || SavedRevision==Revision)return;
 ActiveSave=NewObject<UKMPhoneAlbumSave>(this);ActiveSave->Entries=Entries;ActiveSave->RevealedPages=RevealedPages;bSaving=true;const int32 Requested=Revision;
 UGameplayStatics::AsyncSaveGameToSlot(ActiveSave,Slot,0,FAsyncSaveGameToSlotDelegate::CreateWeakLambda(this,[this,Requested](const FString&,int32,bool OK)
 {bSaving=false;bSaveFailed=!OK;ActiveSave=nullptr;if(OK){SavedRevision=Requested;Save();}}));
}

class SKMPhoneDocuments : public SCompoundWidget
{
public:
 SLATE_BEGIN_ARGS(SKMPhoneDocuments){} SLATE_ARGUMENT(UKMPhoneDocumentsComponent*,Owner) SLATE_END_ARGS()
 void Construct(const FArguments& A)
 {
  Owner=A._Owner;
  SetVisibility(EVisibility::SelfHitTestInvisible);
  SAssignNew(Root,SVerticalBox);
  ChildSlot[KMPhoneStyle::Handset(Frame,Root.ToSharedRef())];
  Refresh();
 }
 virtual bool SupportsKeyboardFocus() const override{return true;}
 virtual FReply OnPreviewKeyDown(const FGeometry&,const FKeyEvent& E) override
 {
  auto* C=Owner.Get();if(!C)return FReply::Handled();const FKey K=E.GetKey();
  if(K==EKeys::Escape || K==EKeys::P || K==EKeys::Tab){C->Close();return FReply::Handled();}
  if(K==EKeys::M){C->OpenMessages();return FReply::Handled();}
  const auto* Settings=UKMStorySettingsSubsystem::Get(C);
  const FKey Interact=Settings ? Settings->GetControlKey(EKMStoryControl::Interact):EKeys::F;
  if((K==EKeys::Enter || K==Interact) && C->Page()==EKMPhoneDocumentPage::Capture){C->CaptureApprovedSubject();return FReply::Handled();}
  if(K==EKeys::G){C->OpenGallery();return FReply::Handled();}
  if(K==EKeys::H){C->OpenHome();return FReply::Handled();}
  if(K==EKeys::Q){C->OpenRules();return FReply::Handled();}
  if(K==EKeys::S && C->Page()==EKMPhoneDocumentPage::Detail && E.IsAltDown())
  {C->ShareSelectedRule();return FReply::Handled();}
  const FKey Digits[]={EKeys::One,EKeys::Two,EKeys::Three,EKeys::Four,EKeys::Five,EKeys::Six,EKeys::Seven,EKeys::Eight,EKeys::Nine};
  if(C->Page()==EKMPhoneDocumentPage::Gallery)for(int32 I=0;I<9;++I)if(K==Digits[I]){const auto Ids=C->GalleryIds();const int32 At=C->GalleryPage()*C->PageSize+I;if(Ids.IsValidIndex(At))C->OpenPhoto(Ids[At]);return FReply::Handled();}
  if(K==EKeys::Left || K==EKeys::Right)
  {
   const int32 Direction=K==EKeys::Right?1:-1;
   if(C->Page()==EKMPhoneDocumentPage::Gallery)C->OpenGallery(C->GalleryPage()+Direction);
   else if(C->bBook)C->TurnRulePage(Direction);
   return FReply::Handled();
  }
  if(K==EKeys::PageDown || K==EKeys::PageUp){if(Scroll)Scroll->SetScrollOffset(FMath::Max(0.f,Scroll->GetScrollOffset()+(K==EKeys::PageDown?250.f:-250.f)));}
  return FReply::Unhandled();
 }
 virtual void Tick(const FGeometry& G,double T,float Dt) override
 {
  SCompoundWidget::Tick(G,T,Dt);auto* C=Owner.Get();if(!C)return;
  const int32 AlbumRevision=C->Album()?C->Album()->Revision:-1;
  if(OpenAge<.18f){OpenAge=FMath::Min(.18f,OpenAge+Dt);Frame->SetRenderTransform(FSlateRenderTransform(FVector2D(460.f*FMath::Square(1.f-OpenAge/.18f),0)));}
  const auto* P=Cast<AKMStoryCharacter>(C->GetOwner());const int32 MsgRevision=P?P->Messenger->Revision:-1;
  if(Seen!=C->Revision || AlbumSeen!=AlbumRevision || MessageSeen!=MsgRevision)
  {
   // The gallery may open before the tiny asynchronous album load completes.
   // Its first ready revision must request thumbnails as well as rebuild text.
   if(AlbumSeen!=AlbumRevision && C->Page()==EKMPhoneDocumentPage::Gallery)C->LoadThumbnails();
   Refresh();
  }
 }
 void ClearImages(){Full.SetResourceObject(nullptr);for(auto& B:Thumbs)B.SetResourceObject(nullptr);}
 void Reveal(){OpenAge=0;Frame->SetRenderTransform(FSlateRenderTransform(FVector2D(460,0)));}
 FVector4 Area() const {const auto G=GetCachedGeometry();const auto O=G.GetAbsolutePosition(),S=G.GetAbsoluteSize();const auto R=Frame->GetCachedGeometry().GetRenderBoundingRect();return S.X>0&&S.Y>0?FVector4((R.Left-O.X)/S.X,(R.Top-O.Y)/S.Y,(R.Right-O.X)/S.X,(R.Bottom-O.Y)/S.Y):FVector4();}
private:
 TWeakObjectPtr<UKMPhoneDocumentsComponent> Owner;
 TSharedPtr<SVerticalBox> Root;
 TSharedPtr<SBorder> Frame;
 TSharedPtr<SScrollBox> Scroll;
 FSlateBrush Full,Thumbs[UKMPhoneDocumentsComponent::PageSize];
 int32 Seen=-1,AlbumSeen=-1,MessageSeen=-1;
 float OpenAge=0;
 TSharedRef<SWidget> Label(const FString& S,int32 Size=20,bool Quiet=false)
 {return SNew(STextBlock).Text(FText::FromString(S)).Font(KMPhoneStyle::Font(Size)).ColorAndOpacity(Quiet?KMPhoneStyle::Muted():KMPhoneStyle::Ink()).AutoWrapText(true);}
 TSharedRef<SWidget> Button(const FString& S,TFunction<void()> F,bool Enabled=true)
 {return SNew(SButton).ButtonStyle(&KMPhoneStyle::ButtonStyle()).IsFocusable(false).IsEnabled(Enabled)
   .HAlign(HAlign_Center).ContentPadding(FMargin(10,9))
   .OnClicked_Lambda([F=MoveTemp(F)](){F();return FReply::Handled();})[Label(S,17)];}
 TSharedRef<SWidget> App(KMPhoneStyle::EApp Icon,const TCHAR* Title,const FString& Detail,TFunction<void()> Open)
 {
  return SNew(SButton).ButtonStyle(&KMPhoneStyle::ButtonStyle()).IsFocusable(false)
   .HAlign(HAlign_Fill).ContentPadding(FMargin(16,15))
   .OnClicked_Lambda([Open=MoveTemp(Open)](){Open();return FReply::Handled();})
   [SNew(SHorizontalBox)
    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0,0,16,0)
     [SNew(SBorder).BorderImage(KMPhoneStyle::Card()).BorderBackgroundColor(KMPhoneStyle::Selected()).Padding(9)
      [SNew(KMPhoneStyle::SAppIcon).App(Icon)]]
    +SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
     [SNew(SVerticalBox)
      +SVerticalBox::Slot().AutoHeight()[Label(Title,22)]
      +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,0)[Label(Detail,15,true)]]
    +SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)[Label(TEXT(">"),22,true)]];
 }
 void Refresh()
 {
  auto* C=Owner.Get();if(!C)return;Seen=C->Revision;AlbumSeen=C->Album()?C->Album()->Revision:-1;
  const auto* P=Cast<AKMStoryCharacter>(C->GetOwner());MessageSeen=P?P->Messenger->Revision:-1;
  Root->ClearChildren();Scroll.Reset();ClearImages();const auto W=Owner;
  const auto* D=C->Document(C->Selected());
  const auto Page=C->Page();
  const FString Title=D && D->RuleDay>0 && (Page==EKMPhoneDocumentPage::Capture || Page==EKMPhoneDocumentPage::Detail)
   ? C->DocumentTitle(*D)
   : Page==EKMPhoneDocumentPage::Home?TEXT("휴대전화"):Page==EKMPhoneDocumentPage::Capture?TEXT("문서 기록"):Page==EKMPhoneDocumentPage::Gallery?TEXT("갤러리"):Page==EKMPhoneDocumentPage::Rules?TEXT("수칙 · 기록"):D?D->Title:TEXT("사진");
  Root->AddSlot().AutoHeight().Padding(0,4,0,20)
   [SNew(STextBlock).Text(FText::FromString(Title)).Font(KMPhoneStyle::Font(30,true)).ColorAndOpacity(KMPhoneStyle::Ink()).AutoWrapText(true)];
  if(C->Page()==EKMPhoneDocumentPage::Home)
  {
   using KMPhoneStyle::EApp;
   const int32 Unread=P?P->Messenger->UnreadCount():0;
   Root->AddSlot().FillHeight(1)[SNew(SVerticalBox)
    +SVerticalBox::Slot().AutoHeight().Padding(0,4,0,9)
     [App(EApp::Messages,TEXT("문자"),Unread>0?FString::Printf(TEXT("M  ·  확인할 문자 %d개"),Unread):FString(TEXT("M")),[W](){if(W.IsValid())W->OpenMessages();})]
    +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,9)
     [App(EApp::Gallery,TEXT("갤러리"),TEXT("G"),[W](){if(W.IsValid())W->OpenGallery();})]
    +SVerticalBox::Slot().AutoHeight()
     [App(EApp::Rules,TEXT("수칙 · 기록"),TEXT("Q"),[W](){if(W.IsValid())W->OpenRules();})]];
   Root->AddSlot().AutoHeight().Padding(0,0,0,12)
    [Label(TEXT("기록할 메모나 게시물 앞에서 F를 누르세요."),16,true)];
  }
  else if(C->Page()==EKMPhoneDocumentPage::Rules)
   Root->AddSlot().FillHeight(1)
    [SNew(SBorder).BorderImage(KMPhoneStyle::Card()).BorderBackgroundColor(KMPhoneStyle::Panel()).Padding(16)
     [SAssignNew(Scroll,SScrollBox)+SScrollBox::Slot().Padding(0,0,9,0)[Label(C->RulesText(),20)]]];
  else if(C->Page()==EKMPhoneDocumentPage::Gallery)
  {
   const auto Ids=C->GalleryIds();
   if(!Ids.IsEmpty())
    Root->AddSlot().AutoHeight().Padding(0,0,0,12)[Label(FString::Printf(TEXT("기록한 사진 %d장"),Ids.Num()),17,true)];
   Root->AddSlot().FillHeight(1)[SAssignNew(Scroll,SScrollBox)];
   if(Ids.IsEmpty())
    Scroll->AddSlot()
     [SNew(SBorder).BorderImage(KMPhoneStyle::Card()).BorderBackgroundColor(KMPhoneStyle::Panel()).Padding(20)
      [SNew(SVerticalBox)
       +SVerticalBox::Slot().AutoHeight().Padding(0,0,0,10)[SNew(KMPhoneStyle::SAppIcon).App(KMPhoneStyle::EApp::Gallery)]
       +SVerticalBox::Slot().AutoHeight()[Label(TEXT("아직 기록한 사진이 없습니다."),18,true)]]];
   for(int32 Y=0;Y*3<C->PageSize;++Y)
   {
    if(!Ids.IsValidIndex(C->GalleryPage()*C->PageSize+Y*3))break;
    TSharedPtr<SHorizontalBox> Row;Scroll->AddSlot().Padding(0,3)[SNew(SBox).HeightOverride(165)[SAssignNew(Row,SHorizontalBox)]];
    for(int32 X=0;X<3;++X)
    {
     const int32 I=Y*3+X,At=C->GalleryPage()*C->PageSize+I;
     if(I>=C->PageSize || !Ids.IsValidIndex(At)){Row->AddSlot().FillWidth(1)[SNullWidget::NullWidget];continue;}
     const FName Id=Ids[At];const auto* Doc=C->Document(Id);Thumbs[I].SetResourceObject(C->Thumbnail(I));Thumbs[I].ImageSize=FVector2D(72,108);Thumbs[I].DrawAs=ESlateBrushDrawType::Image;
     Row->AddSlot().FillWidth(1).Padding(3,0)[SNew(SButton).ButtonStyle(&KMPhoneStyle::ButtonStyle()).IsFocusable(false).HAlign(HAlign_Fill).VAlign(VAlign_Fill).ContentPadding(5).OnClicked_Lambda([W,Id](){if(W.IsValid())W->OpenPhoto(Id);return FReply::Handled();})
      [SNew(SVerticalBox)+SVerticalBox::Slot().AutoHeight()[SNew(SBox).HeightOverride(96)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(&Thumbs[I])]]]
       +SVerticalBox::Slot().AutoHeight()[SNew(SBox).WidthOverride(110).HeightOverride(53)
        [Label(Doc && Doc->RuleDay>0?Doc->Title:Doc?C->DocumentTitle(*Doc):TEXT("기록"),13)]]]];
    }
   }
   if(Ids.Num()>C->PageSize)
    Root->AddSlot().AutoHeight().Padding(0,12)[SNew(SHorizontalBox)
     +SHorizontalBox::Slot().FillWidth(1).Padding(0,0,3,0)[Button(TEXT("< 이전"),[W](){if(W.IsValid())W->OpenGallery(W->GalleryPage()-1);},C->GalleryPage()>0)]
     +SHorizontalBox::Slot().FillWidth(1).Padding(3,0,0,0)[Button(TEXT("다음 >"),[W](){if(W.IsValid())W->OpenGallery(W->GalleryPage()+1);},(C->GalleryPage()+1)*C->PageSize<Ids.Num())]];
  }
  else
  {
   Full.SetResourceObject(C->SelectedImage());Full.ImageSize=FVector2D(360,540);Full.DrawAs=ESlateBrushDrawType::Image;
   Root->AddSlot().FillHeight(1)[SAssignNew(Scroll,SScrollBox)];
   if(D && D->RuleDay>0)
   {
    Scroll->AddSlot()[SNew(SBox).MinDesiredHeight(510)
     [SNew(SOverlay)
      +SOverlay::Slot()[SNew(SImage).Image(&Full)]
      +SOverlay::Slot().Padding(24,28)
       [SNew(STextBlock).Font(KMPhoneStyle::Font(21)).AutoWrapText(true)
        .Text(FText::FromString(C->DocumentBody(*D)))
        .ColorAndOpacity_Lambda([W]()
        {
         const auto* P=W.Get();
         const float Alpha=P?FMath::Clamp(float(P->GetWorld()->GetTimeSeconds()-P->RevealedAt)/.65f,0.f,1.f):0.f;
         return FSlateColor(FLinearColor(.10f,.075f,.06f,Alpha));
        })]]];
    if(C->bBook)Root->AddSlot().AutoHeight().Padding(0,5)[Label(TEXT("← / → 책장 넘기기"),16,true)];
    if(Page==EKMPhoneDocumentPage::Detail && !D->ShareMessage.IsNone())
     Root->AddSlot().AutoHeight().Padding(0,8)[Button(TEXT("친구에게 보여 주기 · Alt+S"),[W](){if(W.IsValid())W->ShareSelectedRule();})];
   }
   else
   {
    Scroll->AddSlot()[SNew(SBox).HeightOverride(510)[SNew(SScaleBox).Stretch(EStretch::ScaleToFit)[SNew(SImage).Image(&Full)]]];
    Scroll->AddSlot().Padding(0,16)[Label(C->IsImageLoading()?TEXT("사진을 여는 중…"):D?D->Body:TEXT("문서를 찾을 수 없습니다."),20)];
   }
   if(C->Page()==EKMPhoneDocumentPage::Capture)
    Root->AddSlot().AutoHeight().Padding(0,12)
     [SNew(SButton).ButtonStyle(&KMPhoneStyle::ButtonStyle()).IsFocusable(false).HAlign(HAlign_Center)
      .ContentPadding(FMargin(10,9)).IsEnabled_Lambda([W](){return W.IsValid() && W->CanCapture();})
      .OnClicked_Lambda([W](){if(W.IsValid())W->CaptureApprovedSubject();return FReply::Handled();})
      [Label(C->HasPhoto(C->Selected())?TEXT("기록 확인 · F"):TEXT("사진으로 기록 · F"),17)]];
  }
  if(!C->Status().IsEmpty())Root->AddSlot().AutoHeight().Padding(0,4)[Label(C->Status(),16,true)];
  Root->AddSlot().AutoHeight()[SNew(STextBlock).Font(KMPhoneStyle::Font(13)).ColorAndOpacity(KMPhoneStyle::Muted()).Text_Lambda([W]()
  {const auto* A=W.IsValid()?W->Album():nullptr;return FText::FromString(!A || !A->IsReady()?TEXT("기록을 불러오는 중…"):A->SaveFailed()?TEXT("기록 저장을 완료하지 못했습니다."):A->IsSaving()?TEXT("기록 저장 중…"):TEXT(""));})];
  TSharedPtr<SHorizontalBox> Navigation;
  Root->AddSlot().AutoHeight().Padding(0,12,0,0)[SAssignNew(Navigation,SHorizontalBox)];
  if(Page!=EKMPhoneDocumentPage::Home)
   Navigation->AddSlot().FillWidth(1).Padding(0,0,6,0)[Button(TEXT("홈 · H"),[W](){if(W.IsValid())W->OpenHome();})];
  if(Page!=EKMPhoneDocumentPage::Home && Page!=EKMPhoneDocumentPage::Gallery)
   Navigation->AddSlot().FillWidth(1).Padding(0,0,6,0)[Button(TEXT("갤러리 · G"),[W](){if(W.IsValid())W->OpenGallery();})];
  Navigation->AddSlot().FillWidth(1)[Button(TEXT("닫기 · Tab"),[W](){if(W.IsValid())W->Close();})];
 }
};

UKMPhoneDocumentsComponent::UKMPhoneDocumentsComponent(){PrimaryComponentTick.bCanEverTick=false;}
void UKMPhoneDocumentsComponent::BeginPlay(){Super::BeginPlay();FString Error;bValid=Definition && Definition->Validate(Error);if(Definition && !bValid)UE_LOG(LogTemp,Error,TEXT("KM_PHONE_INVALID %s"),*Error);}
UKMPhoneAlbumSession* UKMPhoneDocumentsComponent::Album() const{return GetWorld() && GetWorld()->GetGameInstance()?GetWorld()->GetGameInstance()->GetSubsystem<UKMPhoneAlbumSession>():nullptr;}
const FKMPhoneDocument* UKMPhoneDocumentsComponent::Document(FName Id) const{return Definition?Definition->Find(Id):nullptr;}
bool UKMPhoneDocumentsComponent::HasPhoto(FName Id) const{return Album() && Album()->Has(Id);}
TArray<FName> UKMPhoneDocumentsComponent::GalleryIds() const
{TArray<FName> Out;if(const auto* A=Album())for(int32 I=A->Photos().Num()-1;I>=0;--I)if(Document(A->Photos()[I].Id))Out.Add(A->Photos()[I].Id);return Out;}
bool UKMPhoneDocumentsComponent::Approved(const AKMQuestConversation* S) const
{
 const auto* D=S?Document(S->PhoneSubjectId):nullptr;const auto* M=GetWorld()?GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr;
 const auto* P=Cast<AKMStoryCharacter>(GetOwner());
 return bValid && IsValid(S) && S->GetWorld()==GetWorld() && !S->IsHidden() && D && D->SubjectQuest==S->RequiredQuest && D->CompletionFact==S->CompletionFact &&
  S->IsIndependent() && S->Action==EKMEditableAction::Use && !(S->bOneShot && S->bCompleted) && S->QuestAllowsUse(M) && S->InteractionFactSatisfied(M) &&
  (!S->RequiredNearbyActor || FVector::Dist(S->GetActorLocation(),S->RequiredNearbyActor->GetActorLocation())<=S->RequiredActorDistance) &&
  P && P->CanAct() && !P->HasPauseMenu() && M && M->AuthoredEndingId.IsNone() && !M->ActiveConversation.IsValid() &&
  P->CanReach(S,MaximumSubjectDistance,.55f);
}
bool UKMPhoneDocumentsComponent::Open(EKMPhoneDocumentPage Target)
{
 auto* P=Cast<AKMStoryCharacter>(GetOwner());auto* M=GetWorld()?GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr;
 if(!bValid || !P || !P->CanAct() || P->HasPauseMenu() || !M || M->ActiveConversation.IsValid() || !M->AuthoredEndingId.IsNone())return false;
 auto* PC=Cast<APlayerController>(P->GetController());auto* V=GetWorld()->GetGameViewport();if(!PC || !V)return false;
 P->Messenger->Close();P->Tool->Cancel();
 if(Target!=EKMPhoneDocumentPage::Capture){bBook=false;bPocketBook=false;RevealedAt=-10.;}
 CurrentPage=Target;++Revision;
 if(!View)View=SNew(SKMPhoneDocuments).Owner(this);
 if(!bOpen){V->AddViewportWidgetContent(View.ToSharedRef(),80);bOpen=true;View->Reveal();}
 P->RefreshPhoneInput();return true;
}
bool UKMPhoneDocumentsComponent::OpenSubject(AKMQuestConversation* S)
{if(!Approved(S) || !Open(EKMPhoneDocumentPage::Capture))return false;bBook=false;ActiveSubject=S;SelectedId=S->PhoneSubjectId;StatusText=TEXT("기록할 문서를 확인하세요.");LoadImage(SelectedId);return true;}
bool UKMPhoneDocumentsComponent::OpenRuleBook(AKMQuestConversation* S)
{
 auto* Mode=GetWorld()->GetAuthGameMode<AKMCommutePrototypeMode>();
 auto* Player=Cast<AKMStoryCharacter>(GetOwner());
 if(!Mode || !Player || !S || !S->QuestAllowsUse(Mode) || !Player->CanReach(S,MaximumSubjectDistance,.55f)
    || !Definition || !Album() || !Album()->IsReady())return false;
 return OpenBookPage(Mode->PrototypeDay,S);
}
bool UKMPhoneDocumentsComponent::OpenBookPage(int32 Day,AKMQuestConversation* Subject)
{
 if(!Definition || !Album() || !Album()->IsReady())return false;
 const auto* Page=Definition->Documents.FindByPredicate([Day](const auto& D){return D.RuleDay==Day;});
 if(!Page || !Open(EKMPhoneDocumentPage::Capture))return false;
 bBook=true;bPocketBook=!Subject;ActiveSubject=Subject;SelectedId=Page->Id;StatusText.Reset();
 RevealedAt=-10.;
 if(Album()->RevealPage(SelectedId))
 {
  RevealedAt=GetWorld()->GetTimeSeconds()+.25;
  UE_LOG(LogTemp,Display,TEXT("KM_RULE_BOOK_REVEAL %s"),*SelectedId.ToString());
 }
 LoadImage(SelectedId);
 if(Day==3 && Subject)
  if(auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>(); Mode && Mode->QuestFlow->IsQuestActive(TEXT("ding.day.rules")))
   Mode->QuestFlow->SetFact(TEXT("ding.day.rules.read"),1);
 return true;
}
void UKMPhoneDocumentsComponent::TurnRulePage(int32 Direction)
{
 if(!bBook || !Definition || !Album())return;
 const auto* Mode=GetWorld()->GetAuthGameMode<AKMCommutePrototypeMode>();
 if(!Mode)return;
 TArray<FName> Pages;
 for(const auto& D:Definition->Documents)
  if(D.RuleDay>0 && D.RuleDay<=Mode->PrototypeDay && Album()->HasPage(D.Id))Pages.Add(D.Id);
 const int32 Index=Pages.IndexOfByKey(SelectedId)+Direction;
 if(Pages.IsValidIndex(Index)){SelectedId=Pages[Index];RevealedAt=-10.;LoadImage(SelectedId);}
}
bool UKMPhoneDocumentsComponent::ShareSelectedRule()
{
 auto* Player=Cast<AKMStoryCharacter>(GetOwner());
 const auto* Page=Document(SelectedId);
 return Player && CurrentPage==EKMPhoneDocumentPage::Detail && Page && HasPhoto(SelectedId)
  && !Page->ShareMessage.IsNone() && Player->Messenger->ShareAttachment(Page->ShareMessage);
}
FString UKMPhoneDocumentsComponent::DocumentTitle(const FKMPhoneDocument& Doc) const
{
 const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 return Mode?Mode->GetStoryText(Doc.TitleKey,Doc.Title):Doc.Title;
}
FString UKMPhoneDocumentsComponent::DocumentBody(const FKMPhoneDocument& Doc) const
{
 const auto* Mode=GetWorld()->GetAuthGameMode<AKMStoryMode>();
 if(!Mode || Doc.BodyKeys.IsEmpty())return Doc.Body;
 TArray<FString> Lines;
 for(FName Key:Doc.BodyKeys)Lines.Add(Mode->GetStoryText(Key,FString()));
 return FString::Join(Lines,TEXT("\n\n"));
}
void UKMPhoneDocumentsComponent::OpenHome(){if(Open(EKMPhoneDocumentPage::Home)){ActiveSubject.Reset();StatusText.Empty();CancelLoads();}}
void UKMPhoneDocumentsComponent::OpenRules()
{
 // Thursday opens inside the restaurant route, away from the lodging desk.
 const auto* Mode=GetWorld()->GetAuthGameMode<AKMCommutePrototypeMode>();
 if(Mode && Mode->PrototypeDay==5 && Album() &&
    (Album()->HasPage(TEXT("cheongsol.rules.monday")) || Album()->HasPage(TEXT("cheongsol.rules.tuesday")) ||
     Album()->HasPage(TEXT("cheongsol.rules.wednesday"))) && OpenBookPage(5,nullptr))return;
 if(Open(EKMPhoneDocumentPage::Rules)){ActiveSubject.Reset();StatusText.Empty();CancelLoads();}
}
FString UKMPhoneDocumentsComponent::RulesText() const
{
 const auto* M=GetWorld()?GetWorld()->GetAuthGameMode<AKMStoryMode>():nullptr;
 if(!M)return FString();
 const auto* Commute=Cast<AKMCommutePrototypeMode>(M);
 const bool BookDay=Commute && Commute->UsesQuestDefinition() &&
  Commute->PrototypeDay>=2 && Commute->PrototypeDay<=5 && Definition &&
  Definition->Documents.ContainsByPredicate([](const auto& D){return D.RuleDay==2;});
 FString Text=BookDay?FString():M->NotesText();
 if(Album() && Definition)for(const auto& D:Definition->Documents)
  if(D.RuleDay>0 && Album()->HasPage(D.Id) && (!Commute || D.RuleDay<=Commute->PrototypeDay))
  {
   if(!Text.IsEmpty())Text+=TEXT("\n\n");
   Text+=DocumentTitle(D)+TEXT("\n\n")+DocumentBody(D);
  }
 return BookDay && Text.IsEmpty()?TEXT("아직 확인한 입주규칙서가 없습니다."):Text;
}
bool UKMPhoneDocumentsComponent::HandlePhoneKey(const FKeyEvent& E){return bOpen && View && View->OnPreviewKeyDown(View->GetCachedGeometry(),E).IsEventHandled();}
FVector4 UKMPhoneDocumentsComponent::ScreenFraction() const{return View?View->Area():FVector4();}
void UKMPhoneDocumentsComponent::OpenGallery(int32 Page)
{if(Open(EKMPhoneDocumentPage::Gallery)){ActiveSubject.Reset();StatusText.Empty();const int32 N=GalleryIds().Num();GalleryOffset=FMath::Clamp(Page,0,FMath::Max(0,(N-1)/PageSize));LoadThumbnails();}}
bool UKMPhoneDocumentsComponent::OpenPhoto(FName Id)
{if(!HasPhoto(Id) || !Document(Id) || !Open(EKMPhoneDocumentPage::Detail))return false;ActiveSubject.Reset();SelectedId=Id;StatusText.Empty();LoadImage(Id);return true;}
void UKMPhoneDocumentsComponent::OpenMessages(){auto* P=Cast<AKMStoryCharacter>(GetOwner());Close();if(P)P->Messenger->Toggle();}
bool UKMPhoneDocumentsComponent::CanCapture() const
{
 if(!bOpen || bLoading || !DetailTexture || CurrentPage!=EKMPhoneDocumentPage::Capture || !Album() ||
    !Album()->IsReady() || (!HasPhoto(SelectedId) && Album()->Photos().Num()>=UKMPhoneAlbumSession::MaxEntries))return false;
 if(!bBook)return Approved(ActiveSubject.Get());
 const auto* P=Cast<AKMStoryCharacter>(GetOwner());
 const auto* Book=ActiveSubject.Get();
 return P && P->CanAct() && (bPocketBook || (Book && P->CanReach(Book,MaximumSubjectDistance,.55f)))
  && Album()->HasPage(SelectedId) && GetWorld()->GetTimeSeconds()>=RevealedAt+.65;
}
bool UKMPhoneDocumentsComponent::CaptureApprovedSubject()
{
 if(!CanCapture()){StatusText=TEXT("지금은 이 문서를 기록할 수 없습니다.");++Revision;return false;}
 if(bBook)
 {
  if(!HasPhoto(SelectedId) && !Album()->Add(SelectedId))return false;
  UE_LOG(LogTemp,Display,TEXT("KM_RULE_BOOK_PHOTO %s count=%d"),*SelectedId.ToString(),Album()->Photos().Num());
  return OpenPhoto(SelectedId);
 }
 auto* S=ActiveSubject.Get();auto* M=GetWorld()->GetAuthGameMode<AKMStoryMode>();const FName Id=S->PhoneSubjectId;
 if(!HasPhoto(Id) && !Album()->Add(Id))return false;
 // Preserve the placed subject's original completion/event semantics, after a
 // whitelist + quest + physical reach check. Album contents never finish quests.
 const bool Completed=S->AKMStoryEditableProp::UseIndependently(M);
 if(!Completed)return false;
 OpenPhoto(Id);StatusText=TEXT("갤러리에 기록했습니다.");++Revision;
 UE_LOG(LogTemp,Display,TEXT("KM_PHONE_DOCUMENT_REGISTER id=%s entries=%d"),*Id.ToString(),Album()->Photos().Num());return true;
}
void UKMPhoneDocumentsComponent::Close()
{
 const bool WasOpen=bOpen;
 if(bOpen && View)if(auto* V=GetWorld()?GetWorld()->GetGameViewport():nullptr)V->RemoveViewportWidgetContent(View.ToSharedRef());
 bOpen=false;ActiveSubject.Reset();CancelLoads();if(View)View->ClearImages();
 if(WasOpen)if(auto* P=Cast<AKMStoryCharacter>(GetOwner()))P->RefreshPhoneInput();
}
void UKMPhoneDocumentsComponent::CancelLoads()
{if(View)View->ClearImages();++LoadSerial;++ThumbSerial;if(DetailLoad)DetailLoad->CancelHandle();if(ThumbnailLoad)ThumbnailLoad->CancelHandle();DetailLoad.Reset();ThumbnailLoad.Reset();bLoading=false;ThumbnailTextures.Empty();DetailTexture=nullptr;}
void UKMPhoneDocumentsComponent::AcceptImage(FName Id,UTexture2D* T)
{
 if(!T){StatusText=TEXT("이미지를 불러오지 못했습니다. 문서를 다시 확인해 주세요.");return;}DetailCache.Add(Id,T);CacheOrder.Remove(Id);CacheOrder.Add(Id);
 while(CacheOrder.Num()>DetailCacheLimit){DetailCache.Remove(CacheOrder[0]);CacheOrder.RemoveAt(0);}
 if(SelectedId==Id)DetailTexture=T;
}
void UKMPhoneDocumentsComponent::LoadImage(FName Id)
{
 CancelLoads();const auto* D=Document(Id);if(!D)return;
 if(auto* Found=DetailCache.Find(Id)){AcceptImage(Id,*Found);++Revision;return;}
 bLoading=true;const int32 Serial=LoadSerial;const auto Path=D->Image.ToSoftObjectPath();TWeakObjectPtr<UKMPhoneDocumentsComponent> Weak(this);
 DetailLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(Path,FStreamableDelegate::CreateLambda([Weak,Serial,Id,Path]()
 {if(auto* C=Weak.Get();C && C->bOpen && Serial==C->LoadSerial){C->bLoading=false;C->AcceptImage(Id,Cast<UTexture2D>(Path.ResolveObject()));C->DetailLoad.Reset();++C->Revision;}}));
 ++Revision;
}
void UKMPhoneDocumentsComponent::LoadThumbnails()
{
 CancelLoads();ThumbnailTextures.SetNum(PageSize);const auto Ids=GalleryIds();TArray<FSoftObjectPath> Paths;
 for(int32 I=0;I<PageSize;++I)if(Ids.IsValidIndex(GalleryOffset*PageSize+I))Paths.Add(Document(Ids[GalleryOffset*PageSize+I])->Thumbnail.ToSoftObjectPath());
 if(Paths.IsEmpty())return;const int32 Serial=ThumbSerial;TWeakObjectPtr<UKMPhoneDocumentsComponent> Weak(this);
 ThumbnailLoad=UAssetManager::GetStreamableManager().RequestAsyncLoad(Paths,FStreamableDelegate::CreateLambda([Weak,Serial,Paths]()
 {if(auto* C=Weak.Get();C && C->bOpen && Serial==C->ThumbSerial){for(int32 I=0;I<Paths.Num();++I)C->ThumbnailTextures[I]=Cast<UTexture2D>(Paths[I].ResolveObject());C->ThumbnailLoad.Reset();++C->Revision;}}));
}
int32 UKMPhoneDocumentsComponent::PendingLoadCount() const{return int32(DetailLoad.IsValid())+int32(ThumbnailLoad.IsValid());}
int64 UKMPhoneDocumentsComponent::CachedImageBytes() const
{TSet<const UTexture2D*> Seen;int64 N=0;for(const auto& V:DetailCache)if(V.Value){Seen.Add(V.Value);N+=V.Value->CalcTextureMemorySizeEnum(TMC_ResidentMips);}for(const auto& T:ThumbnailTextures)if(T && !Seen.Contains(T)){Seen.Add(T);N+=T->CalcTextureMemorySizeEnum(TMC_ResidentMips);}return N;}
void UKMPhoneDocumentsComponent::EndPlay(const EEndPlayReason::Type R){Close();View.Reset();DetailCache.Empty();CacheOrder.Empty();Super::EndPlay(R);}
