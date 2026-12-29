#include "LabArt.h"
#include "ProceduralMeshComponent.h"

namespace LabArt
{
namespace
{
using V = FVector;
using C = FLinearColor;
const V X(1,0,0),Y(0,1,0),Z(0,0,1);

C Ink(int32 RGB, float Power=1.f)
{
    C P=FLinearColor::FromSRGBColor(FColor((RGB>>16)&255,(RGB>>8)&255,RGB&255));
    P*=Power;
    P.A=1;
    return P;
}

const C Navy=Ink(0x102332), Dark=Ink(0x0a1621), Iron=Ink(0x284852), Steel=Ink(0x4d6c71);
const C Gold=Ink(0xd69b50), Pale=Ink(0xffe1a0,1.30f), Bronze=Ink(0x855236);
const C Oak=Ink(0x653626), Cedar=Ink(0x9b5231), Teal=Ink(0x17616a);
const C Lamp=Ink(0xffb951,3.0f), Warm=Ink(0xffdeb0,3.9f);

struct FPaint
{
    FProcMeshSection M;
    FPaint() {M.ProcVertexBuffer.Reserve(5000);M.ProcIndexBuffer.Reserve(8200);}
    int32 Add(V P,C Tint)
    {
        const int32 K=M.ProcVertexBuffer.AddDefaulted();
        auto& Vertex=M.ProcVertexBuffer[K];
        Vertex.Position=P;
        const float Peak=FMath::Clamp(Tint.GetMax(),1.f,7.f);
        Tint/=Peak;
        Tint.A=(Peak-1.f)/6.f;
        Vertex.Color=Tint.ToFColor(false);
        M.SectionLocalBox+=P;
        return K;
    }
    void Tri(int32 A,int32 B,int32 D)
    {
        M.ProcIndexBuffer.Add(A); M.ProcIndexBuffer.Add(B); M.ProcIndexBuffer.Add(D);
    }
    void Triangle(V A,V B,V D,C Tint)
    {
        const int32 I=Add(A,Tint); Add(B,Tint); Add(D,Tint); Tri(I,I+1,I+2);
    }
    void Grad(V A,V B,V D,V E,C Start,C End)
    {
        const int32 I=Add(A,Start); Add(B,Start); Add(D,End); Add(E,End);
        Tri(I,I+1,I+2); Tri(I,I+2,I+3);
    }
    void Face(V A,V B,V D,V E,C Tint){ Grad(A,B,D,E,Tint,Tint); }
    void Panel(double Depth,double U,double W,double Bottom,double Top,C Lo,C Hi)
    {
        Grad({Depth,U,Bottom},{Depth,W,Bottom},{Depth,W,Top},{Depth,U,Top},Lo,Hi);
    }
    void Box(V O,V Size,C Tint)
    {
        V A=X*(Size.X*.5), B=Y*(Size.Y*.5), D=Z*(Size.Z*.5);
        Face(O-A-B+D,O+A-B+D,O+A+B+D,O-A+B+D,Tint*1.32f);
        Face(O-A-B-D,O+A-B-D,O+A+B-D,O-A+B-D,Tint*.26f);
        Grad(O-A-B-D,O-A+B-D,O-A+B+D,O-A-B+D,Tint*.56f,Tint);
        Face(O+A-B-D,O+A+B-D,O+A+B+D,O+A-B+D,Tint*.42f);
        Face(O-A-B-D,O+A-B-D,O+A-B+D,O-A-B+D,Tint*1.12f);
        Face(O-A+B-D,O+A+B-D,O+A+B+D,O-A+B+D,Tint*.48f);
    }
    void Beam(V A,V B,double R,C Tint,int32 Count=7,double To=-1,bool bLids=false)
    {
        V Axis=(B-A).GetSafeNormal(), Right,Up;
        Axis.FindBestAxisVectors(Right,Up);
        if(To<0.) To=R;
        for (int32 I=0; I<Count; ++I)
        {
            const double U=I*UE_TWO_PI/Count, W=(I+1)*UE_TWO_PI/Count;
            const V P=Right*FMath::Cos(U)+Up*FMath::Sin(U);
            const V Q=Right*FMath::Cos(W)+Up*FMath::Sin(W);
            const float Bright=.36f+float(FMath::Max(0.,(P+Q).Dot(V(-.18,-.36,.44))));
            Face(A+P*R,A+Q*R,B+Q*To,B+P*To,Tint*Bright);
            if (bLids)
            {
                Triangle(A,A+P*R,A+Q*R,Tint*.84f);
                Triangle(B,B+P*To,B+Q*To,Tint*1.12f);
            }
        }
    }
    void Arc(V O,V U,V W,double R,double Thick,C Tint,int32 Count=64,double From=0,double To=UE_TWO_PI)
    {
        for(int32 I=0; I<Count; ++I)
        {
            const double A=FMath::Lerp(From,To,double(I)/Count), B=FMath::Lerp(From,To,double(I+1)/Count);
            const V P=U*FMath::Cos(A)+W*FMath::Sin(A), Q=U*FMath::Cos(B)+W*FMath::Sin(B);
            Face(O+P*R,O+Q*R,O+Q*(R+Thick),O+P*(R+Thick),Tint);
        }
    }
    void Disk(V O,V U,V W,C Center,C Rim,int32 Count=48)
    {
        const int32 Id=Add(O,Center);
        for(int32 I=0;I<Count;++I)
        {
            const double A=I*UE_TWO_PI/Count;
            Add(O+U*FMath::Cos(A)+W*FMath::Sin(A),Rim);
            Tri(Id,Id+1+I,Id+1+(I+1)%Count);
        }
    }
    void Apply(UProceduralMeshComponent* Mesh) {Mesh->SetProcMeshSection(0,M);}
};

void Outside(FPaint& B)
{
    FRandomStream R(18291);
    B.Panel(1920,-4600,4600,-1300,54,Ink(0xe49059),Ink(0xe8a259));
    B.Panel(1920,-4600,4600,54,291,Ink(0xfdb36a),Ink(0xb8684c));
    B.Panel(1920,-4600,4600,291,586,Ink(0xb8684c),Ink(0x263a54));
    B.Panel(1920,-4600,4600,586,2300,Ink(0x263a54),Ink(0x101f31));
    const V Sun(1730,-449,248);
    B.Disk(Sun,Y*108,Z*108,Ink(0xffebaf,4.2f),Ink(0xffca72,2.7f));
    for(int32 I=0;I<46;++I)
    {
        const V P(1590,R.FRandRange(-1570,1510),R.FRandRange(80,396));
        const double W=R.FRandRange(40,289), H=R.FRandRange(1,12);
        B.Grad(P-Y*W,P+Y*W,P+Y*W*.4+Z*H,P-Y*W*.68+Z*H,Ink(0xf0a266),Ink(0xea8d56));
    }
    const C Bands[]={Ink(0x995546),Ink(0x70434a),Ink(0x4c3c4b),Ink(0x283343),Ink(0x142736)};
    const C Mist[]={Ink(0xe58d60),Ink(0xb97159),Ink(0x805256),Ink(0x4b414b),Ink(0x223343)};
    for (int32 K=0; K<5; ++K)
    {
        const double Depth=1450.-K*206.;
        V Old;
        double Drift=0;
        for (int32 J=-128; J<129; ++J)
        {
            const double U=J*17.;
            Drift=Drift*.66+R.FRandRange(-21,21);
            const double H=123.-K*21+FMath::Sin(U*.007+K*3.5)*56+FMath::Sin(U*.014+K*.79)*22+Drift;
            const V Now(Depth,U,H);
            if (J>-128)
            {
                B.Grad(Old,Now,Now-Z*220,Old-Z*220,Bands[K],Mist[K]);
                B.Face(Old-Z*220,Now-Z*220,Now-Z*990,Old-Z*990,Mist[K]);
                if (K>=3 && R.FRand()<.84f)
                {
                    const V P=Now-X*2-Z*5;
                    const double Tree=R.FRandRange(7.f,39.f);
                    B.Triangle(P-Y*6,P+Y*6,P+Z*Tree,Bands[K]);
                    B.Triangle(P+Z*Tree*.32-Y*5,P+Z*Tree*.32+Y*5,P+Z*Tree*1.12,Bands[K]);
                }
            }
            Old=Now;
        }
    }
    // Layered silhouettes of distant watchtowers and a flock above the ridge.
    for(int32 I=0; I<3; ++I)
    {
        const V O(891.,-398.+I*97.,7.);
        const int32 Floors=I==0?4:2;
        for(int32 K=0;K<Floors;++K)
        {
            const V P=O+Z*(51*K);
            const double W=27.-K*3.;
            B.Panel(P.X,P.Y-W,P.Y+W,P.Z,P.Z+43,Bands[2],Bands[2]);
            B.Face(P-X+Z*40-Y*(W+19),P-X+Z*40+Y*(W+19),P-X+Z*55+Y*8,P-X+Z*55-Y*8,Bands[2]);
            for(int32 D : {-1,1}) B.Triangle(P-X+Z*40+Y*(D*W),P-X+Z*40+Y*(D*(W+19)),P-X+Z*52+Y*(D*(W+25)),Bands[2]);
        }
        B.Triangle(O+Z*(51*Floors)-Y*5,O+Z*(51*Floors)+Y*5,O+Z*(51*Floors+34),Bands[2]);
    }
    for(int32 K=0;K<13;++K)
    {
        const V O(1010.,156.+K*21.,266.+FMath::Sin(K*.4)*27.+R.FRandRange(-12.f,12.f));
        const double W=R.FRandRange(5,14);
        for (int32 D : {-1,1}) B.Triangle(O,O+Y*(W*D)+Z*6,O+Y*(W*D*.3)+Z*4,Bands[3]);
    }
}

void Lantern(FPaint& B,V O,double S)
{
    B.Beam(O+Z*22*S,O+Z*195*S,1.2*S,Bronze);
    B.Beam(O-Z*30*S,O+Z*30*S,11*S,Iron,10,11*S,true);
    for (int32 D : {-1,1})
    {
        const V P=O+Z*(26*S*D);
        B.Beam(P,P+Z*(6*S*D),16*S,Bronze,10,9*S,true);
        B.Beam(P,P-Z*(1.8*S*D),16*S,Gold,10);
    }
    B.Beam(O-Z*24*S,O+Z*24*S,12*S,Lamp,10);
    for(int32 K=0;K<8;++K)
    {
        const double A=K*UE_TWO_PI/8;
        const V P=O+(X*FMath::Cos(A)+Y*FMath::Sin(A))*(12.5*S);
        B.Beam(P-Z*25*S,P+Z*25*S,.62*S,Bronze,4);
    }
    B.Beam(O-Z*32*S,O-Z*41*S,1.1*S,Gold,7,2.6*S);
    B.Beam(O-Z*41*S,O-Z*54*S,1.6*S,Cedar,7,3.2*S);
}

void Bamboo(FPaint& B,V Base,int32 Sign)
{
    FRandomStream R(315+Sign);
    for(int32 K=0;K<6;++K)
    {
        V P=Base+Y*(Sign*R.FRandRange(-23,26))+X*R.FRandRange(-33,31);
        const double Tilt=R.FRandRange(-12,10);
        C Leaf=K%2?Ink(0x254e4a):Ink(0x122f32);
        for(int32 J=0;J<6;++J)
        {
            const V Q=P+Z*R.FRandRange(25,55)+Y*Tilt;
            B.Beam(P,Q,2.9,Leaf,6,2.35);
            B.Beam(Q-Z*2,Q,3.22,Iron,6);
            if (J>=1)
            {
                const int32 Side=R.FRand()<.47f?1:-1;
                const V End=P+Z*29+Y*(Side*R.FRandRange(19,50));
                B.Beam(P,End,.89,Leaf,4,.32);
                for(int32 L=0;L<6;++L)
                {
                    const V Root=FMath::Lerp(P,End,R.FRandRange(.35f,1.f));
                    const V Dir=V(R.FRandRange(-12,12),Side*R.FRandRange(-15,37),R.FRandRange(-41,32));
                    const V Ridge=Root+Dir*.43+Z*6;
                    B.Triangle(Root,Ridge-Y*4,Root+Dir,Leaf*1.5f);
                    B.Triangle(Root,Ridge+Y*4,Root+Dir,Leaf);
                }
            }
            P=Q;
        }
    }
}
}

void BuildRoom(UProceduralMeshComponent* Mesh)
{
    FPaint B;
    Outside(B);
    const V O(315,35,72);
    B.Arc(O,Y,Z,276,1570,Navy,112);
    B.Arc(O-X*1.9,Y,Z,267,14,Dark,112);
    B.Arc(O-X*2.2,Y,Z,267,2.3,Gold,112);
    B.Arc(O-X*2.3,Y,Z,276,1.4,Bronze,112);
    B.Arc(O-X*2.4,Y,Z,309,1.7,Bronze,112);
    B.Arc(O-X*2.5,Y,Z,322,4.,Iron,112);
    B.Arc(O-X*2.6,Y,Z,371,1.3,Bronze,112);
    for(int32 I=0;I<72;++I)
    {
        const double A=UE_TWO_PI*I/72;
        const V D=Y*FMath::Cos(A)+Z*FMath::Sin(A);
        B.Beam(O-X*3+D*286,O-X*3+D*(I%4==0?302:295),I%4==0?1.8:.9,Bronze,4);
    }
    for(int32 K : {-1,1})
    {
        const double D=K*251.;
        B.Box({140,D,-36},{90,48,91},Iron);
        B.Box({140,D,9},{100,54,7},Bronze);
        B.Box({138,D,14},{95,51,4},Navy);
        for(int32 I : {-1,1})
        {
            V P(140,D+I*13,14);
            B.Box(P+Z*184,{28,17,368},K==1?Iron:Navy);
            B.Box(P-X*14.3+Z*184,{1.25,1.35,368},Bronze);
        }
        for(int32 J=0;J<9;++J)
        {
            const V P(170,(246+J*18.)*K,148);
            B.Box(P,{11,6,389},J%3==0?Iron:Dark);
            B.Box(P-X*6,{1,.85,389},Bronze);
        }
        Lantern(B,V(80.,K*183.+10.,148.+K*16.),.82);
        Lantern(B,V(185.,K*193.+30.,88.-K*11.),.52);
        Bamboo(B,V(102,K*237.+23.,-31),K);
    }
    B.Box({295,0,-25},{19,995,60},Dark);
    B.Box({285,0,7},{29,995,6},Iron);
    B.Box({275,0,10},{12,995,1.3},Gold);
    B.Box({271,0,26},{9,995,3},Navy);
    for(int32 I=-12;I<=12;++I) B.Box({271,42.*I,17.},{5,4,21},Iron);
    // Polished circular inlay on a broad, matte catch table.
    B.Box({-117,0,-14},{602,1200,27},Ink(0x152a36));
    B.Disk({-20,0,-.38},X*281,Y*370,Ink(0x365058),Ink(0x172732),112);
    for(double R : {81.,108.,112.,163.,191.,222.})
        B.Arc(V(0,0,-.29),X,Y,R,R==108.?1.65:.81,(R==108. || R==191.)?Bronze:Steel,96);
    for(int32 I=0;I<96;++I)
    {
        const double A=I*UE_TWO_PI/96.;
        const V P=X*FMath::Cos(A)+Y*FMath::Sin(A), T=P.Cross(Z);
        const V Center=P*113.-Z*.25;
        const V End=Center+P*(I%4==0?9.:4.);
        B.Face(Center-T*.45,Center+T*.45,End+T*.45,End-T*.45,I%4==0?Gold:Steel);
    }
    B.Apply(Mesh);
}

void BuildFrame(UProceduralMeshComponent* Mesh)
{
    FPaint B;
    B.Disk(V(12,2,-.13),X*43,Y*154,Dark,Ink(0x223640));
    for(int32 Side : {-1,1})
    {
        const double A=Side*94.;
        B.Box({0,A,88},{13,12,170},Oak);
        B.Box({-6.75,A,88},{1.7,9,155},Cedar);
        B.Box({-7.35,A+Side*3.5,88},{1,.85,159},Gold);
        B.Box({-7.6,A-Side*3.25,88},{1,1.3,157},Bronze);
        B.Box({0,A-Side*5.4,87},{7,1.25,150},Steel);
        B.Box({0,A,3.7},{40,25,7.4},Iron);
        B.Box({0,A,1.8},{43,26,1.8},Bronze);
        B.Box({0,A,10},{18,18,6},Bronze);
        for (double H : {14.,160.})
        {
            B.Box({-7.5,A,H},{4,14,16},Iron);
            B.Box({-9.75,A,H},{1.1,12,1.55},Gold);
            B.Beam({-9.2,A,H+3.8},{-11.2,A,H+3.8},1.66,Gold,8,1.42,true);
        }
    }
    for (double H : {9.,165.})
    {
        B.Box({0,0,H},{14,203,10},Oak);
        B.Box({-6.3,0,H},{3,177,6.8},Cedar);
        B.Box({-7.96,0,H-2.95},{.88,178,.9},Gold);
        B.Box({0,0,H+5.2},{14,205,1.8},Bronze);
        B.Box({-7.4,0,H+2.6},{1.4,176,.82},Bronze);
    }
    B.Apply(Mesh);
}

void BuildStand(UProceduralMeshComponent* Mesh)
{
    FPaint B;
    B.Disk(V(0,0,-.11),X*75,Y*75,Ink(0x395258),Ink(0x253b43));
    B.Arc(V(0,0,-.07),X,Y,57,1.4,Bronze);
    B.Arc(V(0,0,-.05),X,Y,61,.42,Gold);
    B.Apply(Mesh);
}

void BuildShade(UProceduralMeshComponent* Mesh,bool bVase)
{
    FPaint B;
    if(bVase)
    {
        B.Disk(V(14,9,-.03),X*48,Y*39,Dark,Ink(0x304750));
        B.Disk(V(3,2,-.01),X*32,Y*28,Ink(0x040b11),Ink(0x12252d));
    }
    else B.Disk(V(8,0,-.023),X*12,Y*100,Dark,Navy);
    B.Apply(Mesh);
}

void BuildHammer(UProceduralMeshComponent* Mesh)
{
    FPaint B;
    // Local +X strikes the pane; the face centre is the animation pivot.
    const V Head(-22,0,0), Grip(0,0,-1);
    B.Beam(Head+Z*6,Head+Grip*376,3.2,Cedar,12,3.85,true);
    B.Beam(Head-Z*7,Head-Z*27,4.8,Bronze,12,3.4,true);
    for(int32 I=0;I<4;++I)
        B.Beam(Head-Z*(11.+I*4.),Head-Z*(12.4+I*4.),4.98-I*.26,Gold,12);
    B.Beam(Head-Z*67,Head-Z*376,4.22,Navy,12,4.91,true);
    for (int32 I=0;I<44;++I)
        B.Beam(Head-Z*(68.+I*6.4),Head-Z*(70.+I*6.4),4.48+I*.015,Iron,12);
    B.Beam(Head-Z*372,Head-Z*376,5.5,Bronze,12,5.,true);
    B.Box(Head,{24,17,19},Iron);
    B.Box(Head-Z*8.8,{27,18,1.55},Steel);
    B.Box(Head+Z*8.8,{27,18,1.55},Steel);
    for (int32 D : {-1,1})
    {
        V A=Head+X*(D*11.);
        B.Beam(A,A+X*(D*7.),10.5,Steel,8,8.9,true);
        B.Beam(A+X*D,A+X*(D*3.),10.85,Gold,8,10.4,true);
        B.Beam(A+X*(D*6.5),A+X*(D*10.),10.66,Iron,8,10.66,true);
        B.Beam(A+X*(D*10.),A+X*(D*11.),10.66,Ink(0xa4b5ba),8,9.76,true);
        B.Beam(Head+Y*(D*8.5),Head+Y*(D*9.5),5.,Gold,8,4.8,true);
        B.Beam(Head+Y*(D*9.52),Head+Y*(D*10.2),3.75,Dark,8,3.22,true);
    }
    B.Apply(Mesh);
}

void BuildRound(UProceduralMeshComponent* Mesh)
{
    FPaint B;
    B.Beam(-X*9.,-X*2.,1.32,Gold,10,1.32,true);
    B.Beam(-X*2.,V::ZeroVector,1.32,Warm,10,.15,true);
    B.Beam(-X*8.,-X*95.,.92,Ink(0xffb238,5.8f),6,.04);
    B.Apply(Mesh);
}
}
