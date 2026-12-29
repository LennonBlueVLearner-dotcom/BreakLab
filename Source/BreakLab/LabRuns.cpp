#include "LabMode.h"
#include "BurstLiteBudget.h"
#include "Camera/CameraActor.h"
#include "Components/BoxComponent.h"
#include "DynamicRHI.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformTime.h"
#include "InputKeyEventArgs.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ProceduralMeshComponent.h"
#include "RenderTimer.h"
#include "RHIStats.h"
#include "UnrealClient.h"

namespace
{
bool SaveText(const FString& File, const FString& Body)
{
    return FFileHelper::SaveStringToFile(Body,*File,FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM);
}
}

void ALabMode::Check(bool OK,const FString& Label)
{
    ++Checks;
    if (!OK)
    {
        ++Errors;
        UE_LOG(LogTemp,Error,TEXT("BREAKLAB_FAIL %s at frame %d"),*Label,FrameNo);
    }
    Details+=FString::Printf(TEXT("%d,%d,%s\n"),FrameNo,int32(OK),*Label);
}

void ALabMode::Capture(const FString& File)
{
    ++ExpectedShots;
    FScreenshotRequest::RequestScreenshot(Out/(File+TEXT(".png")),false,false,false);
}

void ALabMode::FinishRun()
{
    bFinishing=true;
    if (ExpectedShots>0)
    {
        TArray<FString> Files;
        IFileManager::Get().FindFiles(Files,*(Out/TEXT("*.png")),true,false);
        if (Files.Num()<ExpectedShots && ++WaitForShots<180) return;
        Check(Files.Num()>=ExpectedShots,TEXT("all frame files written"));
    }
    if (!Table.IsEmpty()) Check(SaveText(Out/TEXT("data.csv"),Table),TEXT("write data"));
    Check(Budget->GetCounters().ActivePieces>=0,TEXT("budget nonnegative"));
    if (!SaveText(Out/TEXT("checks.csv"),FString(TEXT("frame,pass,check\n"))+Details)) ++Errors;
    if (!Errors)
    {
        UE_LOG(LogTemp,Display,TEXT("BREAKLAB_PASS %s checks=%d captures=%d"),*Job,Checks,ExpectedShots);
    }
    else UE_LOG(LogTemp,Error,TEXT("BREAKLAB_FAIL %s checks=%d errors=%d"),*Job,Checks,Errors);
    FPlatformMisc::RequestExit(false);
}

void ALabMode::LabTick()
{
    ++FrameNo;
    if (FrameNo<18) return;
    if (bFinishing) {FinishRun();return;}
    if (Job==TEXT("Shots")) TakeShots();
    else if (Job==TEXT("Movie")) TakeMovie();
    else if (Job==TEXT("Test")) Functional();
    else if (Job==TEXT("Input")) VerifyControls();
    else if (Job==TEXT("Motion")) MotionCheck();
    else if (Job==TEXT("Soak")) Stress();
    else if (Job==TEXT("Perf")) Profile();
    else if (Job==TEXT("Crowd")) ProfileCrowd();
    else if (Job==TEXT("Impact")) ProfileImpact();
    else if (Job==TEXT("ObjectTest")) ObjectTest();
    else if (Job==TEXT("ObjectFallback")) ObjectFallback();
    else if (Job==TEXT("ObjectAsync")) ObjectAsync();
    else if (Job==TEXT("ObjectShots")) ObjectShots();
    else if (Job==TEXT("ObjectMovie")) ObjectMovie();
    else if (Job==TEXT("ObjectPerf")) ObjectPerf();
    else if (Job==TEXT("ObjectInput")) ObjectInput();
    else {Check(false,TEXT("Unknown test mode")); FinishRun();}
    UpdateCamera();
    UpdatePose();
}

