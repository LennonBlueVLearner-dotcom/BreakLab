#include "LabMode.h"
#include "BurstLiteBudget.h"
#include "CanvasItem.h"
#include "Engine/Canvas.h"
#include "Engine/Engine.h"
#include "Engine/Font.h"
#include "Engine/World.h"

namespace
{
using P=FVector2D;
using C=FLinearColor;
C Color(int32 RGB,float A=1.f)
{
    C Result=FLinearColor::FromSRGBColor(FColor((RGB>>16)&255,(RGB>>8)&255,RGB&255));
    Result.A=A;
    return Result;
}
const C Text=Color(0xf3f2dd), Sand=Color(0xffce79), Aqua=Color(0x8ce8dc);
const C Muted=Color(0xb6cbd0), Back=Color(0x0a1922,.90f), Dim=Color(0x42616c,.73f);
const C Key=Color(0x263e47,.96f), Edge=Color(0x74acae,.5f);

struct FPen
{
    UCanvas* Canvas;
    double S;
    TArray<FCanvasUVTri> Shapes;
    FPen(UCanvas* In,double Scale) : Canvas(In), S(Scale) {Shapes.Reserve(384);}
    ~FPen() {Flush();}
    void Flush()
    {
        if (!Shapes.IsEmpty()) {Canvas->K2_DrawTriangle(nullptr,Shapes); Shapes.Reset();}
    }
    void Tri(P A,P B,P D,C Tint)
    {
        FCanvasUVTri T{};
        T.V0_Pos=A*S; T.V1_Pos=B*S; T.V2_Pos=D*S;
        T.V0_Color=T.V1_Color=T.V2_Color=Tint;
        Shapes.Add(T);
    }
    void Box(double U,double V,double W,double H,C Tint)
    {
        Tri({U,V},{U+W,V},{U+W,V+H},Tint);
        Tri({U,V},{U+W,V+H},{U,V+H},Tint);
    }
    void Stroke(P A,P B,double Width,C Tint)
    {
        const P Dir=(B-A).GetSafeNormal();
        const P D=P(-Dir.Y,Dir.X)*(.5*Width);
        Tri(A+D,A-D,B+D,Tint);Tri(A-D,B-D,B+D,Tint);
    }
    void Circle(P O,double R,C Tint,int32 Count=20)
    {
        for(int32 I=0;I<Count;++I)
        {
            double A=UE_TWO_PI*I/Count,B=UE_TWO_PI*(I+1)/Count;
            Tri(O,O+P(FMath::Cos(A),FMath::Sin(A))*R,O+P(FMath::Cos(B),FMath::Sin(B))*R,Tint);
        }
    }
    void Panel(double U,double V,double W,double H,double T,C Tint)
    {
        Box(U+T,V,W-2*T,H,Tint);
        Box(U,V+T,T,H-2*T,Tint);
        Box(U+W-T,V+T,T,H-2*T,Tint);
        for(int32 K=0;K<4;++K)
        {
            const P Corner(U+(K==0 || K==3?W-T:T),V+(K<2?H-T:T));
            for(int32 I=0;I<5;++I)
            {
                const double A=(K+.2*I)*UE_HALF_PI, B=A+.2*UE_HALF_PI;
                Tri(Corner,Corner+P(FMath::Cos(A),FMath::Sin(A))*T,Corner+P(FMath::Cos(B),FMath::Sin(B))*T,Tint);
            }
        }
    }
    void Write(double X,double Y,const FString& Value,double FontSize,C Tint,bool bCenter=false,bool bBold=false)
    {
        if(Value.IsEmpty()) return;
        Flush();
        FSlateFontInfo Font=GEngine->GetMediumFont()->GetLegacySlateFontInfo();
        Font.Size=FMath::Max(8.f,FMath::RoundToFloat(float(FontSize*S*.75)));
        if (bBold) Font.TypefaceFontName=TEXT("Bold");
        FCanvasTextItem Item(P(FMath::RoundToDouble(X*S),FMath::RoundToDouble(Y*S)),FText::FromString(Value),Font,Tint);
        Item.bCentreX=bCenter; Item.bCentreY=true;
        Canvas->DrawItem(Item);
    }
    void KeyCap(double X,double Y,const FString& Code,double Width=29)
    {
        Panel(X-Width*.5,Y-13,Width,26,5,Key);
        Write(X,Y-1,Code,15,Text,true,true);
    }
};
}

