#include "LabMode.h"
#include "LabArt.h"
#include "BurstLiteBudget.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/SkeletalMesh.h"
#include "UObject/ConstructorHelpers.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "ProceduralMeshComponent.h"
#if WITH_EDITOR
#include "Materials/Material.h"
#endif

ALabMode::ALabMode()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.TickGroup=TG_PrePhysics;
    DefaultPawnClass=nullptr;
    PlayerControllerClass=ALabController::StaticClass();
    HUDClass=ALabHUD::StaticClass();
    bStartPlayersAsSpectators=false;
    static ConstructorHelpers::FObjectFinder<UStaticMesh> Cube(TEXT("/Engine/BasicShapes/Cube.Cube"));
    static ConstructorHelpers::FObjectFinder<USkeletalMesh> Bones(TEXT("/Engine/EngineMeshes/SkeletalCube.SkeletalCube"));
    TestCube=Cube.Object;
    TestBones=Bones.Object;
}

void ALabMode::StartPlay()
{
    Super::StartPlay();
    UWorld* World=GetWorld();
    PC=Cast<ALabController>(World->GetFirstPlayerController());
    Budget=World->GetSubsystem<UBurstLiteBudget>();
    FParse::Value(FCommandLine::Get(),TEXT("BreakRun="),Job);
    FParse::Value(FCommandLine::Get(),TEXT("BreakOut="),Out);
    if (!PC || !Budget)
    {
        UE_LOG(LogTemp,Error,TEXT("BREAKLAB_FAIL Missing player or budget"));
        if (!Job.IsEmpty()) FPlatformMisc::RequestExit(false);
        return;
    }
    PC->bAutoManageActiveCameraTarget=false;
    PC->SetShowMouseCursor(true);
    PC->SetInputMode(FInputModeGameAndUI().SetHideCursorDuringCapture(false).SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock));
    Camera=World->SpawnActor<ACameraActor>();
    UCameraComponent* Lens=Camera->GetCameraComponent();
    Lens->bConstrainAspectRatio=false;
    Lens->PostProcessSettings.bOverride_BloomIntensity=true;
    Lens->PostProcessSettings.BloomIntensity=.42f;
    Lens->PostProcessSettings.bOverride_VignetteIntensity=true;
    Lens->PostProcessSettings.VignetteIntensity=.47f;
    Lens->PostProcessSettings.bOverride_MotionBlurAmount=true;
    Lens->PostProcessSettings.MotionBlurAmount=0;
    PC->SetViewTarget(Camera);
    Room=World->SpawnActor<AActor>();
    USceneComponent* Root=NewObject<USceneComponent>(Room,TEXT("StageOrigin"));
    Room->SetRootComponent(Root);
    Root->RegisterComponent();
    UMaterialInterface* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/Game/BreakLab/M_BL_Stage.M_BL_Stage"));
    const auto Mesh=[this,Mat,Root](FName Name)
    {
        UProceduralMeshComponent* Part=NewObject<UProceduralMeshComponent>(Room,Name);
        Part->SetupAttachment(Root);
        Part->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        Part->SetGenerateOverlapEvents(false);
        Part->SetCanEverAffectNavigation(false);
        Part->SetCastShadow(false);
        Part->SetMaterial(0,Mat);
        Part->RegisterComponent();
        return Part;
    };
    LabArt::BuildRoom(Mesh(TEXT("CopperHall")));
    Frame=Mesh(TEXT("WindowFrame")); LabArt::BuildFrame(Frame);
    Stand=Mesh(TEXT("Stand")); LabArt::BuildStand(Stand);
    Shade=Mesh(TEXT("Contact"));
    Hammer=Mesh(TEXT("Hammer")); LabArt::BuildHammer(Hammer);
    Round=Mesh(TEXT("Round")); LabArt::BuildRound(Round);
    Target=World->SpawnActor<ABurstLiteProp>();
    bReady=true;
    Select(FParse::Param(FCommandLine::Get(),TEXT("Objects"))?3:FParse::Param(FCommandLine::Get(),TEXT("Vase"))?1:0);
    if (FParse::Param(FCommandLine::Get(),TEXT("Slow"))) bSlow=true;