void ALabMode::SetPose(int32 Scene,float T,float View,float Energy,int32 RandomSeed)
{
    if (Mode!=Scene) Select(Scene);
    Yaw=View;
    Strength=Energy;
    UpdateCamera();
    const float Delay=Scene==0?.32f:.10f;
    if (T<-Delay)
    {
        if(bLaunched) ResetState();
        return;
    }
    if (!bLaunched || Seed!=RandomSeed)
    {
        ResetState();
        Request(Bullseye());
        Seed=RandomSeed;
    }
    if (T<0.f && Lead>=0) Target->Rearm();
    bHolding=true;
    if (T<0.f) Lead=T;
    else if (Lead<0.f) Impact(T);
    else Target->SetPlayback(T,0.f);
    UpdatePose();
}

void ALabMode::TakeShots()
{
    struct FSample {int Scene; float Time; float View; const TCHAR* Label; bool UI;};
    const FSample Samples[]={
        {0,-.6f,6,TEXT("01-Ready"),true},
        {0,-.13f,6,TEXT("02-Windup"),false},
        {0,.021f,6,TEXT("03-Crack"),false},
        {0,.074f,6,TEXT("03b-Window"),false},
        {0,.116f,6,TEXT("04-Window"),false},
        {0,.203f,-17,TEXT("05-Spray"),false},
        {0,.36f,34,TEXT("06-Flight"),false},
        {0,1.14f,4,TEXT("07-Landed"),false},
        {0,2.25f,6,TEXT("08-Clear"),false},
        {1,-.6f,9,TEXT("09-Vase"),true},
        {1,-.028f,9,TEXT("10-Shot"),false},
        {1,.023f,9,TEXT("11-Hit"),false},
        {1,.074f,9,TEXT("11b-Porcelain"),false},
        {1,.108f,9,TEXT("12-Porcelain"),false},
        {1,.170f,-18,TEXT("13-Exit"),false},
        {1,.29f,8,TEXT("14-Shards"),false},
        {1,1.22f,13,TEXT("15-Landed"),false},
        {1,.139f,-23,TEXT("16-Stats"),true}
    };
    const int32 J=(FrameNo-18)/6, Phase=(FrameNo-18)%6;
    if (J<int32(UE_ARRAY_COUNT(Samples)))
    {
        const FSample& Spec=Samples[J];
        if (Phase==0)
        {
            if (Target->GetBurstState()==EBurstState::Spent) ResetState();
            bShowUI=Spec.UI; bStats=J==int32(UE_ARRAY_COUNT(Samples))-1;
            SetPose(Spec.Scene,Spec.Time,Spec.View);
            if (Spec.Time>=0 && Spec.Time<2.1)
                Check(Target->GetBurstState()==EBurstState::Flying && Report.Vertices>30,Spec.Label);
        }
        if (Phase==4) Capture(Spec.Label);
        return;
    }
    const int32 K=FrameNo-18-6*UE_ARRAY_COUNT(Samples);
    if (K==0) {bStats=false; bShowUI=true; Select(2); StartRack(false);}
    if (K<38) {SeekPos+=1.f/60;RackStep();}
    if (K==30) Capture(TEXT("17-Pressure"));
    if (K==42 || K==49)
    {
        const bool bPane=K==42;
        Select(bPane?0:1);
        bShowUI=false;
        UpdateCamera();
        FVector At;
        const FVector Origin=bPane?FVector(-300,48.,126.):FVector(-320.,6.,103.);
        const bool bHit=Target->AimRay(Origin,FVector::ForwardVector,At);
        Check(bHit,TEXT("off-centre ray"));
        if (bHit)
        {
            Request(At);
            bHolding=true;
            Impact(bPane?.052f:.062f);
            Check(Report.ImpactPoint.Equals(At,1.),TEXT("off-centre fracture origin"));
        }
    }
    if (K==46) Capture(TEXT("18-Corner"));
    if (K==53) Capture(TEXT("19-Neck"));
    if (K>=56) FinishRun();
}