void ALabHUD::DrawHUD()
{
    Super::DrawHUD();
    if (ALabMode* M=GetWorld()->GetAuthGameMode<ALabMode>()) M->Draw(Canvas);
}

void ALabMode::Draw(UCanvas* Canvas)
{
    const bool bCaption=Job==TEXT("ObjectMovie") && FrameNo>=18 && FrameNo<618;
    if (!Canvas || !bReady || (!bShowUI && !bCaption) || !Canvas->SizeX || !Canvas->SizeY) return;
    UIMult=FMath::Min(Canvas->SizeX/1600.f,Canvas->SizeY/900.f);
    ViewW=Canvas->SizeX/UIMult; ViewH=Canvas->SizeY/UIMult;
    FPen UI(Canvas,UIMult);
    const double W=ViewW,H=ViewH,Mid=W*.5;
    const FString Names[]={TEXT("封印木箱"),TEXT("镶金玉环"),TEXT("朱红灯笼"),TEXT("组合摆件")};
    const FString Types[]={TEXT("径向爆散"),TEXT("脆性炸裂"),TEXT("定向贯穿"),TEXT("顺纹劈裂"),TEXT("上升消散")};
    if(bCaption)
    {
        const int32 I=FrameNo-18,J=I%100;
        const float A=1.f-FMath::SmoothStep(84.f,98.f,float(J));
        auto Fade=[A](C Value){Value.A*=A;return Value;};
        const C Accent=Fade(Style==1 || Style==4?Aqua:Sand);
        UI.Panel(44,42,284,94,10,Fade(Back));
        UI.Write(83,85,FString::Printf(TEXT("%02d"),I/100+1),32,Accent,true,true);
        UI.Box(120,61,1,53,Fade(Edge));
        UI.Write(141,70,Types[Style],26,Fade(Text),false,true);
        UI.Write(142,106,Names[Model]+(bOriginal?TEXT("  ·  原材质"):TEXT("  ·  GPU")),18,Fade(Muted));
        UI.Box(58,132,255.*(J+1)/100.,2.,Accent);
        return;
    }
    const C Active=Mode==0 || Mode==3 ? Aqua : Sand;
    const FString Titles[]={TEXT("锤击玻璃"),TEXT("子弹击瓷"),TEXT("压力测试"),TEXT("通用物件")};
    const FString Tiers[]={TEXT("精简"),TEXT("标准"),TEXT("特写")};
    const bool bActive=SubjectState()==EBurstState::Flying;
    const FBurstCounters Counters=Budget->GetCounters();
    const FBurstLimits Limits=Budget->GetLimits();

    UI.Panel(30,26,287,62,12,Back);
    UI.Tri({48,60},{65,36},{62,57},Active);
    UI.Tri({49,65},{63,60},{75,76},Text);
    UI.Tri({66,57},{71,39},{85,51},Active);
    UI.Tri({68,61},{86,55},{79,75},Color(0x528f92));
    UI.Write(98,55,TEXT("余震"),27,Text,false,true);
    UI.Box(168,44,1,25,Edge);
    UI.Write(184,55,TEXT("破碎试验场"),19,Muted);
    UI.Panel(Mid-324,26,648,62,12,Back);
    for(int32 I=0;I<4;++I)
    {
        const double At=Mid+(I-1.5)*162.;
        const bool Chosen=Mode==I;
        if (Chosen) UI.Panel(At-75,32,150,50,8,Mode==0 || Mode==3?Color(0x204a4f):Color(0x533b26));
        UI.KeyCap(At-49,57,FString::FromInt(I+1),25);
        UI.Write(At+14,55,Titles[I],19,Chosen?Active:Muted,true);
        if (Chosen) UI.Box(At-41,82,82,2.7,Active);
    }
    UI.Panel(W-239,26,209,62,12,Back);
    UI.KeyCap(W-207,57,TEXT("Q"));
    UI.Write(W-179,55,Tiers[int32(Tier)],19,Text);
    UI.Box(W-127,43,1,27,Edge);
    UI.Write(W-113,56,FString::Printf(TEXT("%.1f×"),Strength),22,Active,false,true);
    if(Mode==3)
    {
        const FString Forms[]={TEXT("静态网格"),TEXT("静态网格"),TEXT("程序化网格"),TEXT("多组件")};
        UI.Panel(30,106,258,302,12,Back);
        UI.KeyCap(63,133,TEXT("E"));
        UI.Write(93,132,TEXT("爆裂方式"),18,Text);
        for(int32 I=0;I<5;++I)
        {
            const double Y=182.+I*48.;
            const bool bSelected=Style==I;
            if(bSelected) UI.Panel(41,Y-21,235,42,7,Color(0x214a4d));
            UI.Write(55,Y,FString::Printf(TEXT("%02d"),I+1),16,bSelected?Aqua:Dim);
            UI.Write(103,Y,Types[I],19,bSelected?Aqua:Muted);
            if(bSelected) UI.Circle(P(252,Y),4,Aqua);
        }
        const double L=W-289;
        UI.Panel(L,106,259,133,12,Back);
        UI.KeyCap(L+31,136,TEXT("Z"));
        UI.Write(L+60,134,Names[Model],19,Text);
        UI.Write(L+157,134,Forms[Model],15,Muted);
        UI.Box(L+17,169,225,1,Dim);
        UI.KeyCap(L+31,202,TEXT("M"));
        UI.Write(L+60,201,bOriginal?TEXT("保留原材质"):TEXT("GPU 碎片着色"),18,Aqua);
        if(bLaunched && Lead>=0)
        {
            const FString Readout=ObjectReport.bUsedProxy?TEXT("近似形状"):
                ObjectReport.bSimplified?TEXT("简化网格"):ObjectReport.OriginalMaterialSections?TEXT("原材质"):TEXT("原网格");
            UI.Panel(L,250,259,82,12,Back);
            UI.Write(L+20,276,Readout,17,Sand);
            UI.Write(L+130,276,FString::Printf(TEXT("%d 个部件"),ObjectReport.AffectedComponents),16,Muted);
            UI.Write(L+20,306,ObjectReport.bBuilding?FString(TEXT("切割中")):FString::Printf(TEXT("%d 主碎片    %d 细屑"),Report.ShellPieces,Report.Chips),17,Text);
        }
    }
    if (Mode==2 || bStats)
    {
        const double L=30, Top=Mode==3?425:106;
        const double Bottom=Mode==2?305:269;
        UI.Panel(L,Top,291,Bottom,12,Back);
        UI.Circle(P(L+23,Top+27),4,Active);
        UI.Write(L+38,Top+26,Mode==2?TEXT("并发压力  /  12 件"):TEXT("本次破碎"),18,Text);
        const auto Row=[&](int32 J,const FString& Label,const FString& Value,C Tint)
        {
            const double V=Top+65+J*33;
            UI.Write(L+20,V,Label,16,Muted);
            UI.Write(L+211,V,Value,17,Tint,true,true);
        };
        if(Mode==2)
        {
            Row(0,TEXT("已击碎 / 有特效"),FString::Printf(TEXT("%d  /  %d"),Considered,Played),Text);
            Row(1,TEXT("降档 / 跳过"),FString::Printf(TEXT("%d  /  %d"),Reduced,Considered-Played),Sand);
        }
        else
        {
            Row(0,TEXT("主碎片 / 细屑"),FString::Printf(TEXT("%d  /  %d"),Report.ShellPieces,Report.Chips),Text);
            Row(1,TEXT("三角形 / 批次"),FString::Printf(TEXT("%d  /  %d"),Report.Triangles,Report.Sections),Text);
        }
        Row(2,TEXT("活动物件"),FString::Printf(TEXT("%d  /  %d"),Counters.ActiveBursts,Limits.MaxBursts),Active);
        Row(3,TEXT("占用碎片"),FString::Printf(TEXT("%d  /  %d"),Counters.ActivePieces,Limits.MaxPieces),Active);
        Row(4,Mode==2?TEXT("批次生成峰值"):TEXT("命中生成耗时"),FString::Printf(TEXT("%.3f ms"),LastBuildMs),Text);
        Row(5,TEXT("整帧时间"),FString::Printf(TEXT("%.2f ms"),FrameMS),Text);
        if(Mode==2) Row(6,TEXT("单帧新特效上限"),FString::FromInt(Limits.MaxStartsPerFrame),Sand);
    }
    if (bStats)
    {
        const double X=W-289;
        const double Top=Mode==3?350:106;
        UI.Panel(X,Top,259,277,12,Back);
        const FString Lines[]={TEXT("滚轮       调整冲击强度"), TEXT("左右键    逐帧检查"),TEXT("上下键    改变俯仰"),TEXT("W           恢复视角"),
            TEXT("K            冲击震动"),TEXT("L             循环重放"),TEXT("H            隐藏界面"),TEXT("Esc         退出试玩")};
        for(int32 I=0;I<8;++I) UI.Write(X+20,Top+24+I*32,Lines[I],16,Muted);
    }
    if (WarningTime>0 || bLoop || bHolding)
    {
        const FString Msg=WarningTime>0?Warning : (bHolding?TEXT("已暂停   ·   P 继续"):TEXT("循环重放   ·   L 关闭"));
        UI.Panel(Mid-177,H-180,354,43,9,Back);
        UI.Write(Mid,H-160,Msg,18,Text,true);
    }
    if (bHover && !bLaunched && MouseY>100 && MouseY<H-128 && Job.IsEmpty())
    {
        const P AimPos(MouseX,MouseY);
        for (int32 I=0;I<4;++I)
        {
            P D(FMath::Cos(I*UE_HALF_PI),FMath::Sin(I*UE_HALF_PI));
            UI.Stroke(AimPos+D*9,AimPos+D*16,2,Text);
        }
        UI.Circle(AimPos,2.1,Sand);
    }
    UI.Panel(Mid-602,H-124,1204,104,15,Back);
    const double Y=H-95;
    const double T=FMath::Max(0.f,Age());
    if (!bHolding && bLaunched && (bActive || Lead<0 || (Mode==2 && T<3.1)))
    {
        UI.Box(Mid-573,Y-8,5,17,Active);UI.Box(Mid-563,Y-8,5,17,Active);
    }
    else UI.Tri(P(Mid-573,Y-10),P(Mid-573,Y+10),P(Mid-557,Y),Active);
    UI.Write(Mid-515,Y-1,FString::Printf(TEXT("%.2f s"),Mode==2?FMath::Min(T,3.1):T),17,Text,true,true);
    const double Fraction=FMath::Clamp(T/(Mode==2?3.1:double(Duration())),0.,1.);
    const double Left=Mid-461, Knob=Left+Fraction*922;
    UI.Box(Left,Y-2,922,4,Dim);
    UI.Box(Left,Y-2,922*Fraction,4,Active);
    for(int32 I=1;I<21;++I) UI.Box(Left+922.*I/21.,Y-3,1,6,Color(0xa9c8ca,.45f));
    UI.Circle(P(Knob,Y),6.5,Active);
    UI.Write(Mid+525,Y-1,bSlow?TEXT("0.2×  慢放"):TEXT("1×  常速"),18,Active,true,true);

    const double Y2=H-51;
    const auto Hint=[&](double U,const FString& Code,const FString& Desc,double KeyWidth=29.)
    {
        UI.KeyCap(Mid+U,Y2,Code,KeyWidth);
        UI.Write(Mid+U+KeyWidth*.5+9,Y2-1,Desc,17,Text);
    };
    Hint(-546,Mode==2?TEXT("空格"):TEXT("左键"),Mode==2?TEXT("连续击碎"):TEXT("指定落点"),52);
    Hint(-387,Mode==2?TEXT("F"):TEXT("空格"),Mode==2?TEXT("同时击碎"):TEXT("中心冲击"),Mode==2?29:52);
    Hint(-243,TEXT("R"),TEXT("复原"));
    Hint(-137,TEXT("S"),TEXT("慢放"));
    Hint(-33,TEXT("P"),bHolding?TEXT("继续"):TEXT("暂停"));
    Hint(78,TEXT("A D"),TEXT("环绕"),47);
    Hint(207,Mode==2?TEXT("Q"):TEXT("F"),Mode==2?TEXT("档位"):TEXT("重放"));
    Hint(335,TEXT("F1"),TEXT("详情"),38);
    Hint(463,TEXT("H"),TEXT("纯画面"));
}
