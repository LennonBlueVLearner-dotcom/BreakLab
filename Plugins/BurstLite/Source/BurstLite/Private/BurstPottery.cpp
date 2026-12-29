#include "BurstBuild.h"

namespace BurstGeo
{
namespace
{
struct FKey { double Z, R; };
// Outside radius as a fraction of the belly radius at each normalized height.
constexpr FKey Profile[] = {
    {0.,.49},{.055,.50},{.075,.48},{.13,.61},{.207,.80},{.30,.939},{.38,.995},
    {.438,1.},{.52,.943},{.585,.835},{.64,.664},{.69,.475},{.74,.350},
    {.80,.301},{.86,.294},{.91,.328},{.965,.438},{.985,.453},{1.,.424}
};
constexpr int32 Last = UE_ARRAY_COUNT(Profile)-1;
constexpr double Period = 1.93; // circumference in the unrolled cutting chart
using P2 = FVector2D;
using FPolygon = TArray<P2,TInlineAllocator<24>>;
const FColor Glazed(255,255,255,4), Clay(210,175,134,56);

double Slope(const FSpec& S, int32 A, int32 B)
{
    return (Profile[B].R-Profile[A].R)*S.Width*.5/((Profile[B].Z-Profile[A].Z)*S.Height);
}

struct FSampler
{
    const FSpec& S;
    double Slopes[Last+1];
    explicit FSampler(const FSpec& Spec) : S(Spec)
    {
        for (int32 I=0;I<=Last;++I) Slopes[I]=Slope(S,FMath::Max(I-1,0),FMath::Min(I+1,Last));
    }
    FVector At(P2 UV, bool bInside=false) const
    {
        const double A=UE_TWO_PI*UV.X/Period;
        const double R=Radius(S,UV.Y)-(bInside?S.Wall:0.);
        return {R*FMath::Cos(A),R*FMath::Sin(A),UV.Y*S.Height};
    }
    void Pair(FWriter& W, P2 UV, int32 K, bool bInner) const
    {
        const FKey& A=Profile[K];
        const FKey& B=Profile[K+1];
        const double T=FMath::Clamp((UV.Y-A.Z)/(B.Z-A.Z),0.,1.);
        const double Angle=UE_TWO_PI*UV.X/Period;
        double Sin, Cos;
        FMath::SinCos(&Sin,&Cos,Angle);
        const FVector Out(Cos,Sin,0);
        const FVector Pos = Out*(FMath::Lerp(A.R,B.R,T)*S.Width*.5)+FVector(0,0,UV.Y*S.Height);
        const FVector Normal = (Out-FVector(0,0,FMath::Lerp(Slopes[K],Slopes[K+1],T))).GetSafeNormal();
        W.Put(Pos,Normal,Glazed);
        if (bInner) W.Put(Pos-Out*S.Wall,-Normal,Clay);
    }
};

void Base(FWriter& W, int32 Sides)
{
    const double R=Profile[0].R*W.S.Width*.5;
    for (int32 I=0; I<2; ++I)
    {
        const FVector Normal=I?FVector::UpVector:-FVector::UpVector;
        const FVector C(0,0,I*W.S.Wall);
        const int32 Start=W.Put(C,Normal,Clay);
        for (int32 J=0;J<Sides;++J)
        {
            const double A=J*UE_TWO_PI/Sides;
            W.Put(C+FVector(R*FMath::Cos(A),R*FMath::Sin(A),0),Normal,Clay);
            W.Tri(Start,Start+1+J,Start+1+((J+1)%Sides));
        }
    }
    const int32 K=W.Count()-2*(Sides+1)+1;
    for(int32 I=0;I<Sides;++I)
    {
        const int32 J=(I+1)%Sides;
        W.Quad(K+I,K+J,K+J+Sides+1,K+I+Sides+1);
    }
}

// Half-plane clipping also clips cells to each individual strip of the turned profile.
FPolygon Clip(const FPolygon& Poly, const P2& N, double Limit)
{
    FPolygon Out;
    if (Poly.Num()<3) return Out;
    P2 Prev=Poly.Last();
    double D0=Prev.Dot(N)-Limit;
    for (P2 Next : Poly)
    {
        const double D1=Next.Dot(N)-Limit;
        if ((D0>0.)!=(D1>0.))
        {
            const P2 Cross=Prev+(Next-Prev)*(D0/(D0-D1));
            if (Out.IsEmpty() || !Out.Last().Equals(Cross,1.e-8)) Out.Add(Cross);
        }
        if (D1<=0. && (Out.IsEmpty() || !Out.Last().Equals(Next,1.e-8))) Out.Add(Next);
        D0=D1;
        Prev=Next;
    }
    if (Out.Num()>1 && Out.Last().Equals(Out[0],1.e-8)) Out.Pop(EAllowShrinking::No);
    return Out;
}

void Patch(const FPolygon& P, int32 Band, const FSampler& Sampler, FWriter& W)
{
    if (P.Num()<3) return;
    const int32 K=W.Count(), N=P.Num();
    const bool Inner = W.S.Tier!=0;
    const int32 Stride = Inner?2:1;
    for (P2 UV : P) Sampler.Pair(W,UV,Band,Inner);
    for (int32 I=2; I<N; ++I)
    {
        W.Tri(K,K+Stride*(I-1),K+Stride*I);
        if (Inner) W.Tri(K+1,K+2*I+1,K+2*I-1);
    }
    if (!Inner) return;
    for (int32 I=0;I<N;++I)
    {
        const int32 J=(I+1)%N;
        // Only real fracture edges get a wall. Chart subdivisions are not cracks.
        if (FMath::Abs(P[I].X-P[J].X)<1.e-7) continue;
        if (FMath::Abs(P[I].Y-P[J].Y)<1.e-7 && P[I].Y>1.e-7 && P[I].Y<1.-1.e-7) continue;
        W.Quad(K+2*I,K+2*J,K+2*J+1,K+2*I+1);
    }
}

// Economy and Balanced keep the outline of each convex cell and one centre pair.
// Adjacent cells sample the same profile knots and meridians on their shared edge.
// No strip-to-strip vertex duplication or dense interior tessellation in these tiers.
void FanCell(const FPolygon& Cell, P2 Middle, FWriter& W, const FSampler& Sampler)
{
    const bool DoubleWall=W.S.Tier!=0;
    const int32 Stride=DoubleWall?2:1;
    const auto Add=[&](P2 UV)
    {
        int32 K=0;
        while (K<Last-1 && Profile[K+1].Z<UV.Y) ++K;
        Sampler.Pair(W,UV,K,DoubleWall);
    };
    const int32 Start=W.Count();
    Add(Middle);
    const double Step=Period/(DoubleWall?23.:12.);
    for(int32 I=0;I<Cell.Num();++I)
    {
        const P2 A=Cell[I], B=Cell[(I+1)%Cell.Num()], D=B-A;
        Add(A);
        TArray<double,TInlineAllocator<24>> Cuts;
        if (FMath::Abs(D.Y)>1.e-8)
        {
            for(int32 K=1;K<Last;K+=DoubleWall?1:3)
            {
                const double T=(Profile[K].Z-A.Y)/D.Y;
                if (T>1.e-6 && T<.999999) Cuts.Add(T);
            }
        }
        if (FMath::Abs(D.X)>1.e-8)
        {
            const int32 L=FMath::FloorToInt(FMath::Min(A.X,B.X)/Step)+1;
            const int32 H=FMath::FloorToInt(FMath::Max(A.X,B.X)/Step);
            for(int32 K=L;K<=H;++K)
            {
                const double T=(K*Step-A.X)/D.X;
                if (T>1.e-6 && T<.999999) Cuts.Add(T);
            }
        }
        Cuts.Sort();
        double Prev=-1.;
        for(double T : Cuts)
        {
            if (T-Prev>1.e-6) Add(A+D*T);
            Prev=T;
        }
    }
    const int32 End=W.Count();
    for(int32 I=Start+Stride; I<End; I+=Stride)
    {
        const int32 Next=I+Stride<End?I+Stride:Start+Stride;
        W.Tri(Start,I,Next);
        if (!DoubleWall) continue;
        W.Tri(Start+1,Next+1,I+1);
        // Both wall edges are already present. The material detects interpolated
        // layer IDs between glaze and clay to colour the exposed cut.
        W.Quad(I,Next,Next+1,I+1);
    }
}

void SkinCell(const FPolygon& Cell, FWriter& W, const FSampler& Sampler)
{
    double MinX=MAX_dbl,MaxX=-MAX_dbl,MinY=1.,MaxY=0.;
    for (const P2 P : Cell)
    {
        MinX=FMath::Min(MinX,P.X); MaxX=FMath::Max(MaxX,P.X);
        MinY=FMath::Min(MinY,P.Y); MaxY=FMath::Max(MaxY,P.Y);
    }
    const double Step=Period/31.;
    const int32 Start=FMath::FloorToInt(MinX/Step);
    const int32 End=FMath::FloorToInt(MaxX/Step);
    for(int32 I=Start;I<=End;++I)
    {
        FPolygon Slice=Clip(Clip(Cell,P2(-1,0),-I*Step),P2(1,0),(I+1)*Step);
        if (Slice.Num()<3) continue;
        for(int32 K=0;K<Last;++K)
        {
            const double A=Profile[K].Z, B=Profile[K+1].Z;
            if (B<=MinY || A>=MaxY) continue;
            FPolygon Piece=Clip(Clip(Slice,P2(0,-1),-A),P2(0,1),B);
            Patch(Piece,K,Sampler,W);
        }
    }
}
}

double Radius(const FSpec& S, double Z)
{
    for (int32 I=1;I<=Last;++I)
    {
        if (Z>Profile[I].Z) continue;
        const auto& A=Profile[I-1];
        const auto& B=Profile[I];
        const double T=FMath::Clamp((Z-A.Z)/(B.Z-A.Z),0.,1.);
        return FMath::Lerp(A.R,B.R,T)*.5*S.Width;
    }
    return Profile[Last].R*.5*S.Width;
}

bool PotteryRay(const FSpec& S, FVector O, FVector D, FVector& Hit)
{
    double Best=MAX_dbl;
    for (int32 K=0;K<Last;++K)
    {
        const double Z0=Profile[K].Z*S.Height, Z1=Profile[K+1].Z*S.Height;
        const double M=Slope(S,K,K+1);
        const double R0=Profile[K].R*S.Width*.5+M*(O.Z-Z0);
        const double A=D.X*D.X+D.Y*D.Y-M*M*D.Z*D.Z;
        const double B=O.X*D.X+O.Y*D.Y-R0*M*D.Z;
        const double C=O.X*O.X+O.Y*O.Y-R0*R0;
        const auto Accept=[&](double T)
        {
            double Z=O.Z+T*D.Z;
            if (T>=0. && T<Best && Z>=Z0-1.e-5 && Z<=Z1+1.e-5) Best=T;
        };
        if (FMath::Abs(A)<1.e-10)
        {
            if (FMath::Abs(B)>1.e-10) Accept(-.5*C/B);
            continue;
        }
        const double Disc=B*B-A*C;
        if (Disc<0.) continue;
        const double Root=FMath::Sqrt(Disc);
        Accept((-B-Root)/A);
        Accept((-B+Root)/A);
    }
    if (FMath::Abs(D.Z)>1.e-9)
    {
        const double T=-O.Z/D.Z;
        if (T>=0. && T<Best && (O+D*T).Size2D()<=Radius(S,0.)) Best=T;
    }
    if (Best==MAX_dbl) return false;
    Hit=O+D*Best;
    return true;
}

void GlazedBody(const FSpec& S, FWriter& W)
{
    constexpr int32 N=48;
    const FSampler Sampler(S);
    W.M.ProcVertexBuffer.Reserve((Last+1)*N*2+N*2+2);
    W.M.ProcIndexBuffer.Reserve((Last+3)*N*12);
    for (int32 K=0;K<=Last;++K)
    {
        for (int32 J=0;J<N;++J)
        {
            Sampler.Pair(W,P2(Period*J/N,Profile[K].Z),FMath::Min(K,Last-1),true);
            const int32 A=(K*N+J)*2, B=(K*N+(J+1)%N)*2;
            if (K>0)
            {
                W.Quad(A-2*N,B-2*N,B,A);
                W.Quad(A-2*N+1,A+1,B+1,B-2*N+1);
            }
            if (K==Last) W.Quad(A,B,B+1,A+1);
        }
    }
    Base(W,N);
}

void SplitPottery(const FSpec& S, FBatch& Batch, FRandomStream& Rand)
{
    const int32 Nx=Columns[S.Tier], Ny=Rows[S.Tier];
    FWriter W(S,Batch.Main);
    const FSampler Sampler(S);
    TArray<P2,TInlineAllocator<112>> Seeds;
    const double Origin=FMath::Atan2(S.Hit.Y,S.Hit.X)*Period/UE_TWO_PI;
    const double HitZ=S.Hit.Z/S.Height;
    for (int32 Y=0;Y<Ny;++Y)
    {
        for (int32 X=0;X<Nx;++X)
        {
            double U=(X-Nx/2+.38*(Y%2)+Rand.FRandRange(-.35f,.35f))*Period/Nx;
            double V=(Y+.5+Rand.FRandRange(-.37f,.37f))/Ny;
            const double Weight=.49*FMath::Exp(-7.*FVector2D(U,V-HitZ).SizeSquared());
            U*=1.-Weight;
            V=FMath::Lerp(V,HitZ,Weight);
            Seeds.Add({Origin+U,V});
        }
    }
    // Partition a periodic chart. The nearest copy of each other seed is sufficient:
    // the jittered sampling never leaves a cell spanning half the circumference.
    for (int32 I=0;I<Seeds.Num();++I)
    {
        const P2 Center=Seeds[I];
        FPolygon Poly={{Center.X-Period*.5,0.},{Center.X+Period*.5,0.},
                       {Center.X+Period*.5,1.},{Center.X-Period*.5,1.}};
        for (int32 J=0;J<Seeds.Num();++J)
        {
            if (I==J) continue;
            P2 D=Seeds[J]-Center;
            D.X-=FMath::RoundToDouble(D.X/Period)*Period;
            const double D2=D.SizeSquared();
            if (D2>1.15) continue;
            const double Limit=Center.Dot(D)+.5*D2;
            bool bCrosses=false;
            for (const P2& P : Poly)
            {
                if (P.Dot(D)>Limit) {bCrosses=true;break;}
            }
            if (bCrosses) Poly=Clip(Poly,D,Limit);
        }
        if (Poly.Num()<3) continue;
        P2 Mean(0.,0.);
        for (P2 P : Poly) Mean+=P;
        Mean/=Poly.Num();
        W.Motion=Launch(S,Sampler.At(Mean),Rand);
        if (S.Tier<2) FanCell(Poly,Mean,W,Sampler);
        else SkinCell(Poly,W,Sampler);
        ++Batch.Pieces;
    }
    W.Motion=Launch(S,FVector(0,0,S.Wall*.5),Rand);
    W.Motion.Velocity*=.26;
    W.Motion.Spin*=.32;
    Base(W,24);
    ++Batch.Pieces;
}
}