#if WITH_EDITOR
    // Uncooked -game can initially display a default lit shader in this unlit scene.
    // Resolve only the lab materials before the first interactive or captured frame.
    if (!FParse::Param(FCommandLine::Get(),TEXT("NullRHI")))
    {
        for (const TCHAR* Label : {TEXT("Pane"),TEXT("Glaze"),TEXT("Flight"),TEXT("Flare"),TEXT("Crystal"),TEXT("Fragments")})
        {
            const FString Path=FString::Printf(TEXT("/BurstLite/Art/M_BL_%s.M_BL_%s"),Label,Label);
            if (UMaterial* M=LoadObject<UMaterial>(nullptr,*Path))
                M->EnsureIsComplete();
        }
        if(auto* Decor=LoadObject<UMaterial>(nullptr,TEXT("/BurstLite/Examples/M_BL_Decor.M_BL_Decor"))) Decor->EnsureIsComplete();
        if (Mat) Mat->EnsureIsComplete();
    }
#endif
    if (!Job.IsEmpty()) UE_LOG(LogTemp,Display,TEXT("BREAKLAB_RUN %s %s"),*Job,*Out);
}

void ALabMode::Select(int32 Which)
{
    DeleteObject();
    Mode=FMath::Clamp(Which,0,3);
    bHasLast=false;
    Series=0;
    Seed=761;
    Yaw=Mode==3?17.f:Mode==1?9.f:6.f;
    Tilt=Mode==3?13.f:Mode==1?8.f:6.f;
    Zoom=1.f;
    Frame->SetVisibility(Mode==0);
    Stand->SetVisibility(Mode==1);
    for (ABurstLiteProp* A : Rack) A->Destroy();
    Rack.Reset();
    if (Mode==2) MakeRack(12);
    if(Mode==3) MakeObject();
    Target->SetActorHiddenInGame(Mode>=2);
    Target->Body=Mode==0 ? EBurstBody::Window : EBurstBody::Vase;
    Target->Width=Mode==0 ? 176.f:92.f;
    Target->Height=Mode==0 ? 146.f:132.f;
    Target->Thickness=Mode==0 ? .95f:1.9f;
    Target->FloorDepth=Mode==0?14.f:0.f;
    Target->SetActorLocation(FVector(0,0,Target->FloorDepth));
    LabArt::BuildShade(Shade,Mode!=0);
    ResetState();
    UpdateCamera();
}

void ALabMode::MakeRack(int32 Count)
{
    for (int32 I=0;I<Count;++I)
    {
        const int32 Col=I%4, Row=I/4;
        const FVector P((Row-1)*103.,(Col-1.5)*99.,0.);
        ABurstLiteProp* A=GetWorld()->SpawnActor<ABurstLiteVase>(P,FRotator::ZeroRotator);
        A->Width=62; A->Height=84; A->Thickness=1.3f;
        A->Detail=Tier; A->CullDistance=0;
        A->Rearm();
        Rack.Add(A);
    }
}

void ALabMode::ResetState()
{
    Target->Detail=Tier;
    Target->Rearm();
    Target->SetActorEnableCollision(Mode<2);
    if(ObjectFX)
    {
        if(ObjectFX->GetBurstState()!=EBurstState::Intact) ObjectFX->Rearm();
        ObjectFX->Detail=Tier;
        ObjectFX->Pattern=EBurstPattern(Style);
        ObjectFX->Finish=bOriginal?EBurstFinish::Original:EBurstFinish::GPU;
        ObjectReport={};
    }
    for (ABurstLiteProp* A : Rack)
    {
        A->Detail=Tier;
        if (A->GetBurstState()!=EBurstState::Intact) A->Rearm();
    }
    Lead=0; bLaunched=false; bHolding=false; bScrub=false;
    Played=Considered=Reduced=0;
    Report={};
    Speed=bSlow?.2f:1.f;
    WarningTime=0;
    LastBuildMs=0;
    Hammer->SetVisibility(false);
    Round->SetVisibility(false);
    Shade->SetVisibility(Mode!=2);
}