void ALabMode::TakeMovie()
{
    const int32 I=FrameNo-18;
    bShowUI=false;
    if (I>=540) {FinishRun();return;}
    const int32 J=I%270;
    const int32 Scene=I/270;
    if (J==0 || J==102) ResetState();
    if (J<102)
    {
        SetPose(Scene,(J-32)/30.f,Scene==0?6.f:9.f,1.f,761);
    }
    else
    {
        const float N=(J-102)/168.f;
        const float WindRate=Scene==0?65.f:225.f;
        const float AgeSec=J<125 ? (J-125)/WindRate : (J<215 ? (J-125)/240.f : .375f+(J-215)/37.f);
        SetPose(Scene,AgeSec,(Scene==0?-25.f:-35.f)+N*45.f,1.14f,844);
    }
    Capture(FString::Printf(TEXT("frame%04d"),I));
}

void ALabMode::Functional()
{
    const int32 F=FrameNo-18;
    if (F==0)
    {
        Check(Target->GetBurstState()==EBurstState::Intact,TEXT("starts intact"));
        Check(!Target->PrimaryActorTick.bCanEverTick,TEXT("no prop tick"));
        FVector HitPoint;
        Check(Target->AimRay(FVector(-410,15,75),FVector(1,0,0),HitPoint) && HitPoint.Equals(FVector(0,15,75),.01),TEXT("pane ray"));
        Check(!Target->AimRay(FVector(-100,128,91),FVector(1,0,0),HitPoint),TEXT("miss outside pane"));
        Check(!Target->Strike(Bullseye(),FVector::ForwardVector,0.f),TEXT("reject zero energy"));
        Request(Bullseye());
    }
    if (F==26)
    {
        Check(Target->GetBurstState()==EBurstState::Flying,TEXT("swing dispatch"));
        Check(!Target->Strike(Bullseye(),FVector::ForwardVector),TEXT("break once"));
        Check(Target->HitProxy->GetCollisionEnabled()==ECollisionEnabled::NoCollision,TEXT("blocker gone"));
        Check(Report.ShellPieces==64 && Report.Chips==46 && Report.Sections==2,TEXT("balanced glass"));
        Check(Budget->GetCounters().ActivePieces==110,TEXT("reserve pieces"));
        Check(Target->SetPlayback(.25f,0.f),TEXT("pause"));
    }
    if (F==36)
    {
        Check(FMath::IsNearlyEqual(Target->GetAge(),.25f,.0001f),TEXT("paused clock"));
        Target->SetPlayback(2.06f,1.f);
    }
    if (F==45)
    {
        Check(Target->GetBurstState()==EBurstState::Spent,TEXT("timed expiry"));
        Check(Budget->GetCounters().ActiveBursts==0 && Target->Surface->GetNumSections()==0,TEXT("cleared on expiry"));
        ResetState();
        Check(Target->HitProxy->IsCollisionEnabled() && Target->Surface->GetNumSections()==1,TEXT("rearm restores body"));
        Select(1);
        FVector Spot;
        Check(Target->AimRay(FVector(-200,0,53),FVector::ForwardVector,Spot) && Spot.X<-45,TEXT("belly radius"));
        Check(!Target->AimRay(FVector(-200,32,109),FVector::ForwardVector,Spot),TEXT("negative space beside neck"));
        FPointDamageEvent Event;
        Event.HitInfo.TraceStart=FVector(-100,0,57);
        Event.HitInfo.ImpactPoint=FVector(-46,0,57);
        Event.ShotDirection=FVector::ForwardVector;
        Target->TakeDamage(4.f,Event,PC,nullptr);
        Check(Target->GetBurstState()==EBurstState::Flying,TEXT("point damage"));
        const auto ReportNow=Target->GetLastReport();
        Check(ReportNow.ShellPieces==61 && ReportNow.Chips==36 && ReportNow.Sections==2,TEXT("balanced vase"));
        ResetState();
        Check(Budget->GetCounters().ActivePieces==0,TEXT("early reset releases"));
    }
    if (F==46)
    {
        Target->CullDistance=1.f;
        Target->Strike(Bullseye(),FVector::ForwardVector);
        Check(Target->GetLastReport().Outcome==EBurstOutcome::Distance && Target->GetBurstState()==EBurstState::Spent,TEXT("distance cull"));
        Check(!Target->HitProxy->IsCollisionEnabled(),TEXT("culled break still removes collision"));
        Target->CullDistance=2600.f;
        ResetState();
        FBurstLimits Lim;
        Lim.MaxPieces=39;
        Budget->SetLimits(Lim);
        Target->Detail=EBurstDetail::CloseUp;
        Target->Strike(Bullseye(),FVector::ForwardVector);
        Check(Target->GetLastReport().Detail==EBurstDetail::Economy && Budget->GetCounters().ActivePieces==39,TEXT("reduce tier"));
        Check(Target->GetLastReport().Sections==1,TEXT("economy skips accents"));
        ResetState();
        Lim.MaxPieces=38; Budget->SetLimits(Lim);
        Target->Strike(Bullseye(),FVector::ForwardVector);
        Check(Target->GetLastReport().Outcome==EBurstOutcome::Budget && !Target->HitProxy->IsCollisionEnabled(),TEXT("reject visual only"));
        Budget->SetLimits(FBurstLimits{});
    }
    if (F==49)
    {
        Select(2); StartRack(true);
        Check(Considered==12 && Played==4 && Budget->GetCounters().ActiveBursts==4,TEXT("same-frame throttle"));
        Check(Budget->GetCounters().ActivePieces==388,TEXT("four batches"));
        Select(0);
        Check(Budget->GetCounters().ActiveBursts==0,TEXT("destroy releases"));
    }
    if (F==50)
    {
        Target->SetActorTransform(FTransform(FRotator(0,42,0),FVector(112,-78,18),FVector(1,1.4,.8)));
        FVector LocalHit;
        const auto T=Target->GetActorTransform();
        Check(Target->AimRay(T.TransformPosition({-390,12,71}),T.TransformVector(FVector::ForwardVector),LocalHit) &&
              T.InverseTransformPosition(LocalHit).Equals(FVector(0,12,71),.001),TEXT("translated rotated scaled"));
        FRadialDamageEvent Blast;
        Blast.Origin=T.TransformPosition({-91,0,74});
        Blast.Params.BaseDamage=10;
        Blast.Params.OuterRadius=500;
        Blast.ComponentHits.Emplace(Target.Get(),Target->HitProxy.Get(),T.TransformPosition({0,0,74}),-T.GetUnitAxis(EAxis::X));
        Target->TakeDamage(10,Blast,PC,nullptr);
        Check(Target->GetBurstState()==EBurstState::Flying,TEXT("radial damage"));
        ResetState();
    }
    if (F==51)
    {
        Target->Tuning.bAccents=false;
        Target->Tuning.SpreadScale=0.f;
        Target->Tuning.SpinScale=0.f;
        Target->Tuning.DelayScale=0.f;
        Target->Tuning.ExtraLift=0.f;
        Target->Strike(Target->GetActorLocation(),FVector(1.,0.,0.));
        Check(Target->GetLastReport().Sections==1 && Target->GetLastReport().AccentShapes==0,TEXT("optional accent layer"));
        bool bStraight=true;
        const auto* Section=Target->Surface->GetProcMeshSection(0);
        if(Section)
            for (const auto& V : Section->ProcVertexBuffer)
                bStraight&=FMath::Abs(V.UV2.Y)+FMath::Abs(V.UV3.X)+FMath::Abs(V.UV3.Y)+FMath::Abs(V.UV1.Y)<.0001;
        Check(Section && bStraight,TEXT("blueprint direction and timing controls"));
        Target->Rearm();
        Target->Tuning=FBurstTuning{};
        Check(Target->GetLastReport().Outcome==EBurstOutcome::NotTriggered,TEXT("reset report"));
    }
    if (F==52)
    {
        Target->DamageThreshold=10.f;
        FDamageEvent Generic;
        Target->TakeDamage(.5f,Generic,PC,nullptr);
        Check(Target->GetBurstState()==EBurstState::Intact,TEXT("damage gate"));
        Target->DamageSeed=718;
        Target->TakeDamage(12.f,Generic,PC,nullptr);
        Check(Target->GetLastReport().Seed==718,TEXT("author damage seed"));
        Target->FinishBurst();
        Target->FinishBurst();
        Check(Budget->GetCounters().ActivePieces==0,TEXT("idempotent finish"));
    }
    if (F==53)
    {
        for (const TCHAR* Base : {TEXT("BP_BurstWindow"),TEXT("BP_BurstVase")})
        {
            const FString Path=FString::Printf(TEXT("/BurstLite/Examples/%s.%s_C"),Base,Base);
            UClass* Type=LoadClass<ABurstLiteProp>(nullptr,*Path);
            ABurstLiteProp* Object=Type ? GetWorld()->SpawnActor<ABurstLiteProp>(Type,FVector(0,500,0),FRotator::ZeroRotator) : nullptr;
            const bool bIsPane=FCString::Strcmp(Base,TEXT("BP_BurstWindow"))==0;
            Check(Object && Object->Surface->GetNumSections()==1 && (Object->Body==EBurstBody::Window)==bIsPane,Base);
            if (Object)
            {
                Check(Object->Strike(FVector(-46,500,60),FVector::ForwardVector) &&
                      Object->GetLastReport().Outcome==EBurstOutcome::Played,TEXT("blueprint strike"));
                Object->Destroy();
            }
        }
        Check(Budget->GetCounters().ActivePieces==0,TEXT("blueprint teardown"));
    }
    if (F>53) FinishRun();
    if (bLaunched && Lead<0.f)
    {
        Lead+=1.f/60;
        if (Lead>=0.f) Impact(Lead);
    }
}

