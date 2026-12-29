#include "BurstGeometry.h"
#include "BurstBuild.h"

namespace BurstGeo
{
int32 PieceCost(bool bGlass, int32 Tier)
{
    check(Tier >= 0 && Tier < 3);
    if (bGlass)
    {
        const int32 N = EdgeSteps[Tier]*4;
        return N+(RingCount[Tier]-1)*(N+N/2)+GlassChips[Tier];
    }
    return Columns[Tier]*Rows[Tier]+1+VaseChips[Tier];
}

bool Ray(const FSpec& S, FVector Origin, FVector Direction, FVector& LocalHit)
{
    if (Origin.ContainsNaN() || Direction.ContainsNaN() || Direction.IsNearlyZero()) return false;
    const FVector O = S.ToWorld.InverseTransformPosition(Origin);
    const FVector D = S.ToWorld.InverseTransformVector(Direction).GetSafeNormal();
    if (D.IsNearlyZero()) return false;
    if (!S.bGlass) return PotteryRay(S,O,D,LocalHit);
    if (FMath::Abs(D.X)<1.e-8) return false;
    const double T = -O.X/D.X;
    if (T<0.) return false;
    const FVector P = O+D*T;
    if (P.Z < 0 || P.Z > S.Height || FMath::Abs(P.Y) > S.Width*.5) return false;
    LocalHit=P;
    return true;
}

FVector SurfacePoint(const FSpec& S, FVector LocalHit)
{
    // Keep the pressure origin just inside the boundary, avoiding zero-area cells at corner hits.
    const double Z = FMath::Clamp(LocalHit.Z, S.Height*.012,S.Height*.988);
    if (S.bGlass) return FVector(0,FMath::Clamp(LocalHit.Y,-S.Width*.488,S.Width*.488), Z);
    FVector N = LocalHit.GetSafeNormal2D();
    if (N.IsNearlyZero()) N = (-S.ToWorld.InverseTransformVector(S.Direction)).GetSafeNormal2D();
    if (N.IsNearlyZero()) N = -FVector::ForwardVector;
    return N*Radius(S,Z/S.Height)+FVector(0,0,Z);
}

void BuildBody(const FSpec& S, FProcMeshSection& Mesh)
{
    FWriter W(S,Mesh,false);
    if (!S.bGlass) { GlazedBody(S,W); return; }
    const FVector N(-1,0,0);
    for (const FVector2D UV : { FVector2D(0,0),FVector2D(1,0),FVector2D(1,1),FVector2D(0,1) })
        W.Put(FVector(0,S.Width*(UV.X-.5),S.Height*UV.Y), N, FColor::White, UV);
    W.Quad(0,1,2,3);
}

static FVector FinalVelocity(const FSpec& S,FVector V)
{
    const double Axial=V.Dot(S.Direction);
    V=V*S.Tuning.SpreadScale + S.Direction*(Axial*(S.Tuning.AxialScale-S.Tuning.SpreadScale));
    V.Z+=S.Tuning.ExtraLift;
    return (V*S.Strength).GetClampedToMaxSize(1380.);
}

FMotion Launch(const FSpec& S, FVector Center, FRandomStream& Rand)
{
    const auto R = [&Rand](double A,double B){return FMath::Lerp(A,B,double(Rand.FRand()));};
    const FVector Offset = S.ToWorld.TransformVector(Center-S.Hit);
    const double Size = FMath::Max(12.,S.ToWorld.TransformVector({0,S.Width*.5,S.Height*.63}).Size());
    const double Dist = FMath::Clamp(Offset.Size()/Size,0.,1.6);
    const double Pressure = FMath::Exp(-2.05*Dist);
    FVector V;
    double Delay;
    if (S.bGlass)
    {
        // A hammer pushes through the centre; a few wedges spall back towards the striker.
        const FVector Radial = Offset.GetSafeNormal();
        const double Through = (Rand.FRand()<.17f ? -.48 : 1.) * (96.+398.*Pressure);
        V = Radial*(R(102,230)+Pressure*325.) + S.Direction*(Through*R(.73,1.3));
        V += FVector::UpVector*R(25,144) + Rand.VRand()*R(12,75);
        Delay = .006 + .054*Dist + R(0,.009);
    }
    else
    {
        // Entry chips recoil. Behind the centreline a narrow, faster exit fan carries the blow.
        const FVector Shell = S.ToWorld.TransformVector(FVector(Center.X,Center.Y,0)).GetSafeNormal();
        const double Path = FVector::DotProduct(Offset,S.Direction);
        const double RadiusToRay = (Offset-S.Direction*Path).Size();
        const double Exit = FMath::Clamp(Path/Size,0.,1.)*FMath::Exp(-2.6*RadiusToRay/Size);
        const double Height = (Center.Z-S.Hit.Z)/S.Height;
        V = Shell*R(98,219)+S.Direction*(R(115,217)+Exit*1000.-Pressure*343.);
        V += Offset.GetSafeNormal()*(98.+Pressure*177.)+FVector::UpVector*(R(60,195)+Height*112.)+Rand.VRand()*53.;
        Delay = .002+R(0.,.014)+.029*Dist;
    }
    const double Spin = R(6.5,17.)*(Rand.FRand()<.5f ? -1. : 1.)*(1.+.36*Pressure);
    return {Center,FinalVelocity(S,V),Delay*S.Tuning.DelayScale,Spin*FMath::Sqrt(S.Strength)*S.Tuning.SpinScale};
}

namespace
{
void PanePiece(FWriter& W, FRandomStream& R, TConstArrayView<FVector> Polygon)
{
    FVector Center(0.);
    for (const FVector& V : Polygon) Center+=V;
    Center/=Polygon.Num();
    W.Motion = Launch(W.S,Center,R);
    const FVector Axis(1,0,0), D = Axis*(W.S.Wall*.5);
    const uint8 Tone = static_cast<uint8>(R.RandRange(112,246));
    FColor Side(108,199,215,139), Rim(197,245,255,144);
    FColor Fill(Tone,Tone,static_cast<uint8>(FMath::Min(255,int32(Tone)+19)),99);
    const int32 K = W.Count();
    const int32 N = Polygon.Num();
    const double Bevel = W.S.Tier==0 ? 0. : .028;
    for (const FVector& V : Polygon)
    {
        W.Put(V-D,-Axis,Side);
        W.Put(V+D,Axis,Side);
        W.Put(FMath::Lerp(V,Center,Bevel),-Axis,Fill);
    }
    for (int32 I=0; I<N; ++I)
    {
        int32 A=K+3*I, B=K+3*((I+1)%N);
        W.Quad(A,B,B+1,A+1);
        if (Bevel>0)
        {
            W.M.ProcVertexBuffer[A].Color = (I%3==0) ? Rim : Side;
            W.Quad(A,A+2,B+2,B);
        }
    }
    for (int32 I=2; I<N; ++I)
    {
        // Both glass materials are two-sided. Never shade a second, coplanar glass skin.
        W.Tri(K+2,K+3*(I-1)+2,K+3*I+2);
    }
}

void SplitPane(const FSpec& S, FBatch& Batch, FRandomStream& R)
{
    FWriter W(S,Batch.Main);
    const double Y = S.Width*.5;
    const FVector Corner[] = {{0,-Y,0},{0,Y,0},{0,Y,S.Height},{0,-Y,S.Height}};
    const int32 Step = EdgeSteps[S.Tier], N = Step*4, Rings = RingCount[S.Tier];
    FVector Grid[5][24];
    for (int32 I=0; I<N; ++I)
    {
        const int32 Side=I/Step;
        const double U = ((I%Step)+((I%Step)==0 ? 0. : R.FRandRange(-.36f,.36f)))/Step;
        const FVector Edge = FMath::Lerp(Corner[Side],Corner[(Side+1)%4],U);
        Grid[0][I]=S.Hit;
        for (int32 J=1; J<Rings; ++J)
        {
            const double T=(J+R.FRandRange(-.29f,.29f))/Rings;
            Grid[J][I]=FMath::Lerp(S.Hit,Edge,FMath::Pow(T,1.48));
        }
        Grid[Rings][I]=Edge;
    }
    // A shared jittered web, with diagonals in alternating cells. Adjacent pieces have identical cuts.
    for (int32 I=0; I<N; ++I)
    {
        const int32 J=(I+1)%N;
        for (int32 K=0; K<Rings; ++K)
        {
            const FVector A=Grid[K][I],B=Grid[K+1][I],C=Grid[K+1][J],D=Grid[K][J];
            if (K==0) PanePiece(W,R,{A,B,C});
            else if ((I+K)%2==0) PanePiece(W,R,{A,B,C,D});
            else
            {
                if (R.FRand()>.5f) {PanePiece(W,R,{A,B,D}); PanePiece(W,R,{B,C,D});}
                else {PanePiece(W,R,{A,B,C}); PanePiece(W,R,{A,C,D});}
                ++Batch.Pieces;
            }
            ++Batch.Pieces;
        }
    }
}

void ThrowChips(const FSpec& S, FBatch& B, FRandomStream& R)
{
    FWriter W(S,B.Main);
    const int32 Num=S.bGlass ? GlassChips[S.Tier] : VaseChips[S.Tier];
    for (int32 I=0; I<Num; ++I)
    {
        const FVector Dir = R.VRand();
        const bool bExit = !S.bGlass && (I%3==0);
        const FVector Along = S.Direction*(bExit ? 2.62 : (I%4==0 ? -.62 : .28));
        const double LaunchSpeed=R.FRandRange(245.f,820.f)*(bExit?1.42:(I%5==0?.58:1.));
        FVector V = (Dir+Along).GetSafeNormal()*LaunchSpeed+FVector::UpVector*R.FRandRange(60.f,186.f);
        const FVector Origin = S.Hit + R.VRand()*(S.Width*.034);
        const double Length = R.FRandRange(.55f,3.4f)*FMath::Clamp(S.Height/132.,.35,1.95);
        const FVector Axis = R.VRand(), Short=Axis.Cross(Dir).GetSafeNormal();
        W.Motion={Origin,FinalVelocity(S,V),R.FRandRange(0.f,S.bGlass?.096f:.051f)*S.Tuning.DelayScale,R.FRandRange(12.f,38.f)*S.Tuning.SpinScale};
        const int32 K=W.Count();
        const FColor Tone=S.bGlass ? FColor(141,219,255,I%4==0?248:144)
            : (I%3==0 ? FColor(24,89,143,197) : FColor(243,203,151,I%7==0?245:182));
        const FVector Normal=Axis.Cross(Short).GetSafeNormal(1.e-12,FVector::UpVector);
        W.Put(Origin+Axis*Length,Normal,Tone);
        W.Put(Origin-Axis*(Length*.85)+Short*(Length*.32),Normal,Tone);
        W.Put(Origin-Axis*(Length*.6)-Short*(Length*.48),Normal,Tone);
        W.Tri(K,K+1,K+2);
        ++B.Chips;
    }
}

void AddFlashes(const FSpec& S, FBatch& B, FRandomStream& R)
{
    if (S.Tier==0 || !S.Tuning.bAccents) return;
    FWriter W(S,B.Accent);
    const double Scale = FMath::Clamp(S.Height/135.,.3,2.);
    const FColor White = S.bGlass ? FColor(141,229,255,243) : FColor(255,181,84,254);
    const auto Oval=[&](FVector Pivot, FVector V, FVector A, FVector D,double Wait,double Duration, FColor C)
    {
        W.Motion = {Pivot,V,Wait,Duration};
        const int32 Base=W.Put(Pivot,-FVector::ForwardVector,C);
        C.A=0;
        for(int32 J=0;J<9;++J)
        {
            const double Angle=UE_TWO_PI*J/9.;
            W.Put(Pivot+A*FMath::Cos(Angle)+D*FMath::Sin(Angle),-FVector::ForwardVector,C);
            W.Tri(Base,Base+1+J,Base+1+((J+1)%9));
        }
        ++B.Accents;
    };
    FVector Start=S.Hit-S.ToWorld.InverseTransformVector(S.Direction)*2.;
    const FVector Cross=S.ToWorld.InverseTransformVector(S.Direction).GetSafeNormal();
    FVector X,Y;
    Cross.FindBestAxisVectors(X,Y);
    const FVector Diagonal=(X+Y*.56).GetSafeNormal();
    const FVector Across=Diagonal.Cross(Cross);
    Oval(Start,FVector::ZeroVector,X*Scale*26.,Y*Scale*24.,-.008,.111,White);
    Oval(Start,FVector::ZeroVector,Across*Scale*75.,Diagonal*Scale*2.45,-.008,.103,White);
    Oval(Start,FVector::ZeroVector,Diagonal*Scale*45.,Across*Scale*1.9,-.003,.092,White);
    const int32 Streaks=S.Tier==2?39:23;
    for (int32 I=0;I<Streaks;++I)
    {
        const double Angle = (I+R.FRand())*UE_TWO_PI/Streaks;
        const FVector Ray = X*FMath::Cos(Angle)+Y*FMath::Sin(Angle);
        const FVector O = Start+Ray*Scale*R.FRandRange(3.f,14.f);
        const FVector V = (S.ToWorld.TransformVectorNoScale(Ray)*R.FRandRange(245.f,804.f)
                 +S.Direction*R.FRandRange(-300.f,402.f))*S.Strength;
        W.Motion = {O,V,R.FRandRange(-.007f,.054f),R.FRandRange(.111f,.298f)};
        const FVector Width = Ray.Cross(Cross)*R.FRandRange(.25f,1.26f)*Scale;
        const int32 Base=W.Count();
        FColor Tip=White; Tip.A=0;
        W.Put(O+Ray*Scale*R.FRandRange(6.f,19.f),Cross,Tip);
        W.Put(O+Width,Cross,White);
        W.Put(O-Ray*Scale*R.FRandRange(9.f,34.f),Cross,Tip);
        W.Put(O-Width,Cross,White);
        W.Quad(Base,Base+1,Base+2,Base+3);
        ++B.Accents;
    }
    const int32 Dust=S.bGlass?6:(S.Tier==2?24:13);
    for(int32 I=0;I<Dust;++I)
    {
        const FVector V = (R.VRand()*R.FRandRange(155.f,405.f)+S.Direction*(S.bGlass?36.:212.)
                         +FVector::UpVector*146.)*S.Strength;
        const double Radius = Scale*R.FRandRange(9.f,39.f);
        const FColor Tint=S.bGlass ? FColor(97,172,197,8) : FColor(228,159,94,17);
        Oval(Start+R.VRand()*10., V,X*Radius,Y*(Radius*.84),R.FRandRange(.0f,.085f),R.FRandRange(.28f,.61f),Tint);
    }
}
}

void AddImpactLayer(const FSpec& S, FBatch& Batch, FRandomStream& R)
{
    AddFlashes(S,Batch,R);
}

void Fracture(const FSpec& S, FBatch& Batch)
{
    FRandomStream R(S.Seed);
    const int32 Cost=PieceCost(S.bGlass,S.Tier);
    const int32 VaseReserve[]={14,30,63};
    const int32 VaseIndices[]={38,153,168};
    Batch.Main.ProcVertexBuffer.Reserve(S.bGlass ? Cost*8 : Cost*VaseReserve[S.Tier]);
    Batch.Main.ProcIndexBuffer.Reserve(S.bGlass ? Cost*30 : Cost*VaseIndices[S.Tier]);
    if (S.bGlass) SplitPane(S,Batch,R);
    else SplitPottery(S,Batch,R);
    ThrowChips(S,Batch,R);
    AddFlashes(S,Batch,R);
    check(Batch.Pieces+Batch.Chips<=Cost);
    // Bounds must include all GPU displacement, even if the source has left the view.
    const FVector Inv = S.ToWorld.GetScale3D().GetAbs().ComponentMax(FVector(.01));
    const double Travel = FMath::Min(1800., 1480.*S.Strength+S.Depth)+S.Height+S.Width;
    Batch.Main.SectionLocalBox = Batch.Main.SectionLocalBox.ExpandBy(FVector(Travel)/Inv);
    if (Batch.Accents)
        Batch.Accent.SectionLocalBox = Batch.Accent.SectionLocalBox.ExpandBy(FVector(375.*S.Strength)/Inv);
}
}
