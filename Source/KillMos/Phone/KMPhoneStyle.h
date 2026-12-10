#pragma once
#include "CoreMinimal.h"
#include "KMStoryUIStyle.h"
#include "Styling/SlateTypes.h"
#include "Brushes/SlateRoundedBoxBrush.h"
#include "Rendering/DrawElements.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SLeafWidget.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScaleBox.h"

namespace KMPhoneStyle
{
inline TSharedRef<SWidget> Dock(TSharedRef<SWidget> Phone)
{
 return SNew(SHorizontalBox).Visibility(EVisibility::SelfHitTestInvisible)
  +SHorizontalBox::Slot().FillWidth(.68f)[SNullWidget::NullWidget]
  +SHorizontalBox::Slot().FillWidth(.32f).Padding(0,12,14,12)
   [SNew(SScaleBox).Stretch(EStretch::ScaleToFit).HAlign(HAlign_Right).VAlign(VAlign_Bottom)[Phone]];
}
using KMStoryUI::Font;
inline FLinearColor Screen() { return KMStoryUI::Surface; }
inline FLinearColor Ink() { return KMStoryUI::Ink; }
inline FLinearColor Muted() { return KMStoryUI::Muted; }
inline FLinearColor Accent() { return KMStoryUI::Accent; }
inline FLinearColor Panel() { return FLinearColor(.049f,.037f,.030f,1); }
inline FLinearColor Selected() { return FLinearColor(.110f,.067f,.049f,1); }

inline const FSlateBrush* Card()
{
 static const FSlateRoundedBoxBrush Brush(FLinearColor::White,14.f);
 return &Brush;
}

inline const FButtonStyle& ButtonStyle(bool bSelected = false)
{
 static const FButtonStyle Standard = FButtonStyle()
  .SetNormal(FSlateRoundedBoxBrush(Panel(),12.f))
  .SetHovered(FSlateRoundedBoxBrush(Selected(),12.f))
  .SetPressed(FSlateRoundedBoxBrush(Screen(),12.f))
  .SetNormalPadding(FMargin(0)).SetPressedPadding(FMargin(0));
 static const FButtonStyle Active = FButtonStyle(Standard)
  .SetNormal(FSlateRoundedBoxBrush(Selected(),12.f));
 return bSelected ? Active : Standard;
}

inline TSharedRef<SWidget> Handset(TSharedPtr<SBorder>& Frame,TSharedRef<SWidget> Content)
{
 static const FSlateRoundedBoxBrush Rim(KMStoryUI::Rule,36.f);
 static const FSlateRoundedBoxBrush Bezel(FLinearColor(.009f,.007f,.006f),34.f);
 static const FSlateRoundedBoxBrush Display(Screen(),26.f);
 static const FSlateRoundedBoxBrush Speaker(FLinearColor(.007f,.005f,.004f),4.f);
 static const FSlateRoundedBoxBrush Gesture(KMStoryUI::Muted.CopyWithNewOpacity(.65f),3.f);
 const auto Layout=SNew(SVerticalBox)
  +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,0,0,16)
   [SNew(SBox).WidthOverride(56).HeightOverride(7)[SNew(SBorder).BorderImage(&Speaker)]]
  +SVerticalBox::Slot().FillHeight(1)[Content]
  +SVerticalBox::Slot().AutoHeight().HAlign(HAlign_Center).Padding(0,9,0,0)
   [SNew(SBox).WidthOverride(122).HeightOverride(4)[SNew(SBorder).BorderImage(&Gesture)]];
 const auto Glass=SNew(SBorder).BorderImage(&Display).Padding(FMargin(20,10,20,10))[Layout];
 SAssignNew(Frame,SBorder).BorderImage(&Rim).Padding(2)
  [SNew(SBorder).BorderImage(&Bezel).Padding(8)[Glass]];
 return Dock(SNew(SBox).WidthOverride(460).HeightOverride(790)[Frame.ToSharedRef()]);
}

enum class EApp { Messages, Gallery, Rules };

class SAppIcon : public SLeafWidget
{
public:
 SLATE_BEGIN_ARGS(SAppIcon) {} SLATE_ARGUMENT(EApp,App) SLATE_END_ARGS()

 void Construct(const FArguments& Args) { App=Args._App; }
 virtual FVector2D ComputeDesiredSize(float) const override { return FVector2D(28,28); }
 virtual int32 OnPaint(const FPaintArgs&,const FGeometry& Geometry,const FSlateRect&,
  FSlateWindowElementList& Elements,int32 Layer,const FWidgetStyle& Style,bool bParentEnabled) const override
 {
  const auto Draw=[&](TArray<FVector2f> Points)
  {
   FSlateDrawElement::MakeLines(Elements,Layer,Geometry.ToPaintGeometry(),MoveTemp(Points),
    ShouldBeEnabled(bParentEnabled)?ESlateDrawEffect::None:ESlateDrawEffect::DisabledEffect,
    Accent()*Style.GetColorAndOpacityTint(),true,1.6f);
  };
  switch(App)
  {
   case EApp::Messages:
    Draw({{4,5},{24,5},{24,20},{12,20},{7,24},{7,20},{4,20},{4,5}});
    Draw({{8,10},{20,10}});
    Draw({{8,15},{17,15}});
    break;
   case EApp::Gallery:
    Draw({{4,5},{24,5},{24,23},{4,23},{4,5}});
    Draw({{5,20},{11,13},{15,17},{19,13},{23,18}});
    Draw({{18,9},{20,9}});
    break;
   case EApp::Rules:
    Draw({{6,4},{17,4},{22,9},{22,24},{6,24},{6,4}});
    Draw({{17,4},{17,9},{22,9}});
    Draw({{10,13},{18,13}});
    Draw({{10,18},{18,18}});
    break;
  }
  return Layer;
 }
private:
 EApp App=EApp::Messages;
};
}