void ALabMode::MotionCheck()
{
    const int32 K=FrameNo-18;
    if (K>=332) {FinishRun();return;}
    const int32 Case=K/166, Step=K%166;
    const FString Body=Case==0 ? TEXT("Glass") : TEXT("Clay");
    if (Step==0)
    {
        bShowUI=false;
        bCameraKick=false;
        Select(Case);
        if (Case==0) Table=TEXT("body,phase,clock_seconds,visible_batches\n");
    }
    if (Step==9)
    {
        Request(Bullseye());
        Impact();
        Check(Target->GetBurstState()==EBurstState::Flying,TEXT("natural flight"));
    }
    if (Step==18)
    {
        SeekPos=Age();
        Check(SeekPos>.11f && SeekPos<.20f,TEXT("world clock advances"));
        Target->SetPlayback(SeekPos,0.f);
    }
    if (Step==33)
    {
        Check(FMath::IsNearlyEqual(Age(),SeekPos,.0001f),TEXT("held age"));
        Target->SetPlayback(SeekPos,1.f);
    }
    if (Step==158)
    {
        Check(Budget->GetCounters().ActiveBursts==0 && Target->GetBurstState()==EBurstState::Spent,TEXT("automatic cleanup"));
    }
    const auto Sample=[&](int32 Frame,const TCHAR* Label)
    {
        if(Step!=Frame) return;
        Capture(Body+TEXT("-")+Label);
        Table+=FString::Printf(TEXT("%s,%s,%.6f,%d\n"),*Body,Label,Age(),Target->Surface->GetNumSections());
    };
    Sample(6,TEXT("ready")); Sample(11,TEXT("contact")); Sample(15,TEXT("spray"));
    Sample(21,TEXT("holdA")); Sample(30,TEXT("holdB")); Sample(48,TEXT("resume"));
    Sample(86,TEXT("land")); Sample(162,TEXT("clear"));
}

