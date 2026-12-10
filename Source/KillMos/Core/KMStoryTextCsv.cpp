#include "KMStoryStageSettings.h"
#include "Misc/Paths.h"

namespace
{
// RFC4180-style quoting, including embedded newlines and doubled quotes. Unlike
// a permissive table importer, reject truncated quotes before replacing live text.
bool ParseCsv(FString Source,TArray<TArray<FString>>& Rows)
{
 Source.RemoveFromStart(FString::Chr(0xfeff));
 if(Source.Len()>4*1024*1024) return false;
 TArray<FString> Row; FString Cell; bool Quoted=false,Closed=false,AtStart=true;
 auto EndCell=[&]() { Row.Add(MoveTemp(Cell)); Cell.Empty(); AtStart=true; Closed=false; };
 auto EndRow=[&]() { EndCell(); Rows.Add(MoveTemp(Row)); Row.Empty(); };
 for(int32 I=0;I<Source.Len();++I)
 {
  const TCHAR C=Source[I];
  if(Quoted)
  {
   if(C==TEXT('"'))
   {
    if(I+1<Source.Len() && Source[I+1]==TEXT('"')) { Cell+=C; ++I; }
    else { Quoted=false; Closed=true; }
   }
   else Cell+=C;
  }
  else if(C==TEXT(',')) EndCell();
  else if(C==TEXT('\r') || C==TEXT('\n'))
  { if(C==TEXT('\r') && I+1<Source.Len() && Source[I+1]==TEXT('\n')) ++I; EndRow(); }
  else if(Closed) return false;
  else if(C==TEXT('"')) { if(!AtStart) return false; Quoted=true; AtStart=false; }
  else { Cell+=C; AtStart=false; }
  if(Cell.Len()>32768 || Row.Num()>5 || Rows.Num()>16000) return false;
 }
 if(Quoted) return false;
 if(!Row.IsEmpty() || !Cell.IsEmpty() || Closed) EndRow();
 return !Rows.IsEmpty();
}
bool Tokens(const FString& Text,TMap<int32,int32>& Out)
{
 for(int32 I=0;I<Text.Len();++I)
 {
  if(Text[I]!=TEXT('{') && Text[I]!=TEXT('}')) continue;
  if(I+1<Text.Len() && Text[I+1]==Text[I]) { ++I; continue; }
  if(Text[I]!=TEXT('{')) return false;
  int32 End=Text.Find(TEXT("}"),ESearchCase::CaseSensitive,ESearchDir::FromStart,I+1);
  if(End==INDEX_NONE) return false;
  FString Index=Text.Mid(I+1,End-I-1);
  if(Index.Len()!=1 || Index[0]<TEXT('0') || Index[0]>TEXT('9')) return false;
  ++Out.FindOrAdd(Index[0]-TEXT('0')); I=End;
 }
 return true;
}
}

FString UKMStoryStageSettings::TextCsvPath() const
{ return FPaths::ProjectConfigDir()/TEXT("StoryText.csv"); }

bool UKMStoryStageSettings::ApplyTextCsv(const FString& Source)
{
 TArray<TArray<FString>> Rows;
 auto Fail=[&](const FString& Reason) { CsvError=Reason; return false; };
 if(!ParseCsv(Source,Rows)) return Fail(TEXT("StoryText.csv: invalid quoting or file size"));
 const TArray<FString> Header={TEXT("Type"),TEXT("Key"),TEXT("Source"),TEXT("Text"),TEXT("Note")};
 if(Rows[0]!=Header) return Fail(TEXT("StoryText.csv: expected Type,Key,Source,Text,Note"));
 TMap<FString,FString> Texts,Lines,Formats; TSet<FString> Keys;
 for(int32 I=1;I<Rows.Num();++I)
 {
  const auto& R=Rows[I];
  if(R.Num()==1 && R[0].IsEmpty()) continue;
  auto RowFail=[&](const TCHAR* Why) { return Fail(FString::Printf(TEXT("StoryText.csv row %d: %s"),I+1,Why)); };
  if(R.Num()!=5) return RowFail(TEXT("expected 5 columns"));
  const FString Type=R[0].TrimStartAndEnd(),Key=R[1].TrimStartAndEnd();
  if(Key.IsEmpty() || Keys.Contains(Key)) return RowFail(TEXT("empty or duplicate Key"));
  Keys.Add(Key);
  FString Original=R[2],Edited=R[3];
  Original.ReplaceInline(TEXT("\r\n"),TEXT("\n")); Edited.ReplaceInline(TEXT("\r\n"),TEXT("\n"));
  if(Type==TEXT("text")) Texts.Add(Key,Edited);
  else if(Type==TEXT("line"))
  {
   if(Original.IsEmpty() || Lines.Contains(Original)) return RowFail(TEXT("empty or duplicate line Source"));
   Lines.Add(Original,Edited);
  }
  else if(Type==TEXT("format"))
  {
   TMap<int32,int32> Before,After;
   if(!Tokens(Original,Before) || !Tokens(Edited,After) || !Before.OrderIndependentCompareEqual(After))
    return RowFail(TEXT("format placeholders must match Source, e.g. {0}, {1}"));
   Formats.Add(Key,Edited);
  }
  else return RowFail(TEXT("Type must be text, line or format"));
 }
 CsvText=MoveTemp(Texts); CsvLines=MoveTemp(Lines); CsvFormats=MoveTemp(Formats); CsvError.Empty();
 return true;
}

FString UKMStoryStageSettings::Format(const FString& Key,const FString& Fallback,const TArray<FString>& Arguments) const
{
 const FString* Found=CsvFormats.Find(Key); const FString& Template=Found ? *Found:Fallback;
 TMap<int32,int32> Slots;
 if(!Tokens(Template,Slots)) return Fallback;
 for(const auto& Slot:Slots) if(!Arguments.IsValidIndex(Slot.Key)) return Fallback;
 FString Result;
 for(int32 I=0;I<Template.Len();++I)
 {
  if((Template[I]==TEXT('{') || Template[I]==TEXT('}')) && I+1<Template.Len() && Template[I+1]==Template[I])
  { Result+=Template[I++]; continue; }
  if(Template[I]==TEXT('{')) { Result+=Arguments[Template[I+1]-TEXT('0')]; I+=2; }
  else Result+=Template[I];
 }
 return Result;
}
