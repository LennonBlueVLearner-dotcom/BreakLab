#include "BurstBuild.h"

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"

namespace
{
using namespace BurstGeo;
bool MeshValid(const FProcMeshSection& M)
{
    if (M.ProcIndexBuffer.Num()%3!=0 || M.bEnableCollision) return false;
    for(uint32 I : M.ProcIndexBuffer)
        if (!M.ProcVertexBuffer.IsValidIndex(int32(I))) return false;
    for (const FProcMeshVertex& V : M.ProcVertexBuffer)
    {
        if (V.Position.ContainsNaN() || V.Normal.ContainsNaN() || V.UV0.ContainsNaN() ||
            V.UV1.ContainsNaN() || V.UV2.ContainsNaN() || V.UV3.ContainsNaN() ||
            !M.SectionLocalBox.IsInsideOrOn(V.Position)) return false;
    }
    return true;
}

uint32 ShapeHash(const FProcMeshSection& M)
{
    uint32 H=0;
    for(uint32 I : M.ProcIndexBuffer) H=HashCombineFast(H,I);
    for (const FProcMeshVertex& V : M.ProcVertexBuffer)
    {
        H=HashCombineFast(H,GetTypeHash(V.Position));
        H=HashCombineFast(H,GetTypeHash(V.Color));
        H=HashCombineFast(H,GetTypeHash(V.UV2));
        H=HashCombineFast(H,GetTypeHash(V.UV3));
    }
    return H;
}

double PaneArea(const FProcMeshSection& M,int32 Chips)
{
    // Project the two-sided skin to YZ. Ignore the short independent chips at the end of the buffer.
    double Sum=0;
    for(int32 I=0;I<M.ProcIndexBuffer.Num()-3*Chips;I+=3)
    {
        const auto Point=[&](int32 J){return M.ProcVertexBuffer[M.ProcIndexBuffer[I+J]].Position;};
        Sum+=FMath::Abs((Point(1)-Point(0)).Cross(Point(2)-Point(0)).X)*.5;
    }
    return Sum;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBurstCutTests, "BurstLite.Geometry.CoverageAndBudgets",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBurstCutTests::RunTest(const FString& Parameters)
{
    for(bool Glass : {true,false})
    for(int32 Tier=0;Tier<3;++Tier)
    for(int32 I=0;I<40;++I)
    {
        FSpec S;
        S.bGlass=Glass;
        S.Tier=Tier;
        S.Seed=I*4123-17;
        S.Width=I%2?185.:92.; S.Height=132;
        S.ToWorld=FTransform(FRotator(0,32,0),FVector(100,50,0),FVector(.81,1.45,.93));
        S.Hit=SurfacePoint(S,{I%3==0?-42.:38.,FMath::Sin(I*2.3)*120.,FMath::Cos(I*.62)*97.+63.});
        S.Strength=.17+(I%11)*.21;
        FBatch B; Fracture(S,B);
        if (!MeshValid(B.Main) || !MeshValid(B.Accent) || B.Pieces+B.Chips!=PieceCost(Glass,Tier) ||
            (B.Accents==0)!=(Tier==0))
        {
            AddError(FString::Printf(TEXT("Invalid geometry or count type=%d tier=%d seed=%d"),int32(Glass),Tier,S.Seed));
            return false;
        }
        if (Glass && FMath::Abs(PaneArea(B.Main,B.Chips)-S.Width*S.Height)>.001)
        {
            AddError(FString::Printf(TEXT("Pane coverage mismatch tier=%d seed=%d"),Tier,S.Seed));
            return false;
        }
    }
    AddInfo(TEXT("240 hit positions, quality levels and seeds passed bounds, finite, topology and budget checks"));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBurstSeedTests,"BurstLite.Geometry.ReplayAndLocality",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FBurstSeedTests::RunTest(const FString& Parameters)
{
    for(bool Glass : {true,false})
    {
        FSpec S; S.bGlass=Glass;
        S.Hit=SurfacePoint(S,{0,0,80});
        FBatch A,B; Fracture(S,A); Fracture(S,B);
        const uint32 H=ShapeHash(A.Main);
        TestEqual(TEXT("same hit replays"),ShapeHash(B.Main),H);
        S.Seed+=1;
        FBatch D; Fracture(S,D);
        TestNotEqual(TEXT("seed changes shards"),ShapeHash(D.Main),H);
        S.Seed-=1;
        S.Hit=SurfacePoint(S,{-50,-37,46});
        FBatch E; Fracture(S,E);
        TestNotEqual(TEXT("impact point changes shards"),ShapeHash(E.Main),H);
        S.Hit=SurfacePoint(S,{0,0,80});
        S.Direction=FVector::RightVector;
        FBatch F; Fracture(S,F);
        TestNotEqual(TEXT("direction changes motion"),ShapeHash(F.Main),H);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBurstRayTests,"BurstLite.Geometry.HitQueries",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBurstRayTests::RunTest(const FString& Parameters)
{
    FSpec S; FVector P;
    TestFalse(TEXT("zero ray"),Ray(S,FVector::ZeroVector,FVector::ZeroVector,P));
    TestFalse(TEXT("parallel ray"),Ray(S,FVector(-20,0,6),FVector::RightVector,P));
    TestFalse(TEXT("behind origin"),Ray(S,FVector(20,0,6),FVector::ForwardVector,P));
    S.bGlass=false; S.Width=92; S.Height=132;
    for(int32 I=0;I<132;++I)
    {
        const double RadiusZ=Radius(S,(I+.5)/132.);
        if (!Ray(S,FVector(-180,0,I+.5),FVector::ForwardVector,P) || FMath::Abs(P.X+RadiusZ)>.0001)
        {AddError(TEXT("pottery sampling failed"));return false;}
    }
    return true;
}
#endif