void ALabMode::VerifyControls()
{
    const int32 I=FrameNo-18;
    auto Key=[&](int32 At,FKey K)
    {
        if (I!=At && I!=At+1) return;
        FInputKeyEventArgs Event;
        Event.Key=K;
        Event.InputDevice=FInputDeviceId::CreateFromInternalId(0);
        Event.Event=I==At?IE_Pressed:IE_Released;
        Event.AmountDepressed=I==At ? 1.f : 0.f;
        Event.Viewport=GetWorld()->GetGameViewport()->Viewport;
        PC->InputKey(Event);
    };
    Key(0,EKeys::Two);
    Key(5,EKeys::SpaceBar);
    Key(18,EKeys::P);
    Key(23,EKeys::Right);
    Key(28,EKeys::S);
    Key(32,EKeys::P);
    Key(39,EKeys::R);
    Key(43,EKeys::One);
    Key(47,EKeys::Q);
    Key(50,EKeys::S);
    Key(54,EKeys::SpaceBar);
    Key(82,EKeys::F);
    Key(86,EKeys::Three);
    Key(90,EKeys::F);
    Key(97,EKeys::One);
    Key(102,EKeys::F1);
    Key(106,EKeys::H);
    if (I==4)
    {
        Check(Mode==1 && !bLaunched,TEXT("2 selects vase"));
        int32 W,H;
        PC->GetViewportSize(W,H);
        FVector P;
        Check(Aim(W*.5,H*.5,P) && P.X<-36,TEXT("viewport centre deprojection hits vase"));
        Check(!Aim(W*.29,H*.3,P),TEXT("miss outside silhouette"));
    }
    if (I==16) Check(Target->GetBurstState()==EBurstState::Flying && Report.ShellPieces==61,TEXT("space shoots"));
    if (I==22)
    {
        Check(bHolding,TEXT("pause key"));
        SeekPos=Age();
    }
    if (I==27) Check(bHolding && FMath::IsNearlyEqual(Age()-SeekPos,1.f/60,1.e-4f),TEXT("step one pose"));
    if (I==37) Check(bSlow && !bHolding && Age()>SeekPos,TEXT("slow resume"));
    if (I==42) Check(!bLaunched && Target->GetBurstState()==EBurstState::Intact,TEXT("R restores"));
    if (I==53) Check(Mode==0 && Tier==EBurstDetail::CloseUp && !bSlow,TEXT("select glass and quality"));
    if (I==81) Check(Report.ShellPieces==132 && Report.Chips==90 && Seed==761,TEXT("close-up hammer"));
    if (I==85) Check(Lead<0.f && Seed==761,TEXT("same hit replay"));
    if (I==96) Check(Mode==2 && Considered==12 && Played<=4 && Played>0,TEXT("rack simultaneous"));
    if (I==101) Check(Mode==0 && Budget->GetCounters().ActiveBursts==0,TEXT("leaving rack restores budget"));
    if (I==105) Check(bStats && bShowUI,TEXT("F1 displays detail"));
    if (I==110)
    {
        Check(!bShowUI,TEXT("H clean view"));
        bShowUI=true;
        MouseX=ViewW*.5f-81.f; MouseY=55.f;
        ClickUI();
        Check(Mode==1,TEXT("scene tab"));
    }
    if (I==114)
    {
        int32 W,H;
        PC->GetViewportSize(W,H);
        bHover=Aim(.52f*W,.55f*H,MousePoint);
        MouseX=.52f*ViewW; MouseY=.55f*ViewH;
        ClickUI();
        Check(bHover && bLaunched && Hit.Equals(MousePoint,.05),TEXT("pointer aims at vase"));
        MouseX=ViewW*.5f-414.9f; MouseY=ViewH-90;
        ClickUI();
        Check(bHolding && Target->GetBurstState()==EBurstState::Flying && FMath::IsNearlyEqual(Age(),.105f,.001f),TEXT("timeline click seeks"));
        Check(Report.ImpactPoint.Equals(Hit,.1),TEXT("pointer impact location"));
    }
    if (I==117)
    {
        MouseX=ViewW*.5f+220; MouseY=ViewH-43;
        ClickUI();
        Check(Seed==761 && Lead<0 && !bHolding,TEXT("replay button"));
        MouseX=ViewW-100; MouseY=53;
        ClickUI();
        Check(Tier==EBurstDetail::Economy && !bLaunched,TEXT("quality button"));
        FinishRun();
    }
}

