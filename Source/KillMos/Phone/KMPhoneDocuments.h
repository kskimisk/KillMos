#pragma once
#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Engine/DataAsset.h"
#include "GameFramework/SaveGame.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "KMPhoneDocuments.generated.h"

class UTexture2D;
class AKMQuestConversation;
struct FStreamableHandle;

// Images are authored results. The runtime never creates or photographs pixels.
USTRUCT(BlueprintType)
struct FKMPhoneDocument
{
 GENERATED_BODY()
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName Id;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FString Title;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,meta=(MultiLine=true)) FString Body;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName SubjectQuest;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName CompletionFact;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TSoftObjectPtr<UTexture2D> Image;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TSoftObjectPtr<UTexture2D> Thumbnail;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) int32 RuleDay=0;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName TitleKey;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FName> BodyKeys;
 UPROPERTY(EditAnywhere,BlueprintReadWrite) FName ShareMessage;
};
UCLASS(BlueprintType)
class KILLMOS_API UKMPhoneDocumentCatalog : public UDataAsset
{
 GENERATED_BODY()
public:
 UPROPERTY(EditAnywhere,BlueprintReadWrite) TArray<FKMPhoneDocument> Documents;
 const FKMPhoneDocument* Find(FName Id) const;
 bool Validate(FString& Error) const;
};
USTRUCT()
struct FKMPhonePhotoEntry
{
 GENERATED_BODY()
 UPROPERTY() FName Id;
 UPROPERTY() int32 Order=0;
};
UCLASS()
class KILLMOS_API UKMPhoneAlbumSave : public USaveGame
{
 GENERATED_BODY()
public:
 UPROPERTY() int32 Version=1;
 UPROPERTY() TArray<FKMPhonePhotoEntry> Entries;
 UPROPERTY() TArray<FName> RevealedPages;
};
UCLASS()
class KILLMOS_API UKMPhoneAlbumSession : public UGameInstanceSubsystem
{
 GENERATED_BODY()
public:
 static constexpr int32 MaxEntries=64;
 virtual void Initialize(FSubsystemCollectionBase& Collection) override;
 virtual void Deinitialize() override;
 bool IsReady() const { return bReady; }
 bool Has(FName Id) const;
 bool Add(FName Id);
 bool RevealPage(FName Id);
 bool HasPage(FName Id) const { return RevealedPages.Contains(Id); }
 const TArray<FKMPhonePhotoEntry>& Photos() const { return Entries; }
 bool IsSaving() const { return bSaving || SavedRevision<Revision; }
 bool SaveFailed() const { return bSaveFailed; }
 int32 Revision=0;
private:
 UPROPERTY() TArray<FKMPhonePhotoEntry> Entries;
 UPROPERTY() TArray<FName> RevealedPages;
 UPROPERTY() TObjectPtr<UKMPhoneAlbumSave> ActiveSave;
 FString Slot;
 bool bReady=false,bSaving=false,bSaveFailed=false;
 int32 SavedRevision=0;
 void Save();
};
UENUM(BlueprintType)
enum class EKMPhoneDocumentPage : uint8 { Home,Capture,Gallery,Detail,Rules };

UCLASS(ClassGroup=(KillMos),Blueprintable,meta=(BlueprintSpawnableComponent))
class KILLMOS_API UKMPhoneDocumentsComponent : public UActorComponent
{
 GENERATED_BODY()
public:
 UKMPhoneDocumentsComponent();
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Phone") TObjectPtr<UKMPhoneDocumentCatalog> Definition;
 UPROPERTY(EditAnywhere,BlueprintReadWrite,Category="Phone",meta=(ClampMin="100",ClampMax="350")) float MaximumSubjectDistance=240.f;
 bool IsOpen() const { return bOpen; }
 bool OpenSubject(AKMQuestConversation* Subject);
 bool OpenRuleBook(AKMQuestConversation* Subject);
 void TurnRulePage(int32 Direction);
 bool ShareSelectedRule();
 void OpenHome();
 void OpenGallery(int32 Page=0);
 bool OpenPhoto(FName Id);
 void OpenMessages();
 void OpenRules();
 bool HandlePhoneKey(const struct FKeyEvent& Event);
 FString RulesText() const;
 FString DocumentTitle(const FKMPhoneDocument& Doc) const;
 FString DocumentBody(const FKMPhoneDocument& Doc) const;
 FVector4 ScreenFraction() const;
 void Close();
 bool CaptureApprovedSubject();
 bool CanCapture() const;
 bool HasPhoto(FName Id) const;
 UKMPhoneAlbumSession* Album() const;
 const FKMPhoneDocument* Document(FName Id) const;
 TArray<FName> GalleryIds() const;
 EKMPhoneDocumentPage Page() const { return CurrentPage; }
 FName Selected() const { return SelectedId; }
 UTexture2D* SelectedImage() const { return DetailTexture; }
 UTexture2D* Thumbnail(int32 Index) const { return ThumbnailTextures.IsValidIndex(Index) ? ThumbnailTextures[Index].Get():nullptr; }
 int32 GalleryPage() const { return GalleryOffset; }
 FString Status() const { return StatusText; }
 bool IsImageLoading() const { return bLoading; }
 int32 CachedDetailCount() const { return DetailCache.Num(); }
 int32 PendingLoadCount() const;
 int64 CachedImageBytes() const;
 int32 Revision=0;
 static constexpr int32 PageSize=12;
 static constexpr int32 DetailCacheLimit=3;
 virtual void BeginPlay() override;
 virtual void EndPlay(const EEndPlayReason::Type Reason) override;
private:
 friend class SKMPhoneDocuments;
 friend class AKMPhoneReview;
 bool bOpen=false,bValid=false,bLoading=false;
 bool bBook=false,bPocketBook=false;
 double RevealedAt=-10.;
 EKMPhoneDocumentPage CurrentPage=EKMPhoneDocumentPage::Home;
 FName SelectedId;
 int32 GalleryOffset=0,LoadSerial=0,ThumbSerial=0;
 FString StatusText;
 TWeakObjectPtr<AKMQuestConversation> ActiveSubject;
 TSharedPtr<class SKMPhoneDocuments> View;
 TSharedPtr<FStreamableHandle> DetailLoad,ThumbnailLoad;
 UPROPERTY(Transient) TObjectPtr<UTexture2D> DetailTexture;
 UPROPERTY(Transient) TArray<TObjectPtr<UTexture2D>> ThumbnailTextures;
 UPROPERTY(Transient) TMap<FName,TObjectPtr<UTexture2D>> DetailCache;
 TArray<FName> CacheOrder;
 bool Open(EKMPhoneDocumentPage Target);
 bool OpenBookPage(int32 Day, AKMQuestConversation* Subject);
 bool Approved(const AKMQuestConversation* Subject) const;
 void LoadImage(FName Id);
 void LoadThumbnails();
 void AcceptImage(FName Id,UTexture2D* Texture);
 void CancelLoads();
};