FVector ALabMode::Bullseye() const
{
    if(Mode==3 && ObjectFX)
    {
        FVector Point;
        const FVector O(-255,Model==1?-42.:-11.,Model==0?61.:Model==3?90.:70.);
        if(AimObject(O,FVector::ForwardVector,Point)) return Point;
        return ObjectFX->GetBurstCenter();
    }
    if (Mode==0) return FVector(0,-12,91);
    return FVector(-45.,-9.,60.);
}

bool ALabMode::Aim(float PX,float PY,FVector& At) const
{
    FVector O,D;
    if(Mode==2 || !PC->DeprojectScreenPositionToWorld(PX,PY,O,D)) return false;
    return Mode==3?AimObject(O,D,At):Target->AimRay(O,D,At);
}

void ALabMode::Request(FVector Point,bool bReplay)
{
    if (Mode==2) {StartRack(false); return;}
    if (bLaunched && Lead<0.f && !bReplay) return;
    if (bLaunched) ResetState();
    if (!bReplay || !bHasLast)
    {
        Hit=Point;
        Incoming=Mode==0 ? FVector(1.,-.18,-.11).GetSafeNormal() : FVector(.79,.57,-.07).GetSafeNormal();
        if (Mode==1 || (Mode==3 && Style==2))
        {
            // Aim from screen left towards the clicked surface, even on oblique views.
            const FVector Barrel=Camera->GetActorLocation()+Camera->GetActorForwardVector()*150.
                -Camera->GetActorRightVector()*164.+FVector(0,0,12);
            Incoming=(Hit-Barrel).GetSafeNormal();
        }
        Seed=761+Series++*313;
        bHasLast=true;
    }
    Target->Detail=Tier;
    bLaunched=true;
    bHolding=false;
    Speed=bSlow?.2f:1.f;
    Lead=Mode==0 || (Mode==3 && (Style==1 || Style==3))?-.32f:Mode==3 && Style!=2?-.01f:-.10f;
    LaunchStamp=GetWorld()->GetTimeSeconds();
    UpdatePose();
}

void ALabMode::Impact(float InitialAge)
{
    Lead=0.f;
    const double T=FPlatformTime::Seconds();
    bool bOK=Mode==3 && ObjectFX?ObjectFX->Strike(Hit,Incoming,Strength,Seed):Target->Strike(Hit,Incoming,Strength,Seed);
    LastBuildMs=float(1000.*(FPlatformTime::Seconds()-T));
    if(Mode==3 && ObjectFX) {ObjectReport=ObjectFX->GetLastReport();Report=ObjectReport.Burst;}
    else Report=Target->GetLastReport();
    if (bOK && SubjectState()==EBurstState::Flying)
    {
        SeekSubject(InitialAge,bHolding?0.f:Speed);
    }
    else if (bOK && Report.Outcome==EBurstOutcome::Budget) Warn(TEXT("已破坏，本帧碎片达到上限"));
    else Warn(TEXT("此处未生成碎片"));
}

float ALabMode::Age() const
{
    if (!bLaunched) return 0.f;
    if (Mode==2) return SeekPos;
    return Lead<0.f ? Lead : Mode==3 && ObjectFX?ObjectFX->GetAge():Target->GetAge();
}

void ALabMode::ApplyRate()
{
    Speed=bSlow?.2f:1.f;
    if (Mode==2)
    {
        for (ABurstLiteProp* A : Rack) A->SetPlayback(A->GetAge(),bHolding ? 0.f : Speed);
    }
    else if (SubjectState()==EBurstState::Flying)
        SeekSubject(Age(),bHolding?0.f:Speed);
}