void ALabMode::Stress()
{
    const int32 N=FrameNo-18;
    if (N==0)
    {
        Table=TEXT("trial,body,tier,seed,pieces,chips,vertices,triangles,sections,strike_us,rearm_us\n");
        FBurstLimits Limits;
        Limits.MaxStartsPerFrame=32;
        Budget->SetLimits(Limits);
    }
    constexpr int32 Trials=250;
    if (N>=6*Trials)
    {
        Check(Budget->GetCounters().ActiveBursts==0 && Budget->GetCounters().ActivePieces==0,TEXT("soak all released"));
        FinishRun();return;
    }
    const int32 Group=N/Trials, Trial=N%Trials;
    if (Trial==0)
    {
        Tier=EBurstDetail(Group%3);
        Select(Group/3);
    }
    const int32 RNG=N*67+8421;
    const FVector Point=Mode==0 ? FVector(0,72.*FMath::Cos(N*.73),90.+59.*FMath::Sin(N*.14)) :
        FVector(-44.,21.*FMath::Cos(N*.3),62.+43.*FMath::Sin(N*.37));
    const double T0=FPlatformTime::Seconds();
    const bool Accepted=Target->Strike(Point,FVector(1,.42,.08),1.f,RNG);
    const double T1=FPlatformTime::Seconds();
    const auto R=Target->GetLastReport();
    const bool Good=Accepted && R.Outcome==EBurstOutcome::Played && R.Detail==Tier &&
        R.ShellPieces+R.Chips==Budget->GetCounters().ActivePieces && R.Sections==(Tier==EBurstDetail::Economy?1:2);
    const double T2=FPlatformTime::Seconds();
    Target->Rearm();
    const double T3=FPlatformTime::Seconds();
    Check(Good && Budget->GetCounters().ActivePieces==0,TEXT("soak submit and recycle"));
    Table+=FString::Printf(TEXT("%d,%s,%d,%d,%d,%d,%d,%d,%d,%.3f,%.3f\n"),Trial,Mode?TEXT("vase"):TEXT("window"),
         int32(Tier),RNG,R.ShellPieces,R.Chips,R.Vertices,R.Triangles,R.Sections,(T1-T0)*1.e6,(T3-T2)*1.e6);
}

