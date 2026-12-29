#include "BurstObject.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace
{
using namespace BurstObject;

FInput CubeCase(int32 Style,int32 Tier,int32 Seed)
{
    FInput In;
    In.Spec.Width=132; In.Spec.Height=132;
    In.Spec.Direction=FVector(.94,.38,.07).GetSafeNormal();
    In.Spec.Hit=FVector(-44.,(Seed%11)*5.-28.,(Seed%13)*4.-24.);
    In.Spec.Tier=Tier;
    In.Spec.Seed=Seed;
    In.Pattern=EBurstPattern(Style);
    In.MainLimit=Tier==0?10:Tier==1?24:45;
    In.NumChips=Tier==0?9:29;
    AppendBox(In.Parts.AddDefaulted_GetRef(),FVector(88,136,112),FTransform::Identity,In.Slot(nullptr,false),FVector::ZeroVector);
    return In;
}

double Area(const FFace& Tri)
{
    return FVector(Tri.V[1].P-Tri.V[0].P).Cross(FVector(Tri.V[2].P-Tri.V[0].P)).Size()*.5;
}

bool ValidBuffer(const FProcMeshSection& M)
{
    if(M.ProcIndexBuffer.Num()%3 || M.bEnableCollision) return false;
    for(const auto Index:M.ProcIndexBuffer)
        if(!M.ProcVertexBuffer.IsValidIndex(Index)) return false;
    for(const FProcMeshVertex& V:M.ProcVertexBuffer)
        if(V.Position.ContainsNaN() || V.Normal.ContainsNaN() ||
           V.UV0.ContainsNaN() || V.UV1.ContainsNaN() || V.UV2.ContainsNaN() || V.UV3.ContainsNaN()) return false;
    return true;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBurstAnyCuts,"BurstLite.Object.ClosedMeshAndBudget",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBurstAnyCuts::RunTest(const FString& Parameters)
{
    const double Original=2.*(88.*136+136.*112+88.*112);
    for(int32 Style=0;Style<5;++Style)
    for(int32 Q=0;Q<3;++Q)
    for(int32 Seed=0;Seed<10;++Seed)
    {
        auto In=CubeCase(Style,Q,2173+Seed*171);
        FOutput Out;
        BurstObject::Fracture(In,Out);
        double Surface=0.,Cuts=0.;
        for(const auto& Part:In.Parts)
        {
            if(Part.Faces.IsEmpty()) return false;
            for(const auto& F:Part.Faces)
            {
                if(F.Slot<0) Cuts+=Area(F);else Surface+=Area(F);
            }
        }
        if(FMath::Abs(Surface-Original)>1. || Cuts<.01*Original || !ValidBuffer(Out.GPU.Main) ||
            !ValidBuffer(Out.GPU.Accent) || Out.GPU.Pieces!=In.MainLimit || Out.GPU.Chips!=In.NumChips ||
            (Q==0)!=(Out.GPU.Accents==0) || Out.Motion.Num()!=Out.GPU.Pieces)
        {
            AddError(FString::Printf(TEXT("Style %d quality %d seed %d surface %.3f cuts %.3f count %d/%d"),
                Style,Q,Seed,Surface,Cuts,Out.GPU.Pieces,In.MainLimit));
            return false;
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBurstAnyMotion,"BurstLite.Object.DeterministicPatterns",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBurstAnyMotion::RunTest(const FString& Parameters)
{
    TArray<FVector> Vectors;
    for(int32 Style=0;Style<5;++Style)
    {
        auto A=CubeCase(Style,1,1349),B=A;
        FOutput X,Y;
        BurstObject::Fracture(A,X);
        BurstObject::Fracture(B,Y);
        if(X.Motion.Num()!=24 || X.Motion.Num()!=Y.Motion.Num()) return false;
        for(int32 I=0;I<X.Motion.Num();++I)
        {
            const auto& M=X.Motion[I];
            const auto& N=Y.Motion[I];
            if(!M.Pivot.Equals(N.Pivot,.0001) || !M.Velocity.Equals(N.Velocity,.0001)
                || M.Delay!=N.Delay || M.Spin!=N.Spin || M.Velocity.Size()>1450.01) return false;
        }
        for(const FVector D:Vectors)
            if(X.Motion[0].Velocity.Equals(D,.1)) return false;
        Vectors.Add(X.Motion[0].Velocity);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBurstAnyThin,"BurstLite.Object.OpenAndSeparateSurfaces",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBurstAnyThin::RunTest(const FString& Parameters)
{
    auto In=CubeCase(1,1,41);
    auto& Part=In.Parts[0];
    Part.Faces.SetNum(2);
    FOutput Result;
    BurstObject::Fracture(In,Result);
    FBox3f B(ForceInit);
    for(const auto& P:In.Parts) B+=P.Box;
    TestTrue(TEXT("flat face has a finite cut rim"),B.GetSize().Z>.1);
    TestTrue(TEXT("flat pane splits"),Result.GPU.Pieces>15);

    In=CubeCase(0,1,55);
    In.Parts[0].Faces.Reset();
    for(double Y:{-64.,64.})
        AppendBox(In.Parts[0],FVector(58,34,140),FTransform(FVector(0,Y,0)),0,FVector::ZeroVector);
    FRandomStream Random(801);
    Divide(In,Random);
    for(const auto& Piece:In.Parts)
        for(const auto& F:Piece.Faces)
        {
            const float Lo=FMath::Min3(F.V[0].P.Y,F.V[1].P.Y,F.V[2].P.Y);
            const float Hi=FMath::Max3(F.V[0].P.Y,F.V[1].P.Y,F.V[2].P.Y);
            if(Lo<0 && Hi>0){AddError(TEXT("an interior cap bridges two islands"));return false;}
        }
    return true;
}
#endif
