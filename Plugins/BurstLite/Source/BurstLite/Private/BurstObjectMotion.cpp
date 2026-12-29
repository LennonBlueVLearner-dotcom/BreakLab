#include "BurstObject.h"
#include "Materials/MaterialInterface.h"

namespace BurstObject
{
void Plan(const UBurstLiteComponent& Config,int32 Tier,FInput& Input)
{
    static constexpr int32 Count[5][3]={{10,22,42},{16,34,60},{12,26,44},{12,27,48},{16,36,64}};
    static constexpr int32 Chips[5][3]={{8,25,51},{14,43,76},{12,36,68},{9,29,55},{10,34,64}};
    static constexpr int32 Source[]={770,2350,7200};
    const int32 P=FMath::Clamp(int32(Config.Pattern),0,4);
    const int32 T=FMath::Clamp(Tier,0,2);
    Input.MainLimit=Count[P][T];
    if(Config.PieceLimit>0) Input.MainLimit=FMath::Min(Input.MainLimit,Config.PieceLimit);
    Input.NumChips=Chips[P][T];
    Input.SourceLimit=Source[T];
    Input.MaterialLimit=2+2*T;
}

namespace
{
using V=FVector;
using C=FLinearColor;
using M=BurstGeo::FMotion;

V FinalSpeed(const FInput& Input,V Speed)
{
    const auto& S=Input.Spec;
    const auto& T=S.Tuning;
    const V Ax=S.Direction*Speed.Dot(S.Direction);
    Speed=Ax*T.AxialScale+(Speed-Ax)*T.SpreadScale;
    Speed.Z+=T.ExtraLift;
    return (Speed*S.Strength).GetClampedToMaxSize(1450.);
}

C Highlight(EBurstPattern Style)
{
    switch(Style)
    {
        case EBurstPattern::Shatter:return C(.40f,.86f,1.f);
        case EBurstPattern::Pierce:return C(1.,.35f,.065f);
        case EBurstPattern::Splinter:return C(.97f,.62f,.235f);
        case EBurstPattern::Lift:return C(.165f,.91f,.95f);
        default:return C(1.,.575f,.12f);
    }
}

M Launch(const FInput& Input,V Center,FRandomStream& Rand)
{
    const auto& S=Input.Spec;
    const auto F=[&](double L,double H){return L+(H-L)*Rand.FRand();};
    const V N=S.Direction, D=Center-S.Hit, Z=V::UpVector;
    const double Scale=FMath::Max(10.,S.Width*.69);
    const double Dist=D.Size()/Scale;
    const double Weight=FMath::Exp(-2.95*Dist);
    const V Out=Center.GetSafeNormal(1.e-5,Z);
    const V FromHit=D.GetSafeNormal(1.e-5,N);
    const double Path=D.Dot(N);
    const V Side=D-N*Path;
    const V RandVec=Rand.VRand();
    const V Radial=Side.GetSafeNormal(1.e-5,RandVec);
    V Speed;
    double Delay,Spin;
    switch(Input.Pattern)
    {
    case EBurstPattern::Shatter:
        Speed=Radial*(F(130,310)+340.*Weight)+N*(F(98,210)+375.*Weight)*(Rand.FRand()<.20f?-.6:1.);
        Speed+=Z*F(20,105)+RandVec*54.;
        Delay=.003+.065*Dist+F(0,.011);Spin=F(8,21);break;
    case EBurstPattern::Pierce:
    {
        const double Jet=FMath::Clamp(Path/Scale,0.,1.)*FMath::Exp(-3.5*Side.Size()/Scale);
        Speed=N*(F(170,290)+1080.*Jet-704.*Weight)+Out*F(65,159)+Radial*F(65,160)+RandVec*73.+Z*F(19,136);
        Delay=.001+.026*Dist+F(0,.009);Spin=F(7,19);break;
    }
    case EBurstPattern::Splinter:
        Speed=Input.Grain*F(-162,201)+N*F(80,214)+Radial*(F(65,175)+188.*Weight)+RandVec*60.+Z*F(75,220);
        Delay=.006+Dist*.041+F(0,.031);Spin=F(3.4f,10.f);break;
    case EBurstPattern::Lift:
    {
        const V SideLift=Z.Cross(Out).GetSafeNormal(1.e-6,V::RightVector);
        Speed=SideLift*F(102,268)+Out*F(30,114)+V(RandVec.X,RandVec.Y,0)*55.+Z*F(316,590);
        Delay=.01+FMath::Clamp(.5-Center.Z/S.Width,0.,1.)*.175+F(0,.07);
        Spin=F(4,13);break;
    }
    default:
        Speed=Out*F(195,369)+FromHit*(F(60,145)+206.*Weight)+N*F(43,153)+RandVec*84.+Z*F(156,320);
        Delay=Dist*.021+F(0,.017);Spin=F(5,16);break;
    }
    const double SizeScale=FMath::Clamp(FMath::Sqrt(S.Width/112.),.44,1.85);
    return {Center,FinalSpeed(Input,Speed*SizeScale),
        FMath::Min(.37,Delay)*S.Tuning.DelayScale,Spin*S.Tuning.SpinScale*(Rand.FRand()<.5?-1.:1.)*FMath::Sqrt(S.Strength)};
}

void Emit(const FInput& In,const FPart& Part,int32 Piece,FRandomStream& R,FOutput& Out,TArray<int32>& Groups)
{
    BurstGeo::FWriter W(In.Spec,Out.GPU.Main);
    const FVector Pivot(Part.Box.GetCenter());
    W.Motion=Launch(In,Pivot,R);
    Out.Motion.Add(W.Motion);
    const float Value=R.FRandRange(.86f,1.09f);
    const C Light=Highlight(In.Pattern);
    const C Wall=In.Pattern==EBurstPattern::Splinter?C(.66f,.352f,.098f):
        In.Pattern==EBurstPattern::Lift?C(.021f,.29f,.39f):
        In.Pattern==EBurstPattern::Shatter?C(.16f,.48f,.68f):C(.414f,.245f,.104f);
    // Adjacent triangles often share a clipped edge. Reuse only identical attributes within a shard.
    const FFace* Previous=nullptr;
    int32 PrevIndex[3]={};
    for(const FFace& Face:Part.Faces)
    {
        const FSlot* Slot=In.Slots.IsValidIndex(Face.Slot)?&In.Slots[Face.Slot]:nullptr;
        const int32 Group=Slot?Groups[Face.Slot]:INDEX_NONE;
        int32 Indices[3];
        for(int32 K=0;K<3;++K)
        {
            const auto& Point=Face.V[K];
            int32& Index=Indices[K];
            Index=INDEX_NONE;
            if(Previous && Previous->Slot==Face.Slot)
            {
                for(int32 J=0;J<3;++J)
                {
                    const auto& B=Previous->V[J];
                    if(Point.P!=B.P || Point.N!=B.N || Point.Color!=B.Color) continue;
                    if(Group!=INDEX_NONE && (Point.UV!=B.UV || Point.U!=B.U || Point.bFlip!=B.bFlip)) continue;
                    Index=PrevIndex[J];break;
                }
            }
            if(Index!=INDEX_NONE) continue;
            if(Group!=INDEX_NONE)
            {
                auto& G=Out.Original[Group];
                Index=G.Mesh.ProcVertexBuffer.AddDefaulted();
                auto& Vertex=G.Mesh.ProcVertexBuffer[Index];
                Vertex.Position=V(Point.P);
                Vertex.Normal=V(Point.N);
                Vertex.Color=Point.Color;
                Vertex.Tangent=FProcMeshTangent(V(Point.U),Point.bFlip);
                Vertex.UV0=FVector2D(Point.UV);
                G.Ids.Add(Piece);
                G.Mesh.SectionLocalBox+=Vertex.Position;
            }
            else
            {
                C Paint=Slot?Point.Color.ReinterpretAsLinear()*Slot->Color:Wall;
                if(Slot && In.Pattern==EBurstPattern::Lift) Paint=FMath::Lerp(Paint,Light,.16f);
                if(Slot && In.Pattern==EBurstPattern::Shatter) Paint=FMath::Lerp(Paint,Light,.075f);
                FColor Color=(Paint*In.Tint*Value).ToFColor(false);
                Color.A=Slot?54:159;
                Index=W.Put(V(Point.P),V(Point.N),Color);
            }
        }
        if(Group==INDEX_NONE) W.Tri(Indices[0],Indices[1],Indices[2]);
        else
        {
            auto& Buffer=Out.Original[Group].Mesh.ProcIndexBuffer;
            for(int32 Index:Indices) Buffer.Add(Index);
        }
        Previous=&Face;
        for(int32 I=0;I<3;++I) PrevIndex[I]=Indices[I];
    }
    ++Out.GPU.Pieces;
}

void Chips(const FInput& In,FRandomStream& R,FOutput& Out)
{
    const auto& S=In.Spec;
    BurstGeo::FWriter W(S,Out.GPU.Main);
    const auto Style=In.Pattern;
    for(int32 I=0;I<In.NumChips;++I)
    {
        const V Random=R.VRand();
        V Start=S.Hit+R.VRand()*S.Width*.028;
        V Dir=(Random+S.Direction*(I%4==0?-.62:.36)).GetSafeNormal();
        V Axis=R.VRand();
        double Length=R.FRandRange(.65f,3.65f)*FMath::Clamp(S.Width/122.,.35,2.25);
        double Speed=R.FRandRange(291.f,762.f);
        if(Style==EBurstPattern::Pierce)
        {
            Dir=(Random*.53+S.Direction*(I%4==0?-1.:1.)).GetSafeNormal();
            Speed*=1.34;
        }
        else if(Style==EBurstPattern::Splinter)
        {
            Axis=(In.Grain+Axis*.18).GetSafeNormal();
            Length*=2.15;
        }
        else if(Style==EBurstPattern::Lift)
        {
            Start=V(In.Parts[I%In.Parts.Num()].Box.GetCenter());
            Dir=(V::UpVector+Random*.64).GetSafeNormal();
        }
        const V Cross=Axis.Cross(Dir).GetSafeNormal(1.e-5,V::RightVector);
        W.Motion={Start,FinalSpeed(In,Dir*Speed+V::UpVector*R.FRandRange(52.f,159.f)),
            R.FRandRange(.0f,Style==EBurstPattern::Lift?.23f:.067f)*S.Tuning.DelayScale,
            R.FRandRange(11.f,37.f)*S.Tuning.SpinScale};
        FColor Tint=(Highlight(Style)*R.FRandRange(.65f,1.08f)).ToFColor(false);
        Tint.A=I%5==0?253:202;
        const int32 J=W.Count();
        W.Put(Start+Axis*Length,Cross,Tint);
        W.Put(Start-Axis*Length*.9+Cross*Length*.18,Cross,Tint);
        W.Put(Start-Axis*Length*.48-Cross*Length*.27,Cross,Tint);
        W.Tri(J,J+1,J+2);
        ++Out.GPU.Chips;
    }
}
}

void Fracture(FInput& In,FOutput& Out)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BurstLite_SplitObject);
    FRandomStream R(In.Spec.Seed);
    Divide(In,R);
    if(In.Parts.IsEmpty()) return;
    TArray<int32> Groups;
    Groups.Init(INDEX_NONE,In.Slots.Num());
    for(int32 I=0;I<In.Slots.Num() && Out.Original.Num()<In.MaterialLimit;++I)
    {
        const auto& S=In.Slots[I];
        if(!S.bTransfer) continue;
        int32 Index=Out.Original.IndexOfByPredicate([&](const FDrawGroup& G){return G.Material==S.Material;});
        if(Index==INDEX_NONE)
        {
            Index=Out.Original.AddDefaulted();
            Out.Original[Index].Material=S.Material;
        }
        Groups[I]=Index;
    }
    int32 N=0;
    for(auto& Part:In.Parts) N+=Part.Faces.Num();
    if(!Out.Original.IsEmpty())
    {
        TArray<int32,TInlineAllocator<8>> Costs;
        Costs.Init(0,Out.Original.Num());
        for(const auto& Part:In.Parts) for(const auto& Face:Part.Faces)
            if(Groups.IsValidIndex(Face.Slot) && Groups[Face.Slot]!=INDEX_NONE)
                ++Costs[Groups[Face.Slot]];
        for(int32 I=0;I<Costs.Num();++I)
        {
            auto& G=Out.Original[I];
            G.Mesh.ProcVertexBuffer.Reserve(Costs[I]*3);
            G.Mesh.ProcIndexBuffer.Reserve(Costs[I]*3);
            G.Ids.Reserve(Costs[I]*3);
            N-=Costs[I];
        }
    }
    Out.GPU.Main.ProcVertexBuffer.Reserve((N+In.NumChips)*3);
    Out.GPU.Main.ProcIndexBuffer.Reserve((N+In.NumChips)*3);
    Out.Motion.Reserve(In.Parts.Num());
    for(int32 I=0;I<In.Parts.Num();++I) Emit(In,In.Parts[I],I,R,Out,Groups);
    Out.Original.RemoveAll([](const FDrawGroup& G){return G.Ids.IsEmpty();});
    Chips(In,R,Out);
    ImpactLayer(In,Out);
    const double Reach=FMath::Max(1750.,In.Spec.Depth+In.Spec.Width*1.2);
    Out.GPU.Main.SectionLocalBox=Out.GPU.Main.SectionLocalBox.ExpandBy(Reach);
}

