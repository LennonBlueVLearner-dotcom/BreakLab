#include "LabModels.h"
#include "LabMode.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#if WITH_EDITOR
#include "AssetRegistry/AssetRegistryModule.h"
#include "MeshDescription.h"
#include "PhysicsEngine/BodySetup.h"
#include "StaticMeshCompiler.h"
#include "ProceduralMeshConversion.h"
#include "Misc/PackageName.h"
#include "UObject/SavePackage.h"
#endif

namespace LabModels
{
namespace
{
using V=FVector;
using C=FLinearColor;
const V X(1,0,0),Y(0,1,0),Z(0,0,1);
C Ink(uint32 Code)
{
    return C::FromSRGBColor(FColor((Code>>16)&255,(Code>>8)&255,Code&255));
}
const C Metal=Ink(0x254557),Iron=Ink(0x112635),Gold=Ink(0xe3a04d),Rim=Ink(0xffd68f),Copper=Ink(0x99552f);
const C WhiteJade=Ink(0x94e4ce),Jade=Ink(0x1fae9b),Shadow=Ink(0x064e52),Black=Ink(0x131720);
struct FBuilder
{
    FProcMeshSection& M;
    void Quad(const V& A,const V& B,const V& D,const V& E,C C0,C C1)
    {
        V Normal=(B-A).Cross(E-A).GetSafeNormal(1.e-9,Z);
        V Tangent=(B-A).GetSafeNormal(1.e-9,X);
        const auto Add=[&](V P,C Tint,double U,double T)
        {
            auto& Q=M.ProcVertexBuffer.AddDefaulted_GetRef();
            Q.Position=P;
            Q.Normal=Normal;
            Q.Tangent=FProcMeshTangent(Tangent,false);
            Q.UV0={U,T}; Q.Color=Tint.ToFColor(false);
            M.SectionLocalBox+=P;
        };
        const uint32 Base=M.ProcVertexBuffer.Num();
        Add(A,C0,0,0);Add(B,C0,1,0);Add(D,C1,1,1);Add(E,C1,0,1);
        M.ProcIndexBuffer.Append({Base,Base+2,Base+1, Base,Base+3,Base+2});
    }
    void Box(V O,V Size,C Tint,FQuat Rot=FQuat::Identity)
    {
        const V A=Rot.RotateVector(X*Size.X*.5),B=Rot.RotateVector(Y*Size.Y*.5),D=Rot.RotateVector(Z*Size.Z*.5);
        Quad(O-A-B+D,O+A-B+D,O+A+B+D,O-A+B+D,Tint*1.14f,Tint*1.31f);
        Quad(O-A+B-D,O+A+B-D,O+A-B-D,O-A-B-D,Tint*.66f,Tint*.54f);
        Quad(O-A+B-D,O-A-B-D,O-A-B+D,O-A+B+D,Tint*.78f,Tint*1.22f);
        Quad(O+A-B-D,O+A+B-D,O+A+B+D,O+A-B+D,Tint*.6f,Tint*.84f);
        Quad(O-A-B-D,O+A-B-D,O+A-B+D,O-A-B+D,Tint*.85f,Tint*1.11f);
        Quad(O+A+B-D,O-A+B-D,O-A+B+D,O+A+B+D,Tint*.73f,Tint*.93f);
    }
    // Revolve a closed cross section. The same mesh data is used by the demo's normal assets.
    void Ring(V O,V Axis,double Near,double Far,double Inner,double Outer,C Color,int32 Sides=24)
    {
        V U,W;
        Axis.FindBestAxisVectors(U,W);
        for(int32 I=0;I<Sides;++I)
        {
            const auto Rad=[&](int32 K){const double A=UE_TWO_PI*K/Sides;return U*FMath::Cos(A)+W*FMath::Sin(A);};
            const V A=Rad(I),B=Rad(I+1);
            const V L=O+Axis*Near,H=O+Axis*Far;
            Quad(L+A*Outer,L+B*Outer,H+B*Outer,H+A*Outer,Color*.78f,Color*1.14f);
            Quad(L+B*Inner,L+A*Inner,H+A*Inner,H+B*Inner,Color*.51f,Color*.94f);
            Quad(H+A*Inner,H+A*Outer,H+B*Outer,H+B*Inner,Color,Color*1.08f);
            Quad(L+B*Inner,L+B*Outer,L+A*Outer,L+A*Inner,Color*.73f,Color);
        }
    }
    void Chest()
    {
        const C Wood=Ink(0x974125), Lacquer=Ink(0xd45f24), Ruby=Ink(0xe23624);
        Box({0,0,51},{84,135,92},Iron);
        for(int32 I=0;I<6;++I)
        {
            const double H=13.+I*15.7;
            Box({0,0,H},{88,138,14.9},I%2?Wood:Lacquer*.81f);
        }
        for(int32 I=0;I<7;++I)
            Box({0,(I-3)*19.5,103.5},{90,18.7,7},I%2?Wood:Lacquer*.72f);
        for(double S:{-1.,1.})
        {
            for(double D:{-1.,1.})
            {
                Box({44.*S,66.*D,53},{7,10,106},Metal);
                Box({46.*S,66.*D,55},{5,2.7,91},Gold);
                for(double H:{8.,68.,100.}) Box({48.*S,66.*D,H},{3.9,5.8,5.8},Rim,FQuat(X,.7854));
            }
            Box({0,43*S,54},{95,11,108},Iron);
            Box({0,43*S,54},{97,7,110},Gold);
            Box({0,43*S,54},{98,3,110.8},Metal);
            if(S>0) for(double H:{5.,68.,103.})
            {
                Box({0,0,H},{97,147,9},Metal);
                Box({0,0,H+3.3},{98,148,1.75},Rim);
                Box({0,0,H-3.7},{98,148,1.3},Copper);
            }
            Box({0,S*71,42},{35,6,16},Iron);
            Box({0,S*75,43},{22,3,7},Gold);
            // Stamped corner marks on the front face.
            for(double H:{22.,92.}) Box({-45,S*26,H},{3.7,8,8},Gold,FQuat(X,UE_PI*.25));
        }
        const FQuat Corner(X,UE_PI*.25);
        Box({-50,0,61},{7,40,40},Iron,Corner);
        Box({-54,0,61},{3,33,33},Gold,Corner);
        Box({-56,0,61},{3,27,27},Metal,Corner);
        Box({-58,0,61},{2.7,17,17},Rim,Corner);
        Box({-60,0,61},{3.,11,11},Ruby,Corner);
        Box({-62,0,61},{2.,3,10},Iron);
        Box({-62,0,63},{2.3,5,5},Iron,Corner);
    }
    void Wheel()
    {
        const V Center(0,0,71);
        Ring(Center,X,-9.,9.,27.,68.,Jade,40);
        Ring(Center,X,-10.7,10.7,25.,29.,Gold,32);
        Ring(Center,X,-11.,11.,66.,70.,Copper,40);
        Ring(Center,X,-12.,12.,62.,66.,Rim,40);
        Ring(Center,X,-9.9,9.9,33.,35.,WhiteJade,32);
        Ring(Center,X,-9.9,9.9,55.,57.,Shadow,32);
        for(int32 I=0;I<12;++I)
        {
            const double A=UE_TWO_PI*I/12.;
            const V P=Center+V(0,FMath::Cos(A),FMath::Sin(A))*45.;
            const FQuat R(X,A+.785398);
            Box(P,{20.6,11.4,11.4},I%3==0?Gold:Shadow,R);
            Box(P,{22.,6.6,6.6},I%3==0?Rim:WhiteJade,R);
        }
    }
    void Lantern()
    {
        const C Flame=Ink(0xe83617),Bright=Ink(0xffad36),DarkRed=Ink(0x971529);
        constexpr int32 Sides=16;
        for(int32 I=0;I<Sides;++I)
        {
            const double A=(I+.5)*UE_TWO_PI/Sides;
            const FQuat Q(Z,A);
            const V N(FMath::Cos(A),FMath::Sin(A),0.);
            Box(V(0,0,69)+N*42.,{3.9,16.9,74},I%2?Flame:Ink(0xf46019),Q);
            const double B=I*UE_TWO_PI/Sides;
            Box(V(0,0,69)+V(FMath::Cos(B),FMath::Sin(B),0)*43.,{4.,2.4,78},DarkRed,FQuat(Z,B));
            if(I%2==0)
            {
                const auto R=Q*FQuat(X,UE_PI*.25);
                Box(V(0,0,68)+N*45.,{2.4,13.,13.},Rim,R);
                Box(V(0,0,68)+N*46.,{2.5,7.,7.},DarkRed,R);
            }
        }
        for(double K:{-1.,1.})
        {
            const double H=69+K*39;
            Ring(V(0,0,H),Z,-4.,4.,26.,47.,Metal,Sides);
            Ring(V(0,0,H),Z,-2.,2.,44.,49.,Gold,Sides);
            Ring(V(0,0,H+K*6),Z,-2.,2.,15.,35.,Copper,Sides);
            Ring(V(0,0,H-K*9),Z,-1.5,1.5,42.,45.5,Bright,Sides);
        }
        Ring({0,0,120},X,-1.5,1.5,11,14.,Gold,16);
        Box({0,0,20},{14,14,13},Rim,FQuat(Z,.785));
        for(int32 I=-3;I<=3;++I)
            Box({0,I*2.,9.},{2.8,1.55,17.},I%2?DarkRed:Flame,FQuat(X,I*.055));
    }
    void Beacon()
    {
        const FQuat Turn(Z,.72);
        Box({0,0,58},{74,74,94},Ink(0xdb4220),Turn);
        for(double H:{12.,104.})
        {
            Box({0,0,H},{84,84,12},Metal,Turn);
            Box({0,0,H+4.},{87,87,5},Gold,Turn);
        }
        Box({0,0,119},{36,36,17},Rim,Turn);
        Box({-52,0,58},{6,20,20},Rim,FQuat(X,.785));
    }
    void Stand()
    {
        Box({0,0,6},{94,133,12},Metal);
        Box({0,0,12},{95,134,2},Gold);
        Box({0,0,19},{73,110,12},Copper);
        for(double S:{-1.,1.})
        {
            Box({0,S*37,59},{19,17,89},Iron,FQuat(X,-S*.25));
            Box({0,S*37,60},{21,9,75},Gold,FQuat(X,-S*.25));
        }
        Box({0,0,107},{59,135,13},Gold);
        Box({0,0,116},{67,146,7},Metal);
    }
};
}
void Make(FProcMeshSection& Out,Workpiece Piece)
{
    FBuilder B{Out};
    switch(Piece)
    {
        case Workpiece::Chest:B.Chest();break;
        case Workpiece::Wheel:B.Wheel();break;
        case Workpiece::Lantern:B.Lantern();break;
        case Workpiece::Stand:B.Stand();break;
        case Workpiece::Beacon:B.Beacon();break;
    }
}
}

