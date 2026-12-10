#include "KMStoryActors.h"
#include "Components/StaticMeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"

namespace
{
void Surface(UStaticMeshComponent* Mesh,FVector Position,FVector Size,FLinearColor Tint,FRotator Rotation=FRotator::ZeroRotator)
{
    Mesh->SetRelativeLocation(Position); Mesh->SetRelativeScale3D(Size/100.f); Mesh->SetRelativeRotation(Rotation);
    Mesh->SetVisibility(true);
    auto* Material=Cast<UMaterialInstanceDynamic>(Mesh->GetMaterial(0));
    if(!Material) Material=Mesh->CreateDynamicMaterialInstance(0);
    if(Material) Material->SetVectorParameterValue(TEXT("Tint"),Tint);
}
}
void AKMStoryPropActor::SetBreachProfile(int Index)
{
    if(Kind!=EKMStoryProp::Breach || Index<0 || Index>4) return;
    BreachIndex=Index;
    for(UStaticMeshComponent* Detail:SurfaceDetails) Detail->SetVisibility(false);
    const bool Screen=Index==0 || Index==3;
    const FLinearColor Dark(.025,.027,.021),Wire(.23,.27,.25),Trim(.61,.59,.50);
    if(Screen)
    {
        const float W=Index==0 ? 8.f:10.f,H=Index==0 ? 10.f:12.f;
        Surface(Backing,{0,.8,0},{W,.3,H},FLinearColor(.50,.53,.45));
        Surface(Visual,{0,-.3,0},Index==0 ? FVector(1,1,.7):FVector(1.4,.8,1.2),Dark);
        Surface(Patch,{0,-1,0},Index==0 ? FVector(6,.3,3.2):FVector(7,.3,4.5),FLinearColor(.52,.4,.19),{12,0,0});
        for(int I=0; I<6; ++I)
        {
            Surface(SurfaceDetails[I],{-W*.5f+.7f+I*(W-1.4f)/5.f,-.15f,0},{.055f,.08f,H},Wire);
            Surface(SurfaceDetails[I+6],{0,-.15f,-H*.5f+.7f+I*(H-1.4f)/5.f},{W,.08f,.055f},Wire);
            // The curled ends lean outside (+Y), rather than supplying the answer in dialogue.
            Surface(Frays[I],{(I%2 ? 1.f:-1.f)*(.6f+(I/2)*.35f),.35f+(I/2)*.15f,-.8f+(I/2)*.8f},
                {1.6f,.18f,.13f},Dark,{I%2 ? 25.f:-25.f,I%2 ? 18.f:-18.f,0});
        }
    }
    else
    {
        const float Gap=Index==1 ? 9.f:Index==2 ? 11.f:12.f;
        const float H=Gap+8.f;
        Surface(Backing,{0,.5,0},{6.5,.4,H},Trim);
        Surface(Visual,{0,-.3,0},{.55,.6,Gap},Dark);
        Surface(Patch,{0,-1,0},{3.6,.3,Gap+3},FLinearColor(.52,.4,.19),{0,0,3});
        for(int Side=0; Side<2; ++Side)
            Surface(SurfaceDetails[Side],{Side ? 2.15f:-2.15f,-.08f,0},{1.4,.25,H},Trim*.82f);
        Surface(SurfaceDetails[2],{1.1,-.12,.3},{.35,.3,Gap*.8f},FLinearColor(.12,.13,.11),{0,0,-4});
        for(int I=0; I<6; ++I)
        {
            Surface(Frays[I],{I%2 ? .45f:-.45f,-.4f,(I/2-1)*Gap*.32f},{.95,.13,.18},Dark,{0,0,I%2 ? 18.f:-18.f});
            Surface(SurfaceDetails[I+3],{I%2 ? 2.2f:-2.2f,-.23f,(I/2-1)*Gap*.42f},{.45,.08,1.3},Trim*1.08f,{0,0,I%2 ? 8.f:-8.f});
        }
    }
    ShowUnsealed();
}
void AKMStoryPropActor::ShowUnsealed()
{
    Patch->SetVisibility(false); Visual->SetVisibility(true);
    for(UStaticMeshComponent* Fray:Frays) Fray->SetVisibility(true);
}