void ALabMode::TogglePause()
{
    if (!bLaunched) { Request(Bullseye()); return; }
    if (Mode!=2 && SubjectState()==EBurstState::Spent) { Request(Hit,true); return; }
    bHolding=!bHolding;
    ApplyRate();
}

void ALabMode::ChangeTime(float T,bool bPause)
{
    if (Mode==2) return;
    const bool bWasScrubbing=bScrub;
    if (!bLaunched || SubjectState()==EBurstState::Spent)
        Request(bHasLast ? Hit : Bullseye(), bHasLast);
    bScrub=bWasScrubbing;
    bHolding=bPause;
    if (T<0.f)
    {
        if (Lead>=0.f) {if(Mode==3 && ObjectFX) ObjectFX->Rearm();else Target->Rearm();}
        Lead=T;
    }
    else
    {
        T=FMath::Min(T,Duration()-.001f);
        if (Lead<0.f) Impact(T);
        else SeekSubject(T,bHolding?0.f:Speed);
    }
    UpdatePose();
}

void ALabMode::StartRack(bool bAllAtOnce)
{
    ResetState();
    bLaunched=true; bBurstTogether=bAllAtOnce; SeekPos=0;
    RackStep();
}

void ALabMode::RackStep()
{
    if (!bLaunched || bHolding) return;
    const double Start=FPlatformTime::Seconds();
    const int32 Before=Considered;
    while (Considered<Rack.Num() && (bBurstTogether || SeekPos>=Considered*.085f))
    {
        const int32 I=(Considered*5+1)%Rack.Num();
        ABurstLiteProp* A=Rack[I];
        A->Strike(A->GetActorLocation()+FVector(-29,0,41),FVector(1,.4,.1),Strength*.83f,761+I*53);
        const FBurstReport R=A->GetLastReport();
        if (R.Outcome==EBurstOutcome::Played)
        {
            ++Played;
            if (R.Detail!=Tier) ++Reduced;
            A->SetPlayback(0.f,Speed);
            Report.ShellPieces+=R.ShellPieces;
            Report.Chips+=R.Chips;
            Report.Sections+=R.Sections;
            Report.Vertices+=R.Vertices;
            Report.Triangles+=R.Triangles;
        }
        ++Considered;
    }
    if (Before!=Considered) LastBuildMs=FMath::Max(LastBuildMs,float((FPlatformTime::Seconds()-Start)*1000.));
}

void ALabMode::UpdatePose()
{
    const float T=Age();
    const bool bHammer=bLaunched && (Mode==0 || (Mode==3 && (Style==1 || Style==3))) && T<.293f;
    const bool bRound=bLaunched && (Mode==1 || (Mode==3 && Style==2)) && T<.088f;
    Hammer->SetVisibility(bHammer);
    Round->SetVisibility(bRound);
    Shade->SetVisibility(Mode!=2 && (!bLaunched || T<.038f));
    if (bHammer)
    {
        const double Wind=FMath::Clamp(-T/.32f,0.f,1.f);
        // Brief compression at contact. Swing and rebound follow separate arcs.
        // Keep the far end of the grip out of frame even at off-centre strikes.
        const double Back=FMath::Clamp((T-.012f)/.281f,0.f,1.f);
        const double Arc=FMath::Sin(Wind*UE_HALF_PI);
        const double Bounce=FMath::Sin(Back*UE_HALF_PI);
        const FVector Eye=Camera->GetActorLocation(), F=Camera->GetActorForwardVector();
        const FVector R=Camera->GetActorRightVector(), U=Camera->GetActorUpVector();
        const FVector Start=Eye+F*249.+R*223.+U*132.;
        const FVector Away=Eye+F*241.+R*251.-U*64.;
        const FVector Tip=FMath::Lerp(FMath::Lerp(Hit,Start,Arc),Away,Bounce)+U*(38.*FMath::Sin(Back*UE_PI));
        const FVector Hand=Eye+F*221.+R*218.-U*84.;
        const FVector Aim=Incoming+U*(Wind*.94+Back*.62);
        const FRotator Pose=FRotationMatrix::MakeFromZX(Tip-Hand,Aim).Rotator();
        Hammer->SetWorldLocationAndRotation(Tip,Pose);
    }
    if (bRound)
        Round->SetWorldLocationAndRotation(Hit+Incoming*(T*3460.),Incoming.Rotation());
}