void ALabMode::Profile()
{
    // Matched fixed camera, HUD off, real renderer. Exclude resets, loading and the first 60 frames in each case.
    constexpr int32 Frames=210;
    const int32 N=FrameNo-18, Case=N/Frames, J=N%Frames;
    const double Now=FPlatformTime::Seconds();
    if (N==0)
    {
        bShowUI=false;
        bCameraKick=false;
        Table=TEXT("pass,case,frame,wall_ms,game_ms,render_ms,gpu_ms,draws,primitives,active,pieces\n");
    }
    if (Case>=24) {FinishRun();return;}
    const int32 Id=(Case/8)%2==0 ? Case%8 : 7-Case%8;
    if (J==0)
    {
        Tier=EBurstDetail(FMath::Max(0,Id%4-1));
        Select(Id/4);
        if (Id%4!=0)
        {
            Target->Lifetime=5.f;
            Request(Bullseye());
            Speed=.135f;
            Impact(0.f);
            Check(Report.Outcome==EBurstOutcome::Played,TEXT("profile effect admitted"));
        }
        Target->Lifetime=2.1f;
    }
    if (J>=60)
    {
        const auto Counts=Budget->GetCounters();
        const double Unit=FPlatformTime::GetSecondsPerCycle()*1.e3;
        Table+=FString::Printf(TEXT("%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%d,%d,%d,%d\n"),
            Case/8,Id,J,(Now-PrevClock)*1000.,GGameThreadTime*Unit,GRenderThreadTime*Unit,
            RHIGetGPUFrameCycles()*Unit,GNumDrawCallsRHI[0],GNumPrimitivesDrawnRHI[0],Counts.ActiveBursts,Counts.ActivePieces);
    }
    PrevClock=Now;
}

