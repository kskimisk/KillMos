#include "KMStoryStageSettings.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"

namespace
{
bool ReadVector(const TSharedPtr<FJsonValue>& V,FVector& Out)
{
 if(!V.IsValid() || V->Type!=EJson::Array || V->AsArray().Num()!=3) return false;
 double C[3];
 for(int I=0;I<3;++I) if(!V->AsArray()[I]->TryGetNumber(C[I]) || !FMath::IsFinite(C[I]) || FMath::Abs(C[I])>10000) return false;
 Out=FVector(C[0],C[1],C[2]); return true;
}
}
FString UKMStoryStageSettings::FilePath() const { return FPaths::ProjectConfigDir()/TEXT("StoryStages.json"); }
bool UKMStoryStageSettings::Reload()
{
 FString Source,Csv;
 if(!FFileHelper::LoadFileToString(Source,*FilePath())) { CsvError=TEXT("StoryStages.json: file missing"); return false; }
 if(!FFileHelper::LoadFileToString(Csv,*TextCsvPath())) { CsvError=TEXT("StoryText.csv: file missing"); return false; }
 return ApplyConfiguration(Source,Csv);
}
bool UKMStoryStageSettings::ApplyConfiguration(const FString& Json,const FString& Csv)
{
 const auto Previous=Data;
 if(!ApplyJson(Json)) { CsvError=TEXT("StoryStages.json: invalid configuration"); return false; }
 if(!ApplyTextCsv(Csv)) { Data=Previous; return false; }
 return true;
}
bool UKMStoryStageSettings::ApplyJson(const FString& Source)
{
 TSharedPtr<FJsonObject> Candidate;
 if(!FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source),Candidate) || !Candidate.IsValid()) return false;
 double Version=0; if(!Candidate->TryGetNumberField(TEXT("version"),Version) || Version!=1) return false;
 const TSharedPtr<FJsonObject>* Relay=nullptr;
 if(Candidate->TryGetObjectField(TEXT("relay"),Relay))
 {
  const TArray<TSharedPtr<FJsonValue>>* Modes=nullptr;
  if((*Relay)->TryGetArrayField(TEXT("circuits"),Modes))
  {
   TSet<FString> Seen;
   for(const auto& V:*Modes) { FString M; if(!V->TryGetString(M) || (M!=TEXT("lights") && M!=TEXT("gate") && M!=TEXT("off")) || Seen.Contains(M)) return false; Seen.Add(M); }
   if(!Seen.Contains(TEXT("lights")) || !Seen.Contains(TEXT("gate"))) return false;
  }
  const TArray<TSharedPtr<FJsonValue>>* Geometry=nullptr;
  if((*Relay)->TryGetArrayField(TEXT("geometry"),Geometry))
  {
   if(Geometry->Num()>96) return false;
   for(const auto& V:*Geometry)
   {
    if(V->Type!=EJson::Object) return false;
    const auto O=V->AsObject(); FVector P,S;
    if(!ReadVector(O->TryGetField(TEXT("position")),P) || !ReadVector(O->TryGetField(TEXT("size")),S) || S.GetMin()<=0 || S.GetMax()>5000) return false;
   }
  }
 }
 const TSharedPtr<FJsonObject>* Archive=nullptr;
 if(auto V=Candidate->TryGetField(TEXT("archive")); V.IsValid() && V->Type!=EJson::Object) return false;
 if(Candidate->TryGetObjectField(TEXT("archive"),Archive))
 {
  for(const TCHAR* K:{TEXT("enabled"),TEXT("required"),TEXT("requireClues")})
   if(auto V=(*Archive)->TryGetField(K); V.IsValid() && V->Type!=EJson::Boolean) return false;
  const TSharedPtr<FJsonObject>* Code=nullptr;
  if((*Archive)->TryGetObjectField(TEXT("code"),Code))
   for(const TCHAR* K:{TEXT("a"),TEXT("b"),TEXT("c")})
    if(auto V=(*Code)->TryGetField(K); V.IsValid()) { double N; if(!V->TryGetNumber(N) || !FMath::IsFinite(N) || N<1 || N>4 || FMath::FloorToDouble(N)!=N) return false; }
  const TArray<TSharedPtr<FJsonValue>>* Geometry=nullptr;
  if((*Archive)->TryGetArrayField(TEXT("geometry"),Geometry))
  {
   if(Geometry->Num()>96) return false;
   for(const auto& V:*Geometry) { if(V->Type!=EJson::Object) return false; const auto O=V->AsObject(); FVector P,S; if(!ReadVector(O->TryGetField(TEXT("position")),P) || !ReadVector(O->TryGetField(TEXT("size")),S) || S.GetMin()<=0 || S.GetMax()>5000) return false; }
  }
 }
 const TSharedPtr<FJsonObject>* Curtain=nullptr;
 if(Candidate->TryGetObjectField(TEXT("curtain"),Curtain))
 {
  for(const TCHAR* K:{TEXT("closedPosition"),TEXT("openPosition"),TEXT("cordPosition"),TEXT("closedSize"),TEXT("openSize")})
   if(auto V=(*Curtain)->TryGetField(K); V.IsValid()) { FVector P; if(!ReadVector(V,P)) return false; if(FString(K).EndsWith(TEXT("Size")) && (P.GetMin()<=0 || P.GetMax()>500)) return false; }
 }
 const TSharedPtr<FJsonObject>* Analysis=nullptr;
 if(Candidate->TryGetObjectField(TEXT("analysis"),Analysis))
  if(auto V=(*Analysis)->TryGetField(TEXT("requiredForReturn")); V.IsValid()) { bool B; if(V->Type!=EJson::Boolean || !V->TryGetBool(B)) return false; }
 if(auto V=Candidate->TryGetField(TEXT("returnEvent")); V.IsValid())
 {
  if(V->Type!=EJson::Object) return false;
  const auto O=V->AsObject();
  if(auto E=O->TryGetField(TEXT("enabled")); E.IsValid() && E->Type!=EJson::Boolean) return false;
  if(auto E=O->TryGetField(TEXT("hintDelaySeconds")); E.IsValid()) { double N; if(E->Type!=EJson::Number || !E->TryGetNumber(N) || !FMath::IsFinite(N) || N<0 || N>60) return false; }
  FVector Min(530,210,-40),Max(1000,790,220),P;
  if(auto F=O->TryGetField(TEXT("triggerMin")); F.IsValid() && !ReadVector(F,Min)) return false;
  if(auto F=O->TryGetField(TEXT("triggerMax")); F.IsValid() && !ReadVector(F,Max)) return false;
  if(Min.X>=Max.X || Min.Y>=Max.Y || Min.Z>=Max.Z) return false;
  if(auto F=O->TryGetField(TEXT("shadowPosition")); F.IsValid() && !ReadVector(F,P)) return false;
 }
 if(auto V=Candidate->TryGetField(TEXT("protectionView")); V.IsValid())
 {
  if(V->Type!=EJson::Object) return false;
  const auto O=V->AsObject(); FVector P;
  if(auto B=O->TryGetField(TEXT("enabled")); B.IsValid() && B->Type!=EJson::Boolean) return false;
  if(auto F=O->TryGetField(TEXT("position")); F.IsValid() && !ReadVector(F,P)) return false;
 }
 Data=Candidate; return true; // Reject malformed reloads without discarding the last valid setup.
}
TSharedPtr<FJsonValue> UKMStoryStageSettings::Value(const FString& Path) const
{
 if(!Data.IsValid()) return nullptr;
 TArray<FString> Parts; Path.ParseIntoArray(Parts,TEXT("."));
 TSharedPtr<FJsonObject> O=Data;
 for(int I=0;I<Parts.Num();++I)
 {
  auto V=O->TryGetField(Parts[I]); if(!V.IsValid()) return nullptr;
  if(I==Parts.Num()-1) return V;
  if(V->Type!=EJson::Object) return nullptr;
  O=V->AsObject();
 }
 return nullptr;
}
bool UKMStoryStageSettings::Bool(const FString& Path,bool Fallback) const
{ auto V=Value(Path); bool B; return V.IsValid() && V->TryGetBool(B) ? B:Fallback; }
float UKMStoryStageSettings::Number(const FString& Path,float Fallback) const
{ auto V=Value(Path); double N; return V.IsValid() && V->TryGetNumber(N) && FMath::IsFinite(N) ? float(N):Fallback; }
FString UKMStoryStageSettings::Text(const FString& Key,const FString& Fallback) const
{
 if(const FString* Found=CsvText.Find(Key)) return *Found;
 auto T=Value(TEXT("text")); FString R;
 return T.IsValid() && T->Type==EJson::Object && T->AsObject()->TryGetStringField(Key,R) ? R:OverrideLine(Fallback);
}
FString UKMStoryStageSettings::OverrideLine(const FString& Source) const
{
 if(const FString* Found=CsvLines.Find(Source)) return *Found;
 auto T=Value(TEXT("lines")); FString R;
 if(T.IsValid() && T->Type==EJson::Object && T->AsObject()->TryGetStringField(Source,R)) return R;
 // Combined subtitles/notes can contain independently authored paragraphs.
 // Exact lookup only: never replace words inside an unrelated sentence or recurse into edited text.
 R=Source; int32 Start=0;
 if(Source.Contains(TEXT("\n")))
 {
  R.Empty();
  while(Start<Source.Len())
  {
   int32 End=Source.Find(TEXT("\n"),ESearchCase::CaseSensitive,ESearchDir::FromStart,Start);
   if(End==INDEX_NONE) End=Source.Len();
   const FString Part=Source.Mid(Start,End-Start);
   const FString* Found=CsvLines.Find(Part); R+=Found ? *Found:Part;
   if(End<Source.Len()) R+=TEXT("\n"); Start=End+1;
  }
 }
 return R;
}
FVector UKMStoryStageSettings::Vector(const FString& Path,FVector Fallback) const
{ FVector R; return ReadVector(Value(Path),R) ? R:Fallback; }
TArray<FString> UKMStoryStageSettings::Circuits() const
{
 auto V=Value(TEXT("relay.circuits")); TArray<FString> Result;
 if(V.IsValid() && V->Type==EJson::Array) for(const auto& Item:V->AsArray()) Result.Add(Item->AsString());
 return Result.Num() ? Result:TArray<FString>{TEXT("lights"),TEXT("gate"),TEXT("off")};
}
TArray<FKMStageBox> UKMStoryStageSettings::Boxes(const FString& Path) const
{
 TArray<FKMStageBox> Result; auto V=Value(Path);
 if(!V.IsValid() || V->Type!=EJson::Array) return Result;
 for(int I=0;I<V->AsArray().Num();++I)
 {
  const auto O=V->AsArray()[I]->AsObject(); FKMStageBox B;
  B.Name=FName(*FString::Printf(TEXT("StageGeometry%d"),I));
  ReadVector(O->TryGetField(TEXT("position")),B.Position); ReadVector(O->TryGetField(TEXT("size")),B.Size);
  bool Solid; if(O->TryGetBoolField(TEXT("solid"),Solid)) B.bSolid=Solid;
  FVector Color; if(ReadVector(O->TryGetField(TEXT("color")),Color)) B.Color=FLinearColor(Color.X,Color.Y,Color.Z);
  Result.Add(B);
 }
 return Result;
}