void ALabMode::UpdateCamera()
{
    FVector AimPoint=Mode==3 ? FVector(0,0,Model==0?53.:Model==3?71.:67.) : Mode==0 ? FVector(0,0,85) : (Mode==1 ? FVector(0,0,64) : FVector(0,0,40));
    float Range=(Mode==3?(Model==0?397.f:Model==3?448.f:370.f):Mode==0?437.f:(Mode==1?356.f:595.f))*Zoom;
    const float Angle=Mode==2 ? 25.f:Tilt;
    FRotator Rot(-Angle,Yaw,0.f);
    const float T=Age();
    if(Mode==3 && bLaunched && bCameraKick && T>0)
    {
        // Keep large, rising fragments in view. Time-based, so holding or scrubbing a pose is repeatable.
        const bool bLift=Style==4;
        const float Move=FMath::SmoothStep(0.f,bLift?.36f:.19f,T);
        const float Height=bLift?94.f:Style==0?29.f:17.f;
        AimPoint.Z+=Height*Move*(1.-FMath::SmoothStep(bLift?.53f:.27f,bLift?1.20f:.98f,T));
        Range*=1.f+Move*(bLift?.61f:Style==0?.29f:.21f);
    }
    const float Kick=(bCameraKick && bLaunched && Mode!=2 && T>=0.f) ? FMath::Exp(-16.f*T)*Strength:0.f;
    const FVector Position=AimPoint-Rot.Vector()*Range;
    Rot.Roll=Kick*.92f*FMath::Cos(T*82.f);
    Rot.Pitch+=Kick*1.04f*FMath::Sin(87.f*T);
    Rot.Yaw+=Kick*.49f*FMath::Sin(113.f*T);
    const FVector Travel=Rot.Vector()*(-5.5f*Kick);
    Camera->SetActorLocationAndRotation(Position+Travel,Rot);
    const float Fov=54.f+1.3f*Kick;
    const float Actual=FMath::RadiansToDegrees(2.f*FMath::Atan(FMath::Tan(FMath::DegreesToRadians(Fov*.5f))*FMath::Max(1.f,ViewW/ViewH*.5625f)));
    Camera->GetCameraComponent()->SetFieldOfView(Actual);
}

void ALabMode::Tick(float DT)
{
    Super::Tick(DT);
    if (!bReady) return;
    if(Mode==3 && ObjectFX && ObjectReport.bBuilding && !ObjectFX->GetLastReport().bBuilding)
    {
        ObjectReport=ObjectFX->GetLastReport();
        Report=ObjectReport.Burst;
    }
    const double Now=FPlatformTime::Seconds();
    if (LastFrameStart>0.) FrameMS=FMath::Lerp(FrameMS,FMath::Min(200.f,float(1000.*(Now-LastFrameStart))),.08f);
    LastFrameStart=Now;
    WarningTime=FMath::Max(0.f,WarningTime-DT);
    if (!Job.IsEmpty()) {LabTick(); if(Job!=TEXT("Input") && Job!=TEXT("ObjectInput")) return;}
    if (bLaunched && !bHolding)
    {
        if (Mode==2)
        {
            SeekPos+=DT*Speed;
            RackStep();
            if (bLoop && SeekPos>3.86f) StartRack(bBurstTogether);
        }
        else if (Lead<0.f)
        {
            Lead+=DT*Speed;
            if (Lead>=0.f) Impact(Lead);
        }
        else if (bLoop && SubjectState()==EBurstState::Spent &&
                 (GetWorld()->GetTimeSeconds()-LaunchStamp)>(Duration()+.57f)/Speed)
            Request(Hit,true);
    }
    UpdateCamera();
    UpdatePose();
}

