#include "BurstObject.h"

namespace BurstObject
{
void FPart::Update()
{
    Box=FBox3f(ForceInit);
    for(const auto& F:Faces)
        for(const auto& V:F.V) Box+=V.P;
    if(!Box.IsValid) { Weight=0;return; }
    const auto Size=Box.GetSize();
    Weight=Size.X*Size.Y+Size.Y*Size.Z+Size.X*Size.Z+.04f*Size.SizeSquared();
}

namespace
{
using P=FVector3f;
struct FSegment { P A,B; };

FPoint Mix(const FPoint& A,const FPoint& B,float T)
{
    FPoint V;
    V.P=FMath::Lerp(A.P,B.P,T);
    V.N=FMath::Lerp(A.N,B.N,T).GetSafeNormal();
    V.U=FMath::Lerp(A.U,B.U,T).GetSafeNormal();
    V.UV=FMath::Lerp(A.UV,B.UV,T);
    const auto C=[T](uint8 U,uint8 W){return uint8(FMath::RoundToInt(FMath::Lerp(float(U),float(W),T)));};
    V.Color=FColor(C(A.Color.R,B.Color.R),C(A.Color.G,B.Color.G),C(A.Color.B,B.Color.B),C(A.Color.A,B.Color.A));
    V.bFlip=A.bFlip;
    return V;
}

void AddCut(FPart& Part,P A,P B,P C,P N)
{
    if((B-A).Cross(C-A).SizeSquared()<1.e-10f) return;
    auto& F=Part.Faces.AddDefaulted_GetRef();
    F.V[0].P=A;F.V[1].P=B;F.V[2].P=C;
    const P U=(B-A).GetSafeNormal();
    for(auto& V:F.V){V.N=N; V.U=U;}
}

// Paper-thin geometry (a single planar card or a flat window) needs a second face
// and a rim, otherwise shards vanish when they rotate edge-on.
void Thicken(FPart& Part,float Scale)
{
    if(Part.Faces.IsEmpty() || Part.Faces.Num()>256) return;
    const auto& F=Part.Faces[0];
    const P A=F.V[0].P;
    P N=(F.V[1].P-A).Cross(F.V[2].P-A).GetSafeNormal();
    if(N.IsNearlyZero()) return;
    const float W=FMath::Clamp(Scale*.006f,.09f,2.5f);
    for(const auto& Tri:Part.Faces) for(const auto& V:Tri.V)
        if(FMath::Abs((V.P-A).Dot(N))>W*.025f) return;
    if(F.V[0].N.Dot(N)<0) N=-N;
    const P In=-W*N;
    const int32 Count=Part.Faces.Num();
    TArray<FSegment> Edges;
    for(int32 I=0;I<Count;++I)
    {
        const auto Tri=Part.Faces[I];
        for(int32 J=0;J<3;++J)
        {
            const P U=Tri.V[J].P,V=Tri.V[(J+1)%3].P;
            const int32 Id=Edges.IndexOfByPredicate([&](const FSegment& E){
                return (E.A.Equals(V,.0001f) && E.B.Equals(U,.0001f)) || (E.A.Equals(U,.0001f) && E.B.Equals(V,.0001f));
            });
            if(Id==INDEX_NONE) Edges.Add({U,V}); else Edges.RemoveAtSwap(Id,1,EAllowShrinking::No);
        }
        AddCut(Part,Tri.V[2].P+In,Tri.V[1].P+In,Tri.V[0].P+In,-N);
    }
    for(const auto& Edge:Edges)
    {
        const P Side=(Edge.B-Edge.A).Cross(N).GetSafeNormal();
        AddCut(Part,Edge.A,Edge.B,Edge.B+In,Side);
        AddCut(Part,Edge.A,Edge.B+In,Edge.A+In,Side);
    }
}

// Keep existing seams intact before slicing solid pieces. A box with trim, for example,
// should shed planks and fittings without sawing across every sheet on every pass.
void SeparateIslands(TArray<FPart>& Parts,int32 Id,int32 MaxGroups,float Scale)
{
    const auto& Faces=Parts[Id].Faces;
    const int32 N=Faces.Num();
    if(N<24 || MaxGroups<2) return;
    TArray<int32> Parents;
    Parents.SetNumUninitialized(N);
    TMap<FIntVector,int32> Vertex;
    Vertex.Reserve(N);
    const auto Find=[&](int32 A)
    {
        while(Parents[A]!=A)
        {
            Parents[A]=Parents[Parents[A]];
            A=Parents[A];
        }
        return A;
    };
    const float Density=100000.f/FMath::Max(Scale,.05f);
    for(int32 I=0;I<N;++I)
    {
        Parents[I]=I;
        for(const auto& V:Faces[I].V)
        {
            const P Q=V.P*Density;
            const FIntVector K(FMath::RoundToInt(Q.X),FMath::RoundToInt(Q.Y),FMath::RoundToInt(Q.Z));
            if(const int32* Other=Vertex.Find(K))
            {
                const int32 A=Find(I),B=Find(*Other);
                Parents[FMath::Max(A,B)]=FMath::Min(A,B);
            }
            else Vertex.Add(K,I);
        }
    }
    struct FIsland
    {
        FBox3f Bounds=FBox3f(ForceInit);
        int32 Group=0;
        int32 Count=0;
    };
    TArray<FIsland,TInlineAllocator<32>> Islands;
    TArray<int32> IslandId;
    IslandId.SetNumUninitialized(N);
    for(int32 I=0;I<N;++I)
    {
        const int32 Root=Find(I);
        if(Root==I)
        {
            if(Islands.Num()>=384) return;
            IslandId[I]=Islands.AddDefaulted();
        }
        else IslandId[I]=IslandId[Root];
        auto& H=Islands[IslandId[I]];
        ++H.Count;
        for(const auto& V:Faces[I].V) H.Bounds+=V.P;
    }
    if(Islands.Num()<2) return;
    // Split by island centers. Concentric layers stay together and are subsequently cut as one.
    TArray<FBox3f,TInlineAllocator<32>> Groups;
    Groups.Add(FBox3f(ForceInit));
    for(const auto& H:Islands) Groups[0]+=H.Bounds.GetCenter();
    while(Groups.Num()<MaxGroups)
    {
        int32 Next=INDEX_NONE;
        float Best=Scale*.06f;
        for(int32 J=0;J<Groups.Num();++J)
        {
            const float D=Groups[J].GetSize().GetMax();
            if(D>Best) {Best=D; Next=J;}
        }
        if(Next==INDEX_NONE) break;
        const P S=Groups[Next].GetSize();
        const int32 Axis=S.X>S.Y?(S.X>S.Z?0:2):(S.Y>S.Z?1:2);
        const float Plane=Groups[Next].GetCenter()[Axis];
        const int32 Added=Groups.Add(FBox3f(ForceInit));
        Groups[Next]=FBox3f(ForceInit);
        for(auto& H:Islands)
        {
            if(H.Group!=Next) continue;
            const P C=H.Bounds.GetCenter();
            if(C[Axis]>Plane) H.Group=Added;
            Groups[H.Group]+=C;
        }
    }
    if(Groups.Num()==1) return;
    TArray<FPart> Split;
    Split.SetNum(Groups.Num());
    TArray<int32,TInlineAllocator<32>> Counts;
    Counts.Init(0,Groups.Num());
    for(const auto& H:Islands) Counts[H.Group]+=H.Count;
    for(int32 J=0;J<Groups.Num();++J) Split[J].Faces.Reserve(Counts[J]);
    for(int32 I=0;I<N;++I) Split[Islands[IslandId[I]].Group].Faces.Add(Faces[I]);
    Parts[Id]=MoveTemp(Split[0]);
    for(int32 J=1;J<Split.Num();++J) Parts.Add(MoveTemp(Split[J]));
}

using FRing=TArray<P,TInlineAllocator<24>>;
void CapRing(FRing& Loop,FPart& Low,FPart& High,const P N,float Eps)
{
    if(Loop.Num()<3) return;
    // Cut edges often cross an internal triangle diagonal. Removing only collinear
    // points prevents interior tessellation from multiplying with each subsequent cut.
    for(int32 I=Loop.Num()-1;I>=0 && Loop.Num()>3;--I)
    {
        const P A=Loop[(I+Loop.Num()-1)%Loop.Num()],B=Loop[I],C=Loop[(I+1)%Loop.Num()];
        const P Chord=C-A;
        if((B-A).Cross(Chord).SizeSquared()<=Eps*Eps*FMath::Max(.01f,Chord.SizeSquared()))
            Loop.RemoveAt(I,1,EAllowShrinking::No);
    }
    if(Loop.Num()>144) return;
    float Area=0;
    for(int32 I=1;I+1<Loop.Num();++I)
        Area+=(Loop[I]-Loop[0]).Cross(Loop[I+1]-Loop[0]).Dot(N);
    if(FMath::Abs(Area)<Eps*Eps) return;
    const float Sign=Area>=0.f?1.f:-1.f;
    const auto Turn=[&](P A,P B,P C){return (B-A).Cross(C-A).Dot(N)*Sign;};
    while(Loop.Num()>2)
    {
        bool bClipped=false;
        for(int32 I=0;I<Loop.Num();++I)
        {
            const int32 J=(I+1)%Loop.Num(),K=(I+2)%Loop.Num();
            const P A=Loop[I],B=Loop[J],C=Loop[K];
            if(Turn(A,B,C)<=Eps*Eps) continue;
            bool bFree=true;
            for(int32 L=0;L<Loop.Num();++L)
            {
                if(L==I || L==J || L==K) continue;
                const P D=Loop[L];
                if(Turn(A,B,D)>=0 && Turn(B,C,D)>=0 && Turn(C,A,D)>=0){bFree=false;break;}
            }
            if(!bFree) continue;
            // UE winding faces the opposite of cross(B-A,C-A).
            AddCut(Low,A,Sign>0?C:B,Sign>0?B:C,N);
            AddCut(High,A,Sign>0?B:C,Sign>0?C:B,-N);
            Loop.RemoveAt(J,1,EAllowShrinking::No);
            bClipped=true;
            break;
        }
        if(!bClipped) return;
    }
}

// Reconstruct each closed contour independently, so two separate islands in the
// same component do not get connected by a convex-hull face across an empty gap.
void Caps(TArray<FSegment>& Edges,FPart& Low,FPart& High,P N,float Eps)
{
    if(Edges.Num()<3 || Edges.Num()>1536) return;
    FRing Loop;
    while(Edges.Num()>=3)
    {
        const auto First=Edges.Pop(EAllowShrinking::No);
        Loop.Reset(); Loop.Add(First.A); Loop.Add(First.B);
        while(!Edges.IsEmpty() && Loop.Num()<=1024)
        {
            const P End=Loop.Last();
            const int32 J=Edges.IndexOfByPredicate([&](const FSegment& E){
                return E.A.Equals(End,Eps) || E.B.Equals(End,Eps);
            });
            if(J==INDEX_NONE) break;
            const FSegment S=Edges[J];
            Edges.RemoveAtSwap(J,1,EAllowShrinking::No);
            const P Next=S.A.Equals(End,Eps)?S.B:S.A;
            if(Next.Equals(Loop[0],Eps))
            {
                CapRing(Loop,Low,High,N,Eps);
                break;
            }
            Loop.Add(Next);
        }
    }
}

bool Cut(const FPart& In,FPart& Low,FPart& High,P N,float Plane,float Eps)
{
    TArray<FSegment> Edges;
    Edges.Reserve(24);
    Low.Faces.Reserve(In.Faces.Num()/2+12);
    High.Faces.Reserve(In.Faces.Num()/2+12);
    for(const auto& F:In.Faces)
    {
        float D[3];
        int32 Above=0;
        for(int32 I=0;I<3;++I)
        {
            D[I]=N.Dot(F.V[I].P)-Plane;
            Above+=int32(D[I]>=0);
        }
        if(!Above) { Low.Faces.Add(F);continue; }
        if(Above==3) { High.Faces.Add(F);continue; }
        FPoint Side[2][4];
        int32 Count[2]={};
        P Seam[2]; int32 SeamN=0;
        for(int32 I=0;I<3;++I)
        {
            const int32 J=(I+1)%3,A=int32(D[I]>=0),B=int32(D[J]>=0);
            Side[A][Count[A]++]=F.V[I];
            if(A!=B)
            {
                const FPoint V=Mix(F.V[I],F.V[J],FMath::Clamp(D[I]/(D[I]-D[J]),0.f,1.f));
                Side[0][Count[0]++]=V;
                Side[1][Count[1]++]=V;
                Seam[SeamN++]=V.P;
            }
        }
        for(int32 I=0;I<2;++I)
        for(int32 J=2;J<Count[I];++J)
        {
            const auto& V=Side[I];
            if((V[J-1].P-V[0].P).Cross(V[J].P-V[0].P).SizeSquared()<1.e-10f) continue;
            auto& Face=(I?High:Low).Faces.AddDefaulted_GetRef();
            Face.Slot=F.Slot;
            Face.V[0]=V[0];Face.V[1]=V[J-1];Face.V[2]=V[J];
        }
        if(SeamN==2 && !Seam[0].Equals(Seam[1],Eps)) Edges.Add({Seam[0],Seam[1]});
    }
    if(Low.Faces.IsEmpty() || High.Faces.IsEmpty()) return false;
    Caps(Edges,Low,High,N,Eps);
    Low.Update(); High.Update();
    return Low.Weight>.0001f && High.Weight>.0001f;
}

P SliceAxis(const FInput& In,const FPart& Part,int32 I,FRandomStream& R)
{
    const P Size=Part.Box.GetSize();
    const int32 Ax=Size.X>Size.Y?(Size.X>Size.Z?0:2):(Size.Y>Size.Z?1:2);
    P Chord=P::ZeroVector;
    Chord[Ax]=1.f;
    const P Jitter(R.VRand());
    const P Dir(In.Spec.Direction);
    P Axis;
    switch(In.Pattern)
    {
        case EBurstPattern::Splinter:
        {
            const P Grain(In.Grain);
            P Cross=Jitter-Grain*Grain.Dot(Jitter);
            if(I%5==4) Cross=Grain+Jitter*.18f;
            else Cross=Cross.GetSafeNormal()+Grain*R.FRandRange(-.11f,.11f);
            Axis=Cross;
            break;
        }
        case EBurstPattern::Shatter:
        case EBurstPattern::Pierce:
        {
            const P Ray=Part.Box.GetCenter()-P(In.Spec.Hit);
            const P Side=Dir.Cross(Ray).GetSafeNormal();
            const bool bSpoke=I<7 || I%3!=0;
            Axis=bSpoke?(Side+Jitter*(I<7?.38f:.70f)):Chord+Jitter*.69f;
            break;
        }
        case EBurstPattern::Lift: Axis=I%3==0?P::UpVector+Jitter*.3f:Chord+Jitter*.64f;break;
        default: Axis=Chord+Jitter*.87f;break;
    }
    if(FMath::Abs(Axis.Dot(Size))<.001f || Axis.IsNearlyZero()) Axis=Chord;
    return Axis.GetSafeNormal(1.e-10f,Chord);
}
}

void Divide(FInput& In,FRandomStream& R)
{
    auto& Parts=In.Parts;
    Parts.RemoveAll([](const FPart& Q){return Q.Faces.IsEmpty();});
    if(Parts.IsEmpty()) return;
    const float Scale=float(In.Spec.Width);
    const float Eps=FMath::Clamp(Scale*.000004f,.00005f,.025f);
    const int32 Cap=FMath::Max(1,In.MainLimit);
    const int32 Sources=Parts.Num();
    const int32 Extra=FMath::Max(0,Cap/2-Sources);
    int32 InputFaces=0;
    for(const auto& Part:Parts) InputFaces+=Part.Faces.Num();
    for(int32 Id=0;Id<Sources && Extra>0;++Id)
        SeparateIslands(Parts,Id,1+Extra*Parts[Id].Faces.Num()/FMath::Max(InputFaces,1),Scale);
    FBox3f Bounds(ForceInit);
    int32 Total=0;
    for(auto& Part:Parts)
    {
        Thicken(Part,Scale);
        Part.Update();
        Bounds+=Part.Box;
        Total+=Part.Faces.Num();
    }
    if(In.Grain.IsNearlyZero() || In.Grain.ContainsNaN())
    {
        const auto Size=Bounds.GetSize();
        In.Grain=Size.Z>=Size.Y && Size.Z>=Size.X?FVector::UpVector:Size.Y>Size.X?FVector::RightVector:FVector::ForwardVector;
    }
    // Preserve every surface when a prop has more components than the budget allows.
    while(Parts.Num()>Cap)
    {
        const FPart& Last=Parts.Last();
        int32 Id=0; float Best=MAX_flt;
        for(int32 J=0;J<Parts.Num()-1;++J)
        {
            const float D=(Parts[J].Box.GetCenter()-Last.Box.GetCenter()).SizeSquared();
            if(D<Best){Best=D;Id=J;}
        }
        Parts[Id].Faces.Append(Last.Faces);
        Parts[Id].Update();
        Parts.Pop(EAllowShrinking::No);
    }
    const int32 MaxTriangles=In.SourceLimit+Cap*(In.Spec.Tier==2?115:82);
    while(Parts.Num()<Cap && Total<MaxTriangles)
    {
        int32 BestIndex=INDEX_NONE;
        float Best=0;
        for(int32 I=0;I<Parts.Num();++I)
        {
            const auto& Part=Parts[I];
            if(Part.bEnd) continue;
            const float D=(Part.Box.GetCenter()-P(In.Spec.Hit)).Size()/FMath::Max(1.f,Scale);
            const float Near=(In.Pattern==EBurstPattern::Shatter || In.Pattern==EBurstPattern::Pierce)?5.5f:1.4f;
            const float W=Part.Weight*(1.+Near*FMath::Exp(-4.5f*D));
            if(W>Best) {Best=W; BestIndex=I;}
        }
        if(BestIndex<0) break;
        auto& Subject=Parts[BestIndex];
        bool bDone=false;
        for(int32 Try=0;Try<3 && !bDone;++Try)
        {
            const P N=SliceAxis(In,Subject,Parts.Num()+Try,R);
            float Lo=MAX_flt,Hi=-MAX_flt;
            for(const auto& F:Subject.Faces)
                for(const auto& V:F.V) {const float T=V.P.Dot(N); Lo=FMath::Min(Lo,T);Hi=FMath::Max(Hi,T);}
            if(Hi-Lo<FMath::Max(Eps*24,Scale*.007f)) continue;
            float U=R.FRandRange(.31f,.69f);
            if((In.Pattern==EBurstPattern::Shatter || In.Pattern==EBurstPattern::Pierce) && Parts.Num()<8)
            {
                const float At=(P(In.Spec.Hit).Dot(N)-Lo)/(Hi-Lo);
                U=FMath::Clamp(At+R.FRandRange(-.038f,.038f),.16f,.84f);
            }
            FPart Low,High;
            if(!Cut(Subject,Low,High,N,FMath::Lerp(Lo,Hi,U),Eps)) continue;
            const int32 After=Total-Subject.Faces.Num()+Low.Faces.Num()+High.Faces.Num();
            if(After>MaxTriangles) break;
            Total=After;
            Subject=MoveTemp(Low);
            Parts.Add(MoveTemp(High));
            bDone=true;
        }
        if(!bDone) Subject.bEnd=true;
    }
}
}