bool ALabMode::BakeDemoModels()
{
#if WITH_EDITOR
    UMaterialInterface* Material=LoadObject<UMaterialInterface>(nullptr,TEXT("/BurstLite/Examples/M_BL_Decor.M_BL_Decor"));
    if(!Material || !IsRunningCommandlet()) return false;
    for(int32 I=0;I<2;++I)
    {
        const FString Name=I==0?TEXT("SM_SealedChest"):TEXT("SM_JadeWheel");
        const FString Path=TEXT("/BurstLite/Examples/")+Name;
        UPackage* Package=CreatePackage(*Path);
        Package->FullyLoad();
        UStaticMesh* Mesh=FindObject<UStaticMesh>(Package,*Name);
        if(!Mesh) Mesh=NewObject<UStaticMesh>(Package,*Name,RF_Public|RF_Standalone);
        auto* Source=NewObject<UProceduralMeshComponent>(GetTransientPackage());
        FProcMeshSection Section;
        LabModels::Make(Section,I==0?LabModels::Workpiece::Chest:LabModels::Workpiece::Wheel);
        Source->SetMaterial(0,Material);
        Source->SetProcMeshSection(0,Section);
        FMeshDescription Geometry=BuildMeshDescription(Source);
        Mesh->GetStaticMaterials().Reset();
        Mesh->GetStaticMaterials().Emplace(Material,Material->GetFName(),Material->GetFName());
        Mesh->bAllowCPUAccess=true;
        UStaticMesh::FBuildMeshDescriptionsParams Params;
        Params.bCommitMeshDescription=true;
        Params.bFastBuild=false;
        Params.bBuildSimpleCollision=false;
        Params.bAllowCpuAccess=true;
        Params.bUseHashAsGuid=true;
        if(!Mesh->BuildFromMeshDescriptions({&Geometry},Params)) return false;
        if(Mesh->IsCompiling()) FStaticMeshCompilingManager::Get().FinishCompilation({&Mesh,1});
        Mesh->CreateBodySetup();
        auto* Body=Mesh->GetBodySetup();
        if(!Body) return false;
        UE_LOG(LogTemp,Display,TEXT("BREAKLAB_OLD_COLLISION %s shapes=%d"),*Name,Body->AggGeom.GetElementCount());
        Body->AggGeom.EmptyElements();
        Body->CollisionTraceFlag=CTF_UseSimpleAndComplex;
        if(I==0)
        {
            auto& Shape=Body->AggGeom.BoxElems.Emplace_GetRef(98.f,148.f,110.f);
            Shape.Center=FVector(0,0,55);
        }
        else
        {
            // Radial boxes keep the hole open for ordinary sweeps and simple traces.
            for(int32 J=0;J<16;++J)
            {
                const double Angle=J*(UE_TWO_PI/16.);
                const FQuat Rotation(FVector::ForwardVector,Angle);
                auto& Shape=Body->AggGeom.BoxElems.Emplace_GetRef(22.f,44.f,23.f);
                Shape.Center=FVector(0,0,71)+Rotation.RotateVector(FVector(0,47.5,0));
                Shape.Rotation=Rotation.Rotator();
            }
        }
        Body->InvalidatePhysicsData();
        Body->CreatePhysicsMeshes();
        UE_LOG(LogTemp,Display,TEXT("BREAKLAB_COLLISION %s shapes=%d"),*Name,Body->AggGeom.GetElementCount());
        FAssetRegistryModule::AssetCreated(Mesh);
        Mesh->MarkPackageDirty();
        FSavePackageArgs Args;
        Args.TopLevelFlags=RF_Public|RF_Standalone;
        Args.SaveFlags=SAVE_NoError;
        const FString File=FPackageName::LongPackageNameToFilename(Path,FPackageName::GetAssetPackageExtension());
        if(!UPackage::SavePackage(Package,Mesh,*File,Args)) return false;
    }
    return true;
#else
    return false;
#endif
}