void ALabController::PostProcessInput(const float DeltaSeconds,const bool bGamePaused)
{
    Super::PostProcessInput(DeltaSeconds,bGamePaused);
    if (ALabMode* M=GetWorld()->GetAuthGameMode<ALabMode>()) M->Controls(DeltaSeconds);
}

void ALabMode::Warn(const FString& Msg)
{
    Warning=Msg; WarningTime=1.45f;
}

void ALabMode::ClickUI()
{
    if (bShowUI)
    {
        const float Mid=ViewW*.5f;
        if (MouseY>23 && MouseY<87 && FMath::Abs(MouseX-Mid)<324.f)
        {
            Select(FMath::Clamp(int32((MouseX-Mid+324.f)/162.f),0,3));
            return;
        }
        if (MouseY<104.f)
        {
            if (MouseX>ViewW-225.f) {Tier=EBurstDetail((int32(Tier)+1)%3);ResetState();}
            return;
        }
        if(Mode==3 && MouseX>=30.f && MouseX<=288.f && MouseY>106 && MouseY<408)
        {
            if(MouseY<159) SetStyle((Style+1)%5);
            else SetStyle(FMath::Clamp(int32((MouseY-159.f)/48.f),0,4));
            return;
        }
        if(Mode==3 && MouseX>ViewW-289 && MouseY>106 && MouseY<239)
        {
            if(MouseY<170) CycleObject((Model+1)%4);
            else SwitchFinish();
            return;
        }
        if (MouseY>ViewH-123.f && MouseY<ViewH-20.f && FMath::Abs(MouseX-Mid)<602.f)
        {
            if (MouseY>ViewH-70.f)
            {
                const float At=MouseX-Mid;
                if (At<-430.f) { if (Mode==2) StartRack(false); else Warn(TEXT("点击物体表面的任意位置")); }
                else if (At<-278.f) { if (Mode==2) StartRack(true); else Request(Bullseye()); }
                else if (At<-168.f) ResetState();
                else if (At<-63.f) {bSlow=!bSlow;ApplyRate();}
                else if (At<43.f) TogglePause();
                else if (At<166.f) {Yaw=FMath::Clamp(Yaw+24.f,-68.f,68.f); if (Yaw>=68.f) Yaw=-48.f;}
                else if (At<294.f)
                {
                    if (Mode==2) {Tier=EBurstDetail((int32(Tier)+1)%3);ResetState();}
                    else Request(bHasLast ? Hit : Bullseye(),true);
                }
                else if (At<423.f) bStats=!bStats;
                else bShowUI=false;
                return;
            }
            if (Mode!=2 && MouseY<ViewH-64.f && MouseX>=Mid-461 && MouseX<=Mid+461)
            {
                bScrub=true;
                ChangeTime(FMath::Clamp((MouseX-Mid+461.f)/922.f,0.f,1.f)*Duration(),true);
            }
            else if(MouseY<ViewH-64.f && MouseX<Mid-461) TogglePause();
            else if(MouseY<ViewH-64.f && MouseX>Mid+461) {bSlow=!bSlow;ApplyRate();}
            return;
        }
    }
    if (Mode==2) StartRack(false);
    else if (bHover) Request(MousePoint);
    else Warn(Mode==0?TEXT("请点击窗框内的玻璃"):Mode==3?TEXT("请点击物体或按空格键"):TEXT("请点击瓶身或按空格键"));
}

