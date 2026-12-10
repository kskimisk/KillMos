#pragma once
#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "KMStoryStageSettings.generated.h"
class FJsonObject;
class FJsonValue;
struct FKMStageBox
{
 FName Name;
 FVector Position=FVector::ZeroVector,Size=FVector(100);
 FLinearColor Color=FLinearColor(.35,.40,.36);
 bool bSolid=true;
};
UCLASS()
class KILLMOS_API UKMStoryStageSettings : public UObject
{
 GENERATED_BODY()
public:
 bool Reload();
 bool ApplyJson(const FString& Source);
 bool ApplyTextCsv(const FString& Source);
 bool ApplyConfiguration(const FString& Json,const FString& Csv);
 FString TextCsvPath() const;
 const FString& TextCsvError() const { return CsvError; }
 bool Bool(const FString& Path,bool Fallback) const;
 float Number(const FString& Path,float Fallback) const;
 FString Text(const FString& Key,const FString& Fallback) const;
 FString OverrideLine(const FString& Source) const;
 FString Format(const FString& Key,const FString& Fallback,const TArray<FString>& Arguments) const;
 FVector Vector(const FString& Path,FVector Fallback) const;
 TArray<FString> Circuits() const;
 TArray<FKMStageBox> Boxes(const FString& Path=TEXT("relay.geometry")) const;
 FString FilePath() const;
private:
 TSharedPtr<FJsonObject> Data;
 TMap<FString,FString> CsvText,CsvLines,CsvFormats;
 FString CsvError;
 TSharedPtr<FJsonValue> Value(const FString& Path) const;
};