void ImpactLayer(const FInput& In,FOutput& Out)
{
    if(!In.Spec.Tuning.bAccents || In.Spec.Tier==0) return;
    // The accent draw is independent of cut count so both scheduling paths give identical poses.
    FRandomStream Flash(In.Spec.Seed ^ 0x41395A1);
    BurstGeo::AddImpactLayer(In.Spec,Out.GPU,Flash);
    const C Light=Highlight(In.Pattern);
    for(auto& Vtx:Out.GPU.Accent.ProcVertexBuffer)
    {
        FColor H=Light.ToFColor(false);
        H.A=Vtx.Color.A;
        Vtx.Color=H;
    }
    if(Out.GPU.Accents) Out.GPU.Accent.SectionLocalBox=Out.GPU.Accent.SectionLocalBox.ExpandBy(660.);
}

void Describe(const FOutput& Result,FBurstObjectReport& Report)
{
    FBurstReport& R=Report.Burst;
    R.ShellPieces=Result.GPU.Pieces;
    R.Chips=Result.GPU.Chips;
    R.AccentShapes+=Result.GPU.Accents;
    Report.OriginalMaterialSections=Result.Original.Num();
    auto Count=[&](const FProcMeshSection& M)
    {
        if(M.ProcIndexBuffer.IsEmpty()) return;
        ++R.Sections;
        R.Vertices+=M.ProcVertexBuffer.Num();
        R.Triangles+=M.ProcIndexBuffer.Num()/3;
    };
    Count(Result.GPU.Main);Count(Result.GPU.Accent);
    for(const auto& G:Result.Original) Count(G.Mesh);
}
}