void ALabMode::Controls(float DT)
{
    if (!bReady || (!Job.IsEmpty() && Job!=TEXT("Input") && Job!=TEXT("ObjectInput"))) return;
    const auto Press=[this](FKey Key){return PC->WasInputKeyJustPressed(Key);};
    const auto Down=[this](FKey Key){return PC->IsInputKeyDown(Key);};
    int32 W,H;
    PC->GetViewportSize(W,H);
    if (W>0 && H>0)
    {
        UIMult=FMath::Min(W/1600.f,H/900.f);
        ViewW=W/UIMult; ViewH=H/UIMult;
    }
    float PX=0,PY=0;
    bHover=PC->GetMousePosition(PX,PY) && Aim(PX,PY,MousePoint);
    MouseX=PX/UIMult; MouseY=PY/UIMult;
    if (Press(EKeys::One)) Select(0);
    if (Press(EKeys::Two)) Select(1);
    if (Press(EKeys::Three)) Select(2);
    if (Press(EKeys::Four)) Select(3);
    if (Press(EKeys::Tab)) Select((Mode+1)%4);
    if(Mode==3)
    {
        if(Press(EKeys::Z)) CycleObject((Model+1)%4);
        if(Press(EKeys::E)) SetStyle((Style+1)%5);
        if(Press(EKeys::M)) SwitchFinish();
    }
    if (Press(EKeys::R)) ResetState();
    if (Press(EKeys::H)) bShowUI=!bShowUI;
    if (Press(EKeys::F1)) {bStats=!bStats; bShowUI=true;}
    if (Press(EKeys::Q)) {Tier=EBurstDetail((int32(Tier)+1)%3);ResetState();}
    if (Press(EKeys::S)) {bSlow=!bSlow; ApplyRate();}
    if (Press(EKeys::P)) TogglePause();
    if (Press(EKeys::K)) {bCameraKick=!bCameraKick;Warn(bCameraKick?TEXT("冲击震动开启"):TEXT("冲击震动关闭"));}
    if (Press(EKeys::L)) {bLoop=!bLoop;Warn(bLoop?TEXT("循环重放开启"):TEXT("循环重放关闭"));}
    if (Press(EKeys::F)) { if(Mode==2) StartRack(true); else Request(bHasLast ? Hit : Bullseye(),true); }
    if (Press(EKeys::SpaceBar)) Request(Bullseye());
    if (Press(EKeys::LeftMouseButton)) ClickUI();
    if (!Down(EKeys::LeftMouseButton)) bScrub=false;
    if (bScrub)
        ChangeTime(FMath::Clamp((MouseX-ViewW*.5f+461.f)/922.f,0.f,1.f)*Duration(),true);
    if (Press(EKeys::Left) || Press(EKeys::Right))
        ChangeTime(FMath::Max(0.f,Age()+(Press(EKeys::Right)?1.f:-1.f)/60.f),true);
    const int32 Scroll=int32(Press(EKeys::MouseScrollUp))-int32(Press(EKeys::MouseScrollDown));
    if (Scroll || Press(EKeys::Equals) || Press(EKeys::Hyphen))
    {
        Strength=FMath::Clamp(Strength+.10f*(Scroll+int32(Press(EKeys::Equals))-int32(Press(EKeys::Hyphen))),.4f,1.8f);
        Warn(FString::Printf(TEXT("下次冲击强度  %.1f x"),Strength));
    }
    Yaw=FMath::Clamp(Yaw+52.f*DT*(int32(Down(EKeys::D))-int32(Down(EKeys::A))),-68.f,68.f);
    Tilt=FMath::Clamp(Tilt+35.f*DT*(int32(Down(EKeys::Up))-int32(Down(EKeys::Down))),-4.f,45.f);
    if (Press(EKeys::W)) {Yaw=Mode==3?17.f:Mode==1?9.f:6.f; Tilt=Mode==3?13.f:Mode==1?8.f:6.f; Zoom=1;}
    PC->CurrentMouseCursor=bShowUI ? EMouseCursor::Default : EMouseCursor::None;
    if (Press(EKeys::Escape) && GetWorld()->WorldType==EWorldType::Game) FPlatformMisc::RequestExit(false);
}
