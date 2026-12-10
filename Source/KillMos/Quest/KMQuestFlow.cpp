#include "KMQuestFlow.h"
#include "KMStoryMode.h"
#include "Engine/World.h"

UKMQuestFlowComponent::UKMQuestFlowComponent() { PrimaryComponentTick.bCanEverTick=false; }
const FKMQuestRow* UKMQuestFlowComponent::Row(FName Id) const
{ return Definition && Definition->QuestTable ? Definition->QuestTable->FindRow<FKMQuestRow>(Id,TEXT("QuestFlow"),false):nullptr; }
TArray<FName> UKMQuestFlowComponent::OrderedIds() const
{ TArray<FName> R; if(Definition && Definition->QuestTable) R=Definition->QuestTable->GetRowNames(); R.Sort(FNameLexicalLess()); return R; }
int32 UKMQuestFlowComponent::Day() const
{ return LocalDay; }
bool UKMQuestFlowComponent::ValidateDefinition(FString& Error) const
{
 auto Fail=[&](const FString& Why) { Error=Why; return false; };
 if(!Definition || Definition->FlowId.IsNone() || Definition->Revision<1 || !Definition->QuestTable || Definition->QuestTable->GetRowStruct()!=FKMQuestRow::StaticStruct()) return Fail(TEXT("Flow ID/revision/quest row type missing"));
 const auto Ids=OrderedIds(); if(Ids.IsEmpty() || Ids.Num()>512) return Fail(TEXT("Quest count must be 1..512"));
 TMap<FName,int32> Colors;
 TFunction<bool(FName)> Visit=[&](FName Id)
 {
  if(Colors.FindRef(Id)==1) return false;
  if(Colors.FindRef(Id)==2) return true;
  Colors.Add(Id,1); const auto* R=Row(Id); if(!R) return false;
  for(FName P:R->Prerequisites) if(P.IsNone() || P==Id || !Visit(P)) return false;
  Colors.Add(Id,2); return true;
 };
 for(FName Id:Ids)
 {
  const auto* R=Row(Id);
  if(!R || R->Day<0 || R->Day>365 || (R->bAutoComplete && R->CompleteConditions.IsEmpty() && !R->CompleteConditionBP)) return Fail(Id.ToString()+TEXT(": automatic completion needs a condition"));
  if(!Visit(Id)) return Fail(Id.ToString()+TEXT(": missing prerequisite or cycle"));
  // The removed built-in apartment published world.* facts; nothing provides them now.
  auto Known=[](FName Fact) { return !Fact.ToString().StartsWith(TEXT("world.")); };
  for(const auto* List:{&R->StartConditions,&R->CompleteConditions}) for(const auto& C:*List) if(C.Fact.IsNone() || !Known(C.Fact)) return Fail(Id.ToString()+TEXT(": empty/unknown world fact"));
  if(!Known(R->SkipWhenFact) || !Known(R->BypassWhenFact)) return Fail(Id.ToString()+TEXT(": unknown skip/bypass world fact"));
 }
 Error.Empty(); return true;
}
bool UKMQuestFlowComponent::Configure(UKMQuestDefinition* NewDefinition)
{
 auto* Previous=Definition.Get(); Definition=NewDefinition; FString Error;
 if(!ValidateDefinition(Error)) { Definition=Previous; return false; }
 Completed.Empty(); Started.Empty(); Facts.Empty(); HintStartTimes.Empty(); bPending=true;
 return true;
}
int32 UKMQuestFlowComponent::GetFact(FName Fact) const
{ return Facts.FindRef(Fact); }
bool UKMQuestFlowComponent::SetFact(FName Fact,int32 Value)
{
 if(Fact.IsNone() || Fact.ToString().StartsWith(TEXT("world."))) return false;
 if(Facts.FindRef(Fact)==Value && Facts.Contains(Fact)) return true;
 Facts.Add(Fact,Value); Refresh(); return true;
}
bool UKMQuestFlowComponent::AddFact(FName Fact,int32 Amount)
{ return SetFact(Fact,int32(FMath::Clamp(int64(GetFact(Fact))+Amount,int64(MIN_int32),int64(MAX_int32)))); }
bool UKMQuestFlowComponent::Requirements(const TArray<FKMQuestRequirement>& List,bool Any) const
{
 if(List.IsEmpty()) return true;
 for(const auto& C:List)
 {
  const int32 V=GetFact(C.Fact); bool Pass=false;
  switch(C.Compare) { case EKMQuestCompare::Equal:Pass=V==C.Value; break; case EKMQuestCompare::NotEqual:Pass=V!=C.Value; break; case EKMQuestCompare::AtLeast:Pass=V>=C.Value; break; case EKMQuestCompare::AtMost:Pass=V<=C.Value; break; }
  if(Any && Pass) return true; if(!Any && !Pass) return false;
 }
 return !Any;
}
bool UKMQuestFlowComponent::Skipped(const FKMQuestRow& R) const
{ return !R.SkipWhenFact.IsNone() && GetFact(R.SkipWhenFact)!=0; }
bool UKMQuestFlowComponent::IsQuestActive(FName Id) const
{
 const auto* R=Row(Id);
 if(!R || Completed.Contains(Id) || Skipped(*R) || (R->Day!=0 && R->Day!=Day())) return false;
 return PrerequisitesPass(*R) && Requirements(R->StartConditions) && (!R->StartConditionBP || R->StartConditionBP->GetDefaultObject<UKMQuestCondition>()->Evaluate(this));
}
bool UKMQuestFlowComponent::Satisfied(FName Id,int32 Depth) const
{
 if(Completed.Contains(Id)) return true;
 const auto* R=Row(Id); if(!R || Depth>512) return false;
 return (Skipped(*R) || (!R->BypassWhenFact.IsNone() && GetFact(R->BypassWhenFact)!=0)) && PrerequisitesPass(*R,Depth+1);
}
bool UKMQuestFlowComponent::PrerequisitesPass(const FKMQuestRow& R,int32 Depth) const
{
 if(Depth>512) return false;
 bool Prerequisites=R.Prerequisites.IsEmpty() || !R.bAnyPrerequisite;
 for(FName P:R.Prerequisites)
 {
  const bool Pass=Satisfied(P,Depth+1);
  if(R.bAnyPrerequisite && Pass) { Prerequisites=true; break; }
  if(!R.bAnyPrerequisite && !Pass) return false;
 }
 return Prerequisites;
}
bool UKMQuestFlowComponent::Completion(const FKMQuestRow& R) const
{ return Requirements(R.CompleteConditions,R.bAnyCompleteCondition) && (!R.CompleteConditionBP || R.CompleteConditionBP->GetDefaultObject<UKMQuestCondition>()->Evaluate(this)); }
void UKMQuestFlowComponent::Refresh(bool Events)
{
 if(!Definition) return;
 if(bRefreshing) { bPending=true; return; }
 TGuardValue<bool> Guard(bRefreshing,true);
 int32 Pass=0; bool Changed=true;
 while((Changed || bPending) && ++Pass<=1024)
 {
  Changed=false; bPending=false;
  for(FName Id:OrderedIds())
  {
   if(!IsQuestActive(Id)) { HintStartTimes.Remove(Id); continue; }
   if(const auto* HintRow=Row(Id); HintRow && !HintRow->ObjectiveHintKey.IsNone() && GetWorld() && !HintStartTimes.Contains(Id))
    HintStartTimes.Add(Id,GetWorld()->GetTimeSeconds());
   if(!Started.Contains(Id)) { Started.Add(Id); if(Events) OnQuestStarted.Broadcast(Id); }
   const auto* R=Row(Id);
   if(R && IsQuestActive(Id) && R->bAutoComplete && Completion(*R))
   { Completed.Add(Id); Changed=true; if(Events) OnQuestCompleted.Broadcast(Id); }
  }
 }
}
bool UKMQuestFlowComponent::CompleteQuest(FName Id)
{
 Refresh(); const auto* R=Row(Id); if(!R || !IsQuestActive(Id) || !Completion(*R)) return false;
 Completed.Add(Id); OnQuestCompleted.Broadcast(Id); Refresh(); return true;
}
bool UKMQuestFlowComponent::HasGate(FName Gate) const
{ for(FName Id:OrderedIds()) if(Row(Id)->Gate==Gate && !Gate.IsNone()) return true; return false; }
bool UKMQuestFlowComponent::IsGateActive(FName Gate) const
{ for(FName Id:OrderedIds()) if(Row(Id)->Gate==Gate && !Gate.IsNone() && IsQuestActive(Id)) return true; return false; }
bool UKMQuestFlowComponent::IsDayComplete(int32 InDay) const
{
 bool Any=false;
 for(FName Id:OrderedIds())
 { const auto* R=Row(Id); if(R->Day!=InDay) continue; Any=true; if(R->bRequired && !Satisfied(Id)) return false; }
 return Any;
}
FString UKMQuestFlowComponent::Objective() const
{
 FName Best; int32 Priority=MIN_int32;
 for(FName Id:OrderedIds())
 {
  const auto* R=Row(Id);
  if(IsQuestActive(Id) && R->bRequired && (!R->ObjectiveKey.IsNone() || !R->ObjectiveFallback.IsEmpty()) && R->ObjectivePriority>Priority) { Best=Id; Priority=R->ObjectivePriority; }
 }
 const auto* R=Row(Best); if(!R) return FString();
 const auto* M=Cast<AKMStoryMode>(GetOwner());
 if(!M) return R->ObjectiveFallback;
 const FString ObjectiveText=M->GetStoryText(R->ObjectiveKey,R->ObjectiveFallback);
 if(const double* StartedAt=HintStartTimes.Find(Best); StartedAt && GetWorld() &&
     GetWorld()->GetTimeSeconds()-*StartedAt>=R->ObjectiveHintDelay)
  return M->GetStoryText(R->ObjectiveHintKey,ObjectiveText);
 return ObjectiveText;
}
FKMQuestSnapshot UKMQuestFlowComponent::CaptureSnapshot() const
{
 FKMQuestSnapshot S; if(!Definition) return S;
 S.FlowId=Definition->FlowId; S.Revision=Definition->Revision; S.Day=Day(); S.Completed=Completed.Array(); S.Completed.Sort(FNameLexicalLess()); S.Facts=Facts; return S;
}
void UKMQuestFlowComponent::AppendJournalEntries(TArray<FName>& Entries) const
{
 for(FName Id:Completed)
  if(const auto* R=Row(Id); R && !R->JournalEntryKey.IsNone()) Entries.AddUnique(R->JournalEntryKey);
}
bool UKMQuestFlowComponent::RestoreSnapshot(const FKMQuestSnapshot& S)
{
 if(!Definition || S.FlowId!=Definition->FlowId || S.Revision!=Definition->Revision || S.Day<1 || S.Day>365 || S.Completed.Num()>512 || S.Facts.Num()>4096) return false;
 for(FName Id:S.Completed) if(!Row(Id)) return false;
 for(const auto& F:S.Facts) if(F.Key.IsNone() || F.Key.ToString().StartsWith(TEXT("world."))) return false;
 Completed.Empty(); for(FName Id:S.Completed) Completed.Add(Id); Started=Completed; Facts=S.Facts; HintStartTimes.Empty(); LocalDay=S.Day;
 Refresh(false); OnRestored.Broadcast(); return true;
}
void UKMQuestFlowComponent::RebuildFromWorld()
{ Completed.Empty(); Started.Empty(); Facts.Empty(); HintStartTimes.Empty(); Refresh(false); OnRestored.Broadcast(); }
FString UKMQuestFlowComponent::DebugSummary() const
{
 FString Result;
 for(FName Id:OrderedIds()) Result+=Id.ToString()+TEXT(": ")+(Completed.Contains(Id) ? TEXT("complete"):Skipped(*Row(Id)) ? TEXT("skipped"):IsQuestActive(Id) ? TEXT("active"):TEXT("locked"))+TEXT("\n");
 return Result;
}