void ALabMode::ProfileImpact()
{
    // Clock intervals are read on the next game tick so sample 0 covers the Strike call.
    // Keep the first frames as well as the moving impact layer, at normal play speed.
    constexpr int32 Pre=12, Window=24, Total=Pre+1+Window, Rounds=32;
    const int32 N=FrameNo-18, Trial=N/Total, J=N%Total;
    const double Now=FPlatformTime::Seconds();
    if (N==0)
    {
        bShowUI=false; bCameraKick=false;
        Table.Reserve(Rounds*8*Window*80);
        Table=TEXT("round,case,frame,seed,wall_ms,game_ms,render_ms,gpu_ms,strike_ms,pieces\n");
    }
    if (Trial>=Rounds*8) {FinishRun();return;}
    const int32 RoundNo=Trial/8, Id=(Trial%8+RoundNo*3)%8, Salt=883+RoundNo*67;
    if (J==0)
    {
        Tier=EBurstDetail(FMath::Max(0,Id%4-1));
        Select(Id/4);
    }
    if (J==Pre && Id%4!=0)
    {
        Request(Bullseye());
        Seed=Salt;
        Impact();
        Check(Report.Outcome==EBurstOutcome::Played && Report.Detail==Tier,TEXT("normal speed impact"));
    }
    if (J>Pre)
    {
        const double Unit=FPlatformTime::GetSecondsPerCycle()*1.e3;
        Table+=FString::Printf(TEXT("%d,%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%d\n"),
            RoundNo,Id,J-Pre-1,Salt,(Now-PrevClock)*1000.,GGameThreadTime*Unit,
            GRenderThreadTime*Unit,RHIGetGPUFrameCycles()*Unit,J==Pre+1?LastBuildMs:0.f,
            Budget->GetCounters().ActivePieces);
    }
    PrevClock=Now;
}

void ALabMode::ProfileCrowd()
{
    // Each trial starts with 12 intact vases. Keep the first 30 frames as warmup.
    // The normal 1x clock keeps admission, visual lifetimes and expiry representative.
    constexpr int32 Frames=240;
    const int32 N=FrameNo-18, Case=N/Frames, J=N%Frames;
    const double Now=FPlatformTime::Seconds();
    if (N==0)
    {
        bShowUI=false;
        bCameraKick=false;
        Tier=EBurstDetail::Balanced;
        Select(2);
        Table=TEXT("pass,mode,frame,wall_ms,gpu_ms,logic_us,attempted,admitted,active,pieces,draws\n");
    }
    if (Case>=9) {FinishRun();return;}
    const int32 Id=(Case+Case/3)%3;
    if (J==0) ResetState();
    if (J<30) {PrevClock=Now;return;}
    const double Start=FPlatformTime::Seconds();
    if (J==30 && Id!=0) StartRack(Id==2);
    else if (Id==1) {SeekPos+=1.f/60; RackStep();}
    const double End=FPlatformTime::Seconds();
    const auto Counts=Budget->GetCounters();
    if (J==92)
    {
        Check(Considered==(Id==0?0:12),TEXT("rack requested"));
        const int32 Count=Id==0?0:Id==1?6:4;
        Check(Played==Count && Counts.ActiveBursts==Count && Counts.ActivePieces==Count*97,TEXT("rack at limit"));
    }
    if (J==239) Check(!Counts.ActiveBursts && !Counts.ActivePieces,TEXT("rack cleanup"));
    Table+=FString::Printf(TEXT("%d,%d,%d,%.6f,%.6f,%.3f,%d,%d,%d,%d,%d\n"),
        Case/3,Id,J-30,(Now-PrevClock)*1.e3,RHIGetGPUFrameCycles()*FPlatformTime::GetSecondsPerCycle()*1.e3,
        (End-Start)*1.e6,Considered,Played,Counts.ActiveBursts,Counts.ActivePieces,GNumDrawCallsRHI[0]);
    PrevClock=Now;
}
