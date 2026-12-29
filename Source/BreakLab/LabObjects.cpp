#include "LabMode.h"
#include "LabModels.h"
#include "BurstLiteBudget.h"
#include "Components/SceneComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#if WITH_EDITOR
#include "StaticMeshCompiler.h"
#endif
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

void ALabMode::DeleteObject()
{
    if(IsValid(ObjectFX)) ObjectFX->FinishBurst();
    if(IsValid(Workpiece)) Workpiece->Destroy();
    ObjectFX=nullptr; Workpiece=nullptr;
    AimTriangles.Reset();
}

void ALabMode::MakeObject()
{
    using namespace LabModels;
    DeleteObject();
    Workpiece=GetWorld()->SpawnActor<AActor>();
    auto* Root=NewObject<USceneComponent>(Workpiece,TEXT("Origin"));
    Workpiece->SetRootComponent(Root);
    Root->RegisterComponent();
    auto* Mat=LoadObject<UMaterialInterface>(nullptr,TEXT("/BurstLite/Examples/M_BL_Decor.M_BL_Decor"));
    const auto Add=[this,Root,Mat](FName Name,LabModels::Workpiece Type,FVector Location,FVector Scale)
    {
        FProcMeshSection Source;
        Make(Source,Type);
        const FTransform T(FQuat::Identity,Location,Scale);
        for(uint32 Index:Source.ProcIndexBuffer) AimTriangles.Add(T.TransformPosition(Source.ProcVertexBuffer[Index].Position));
        const bool bStatic=Type==LabModels::Workpiece::Chest || Type==LabModels::Workpiece::Wheel;
        UPrimitiveComponent* P=nullptr;
        if(bStatic)
        {
            auto* Component=NewObject<UStaticMeshComponent>(this->Workpiece,Name);
            const TCHAR* File=Type==LabModels::Workpiece::Chest?
                TEXT("/BurstLite/Examples/SM_SealedChest.SM_SealedChest"):TEXT("/BurstLite/Examples/SM_JadeWheel.SM_JadeWheel");
            UStaticMesh* Shape=LoadObject<UStaticMesh>(nullptr,File);
#if WITH_EDITOR
            if(Shape && Shape->IsCompiling()) FStaticMeshCompilingManager::Get().FinishCompilation({&Shape,1});
#endif
            Component->SetStaticMesh(Shape);
            P=Component;
        }
        else
        {
            auto* Component=NewObject<UProceduralMeshComponent>(this->Workpiece,Name);
            Component->SetProcMeshSection(0,Source);
            P=Component;
        }
        P->SetupAttachment(Root);
        P->SetRelativeTransform(T);
        P->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        P->SetCollisionResponseToAllChannels(ECR_Block);
        P->SetGenerateOverlapEvents(false);
        P->SetCastShadow(false);
        P->SetMaterial(0,Mat);
        P->SetCanEverAffectNavigation(false);
        P->RegisterComponent();
    };
    switch(Model)
    {
        case 0: Add(TEXT("Chest"),LabModels::Workpiece::Chest,FVector(0,0,1.5),FVector(1));break;
        case 1: Add(TEXT("Wheel"),LabModels::Workpiece::Wheel,FVector(0,0,0),FVector(1));break;
        case 2: Add(TEXT("Lantern"),LabModels::Workpiece::Lantern,FVector(0,0,0),FVector(1));break;
        default:
            Add(TEXT("Stand"),LabModels::Workpiece::Stand,FVector(0,0,0),FVector(1.,1.,.46));
            Add(TEXT("Wheel"),LabModels::Workpiece::Wheel,FVector(0,0,54),FVector(.75));
            for(int32 I=0;I<2;++I)
                Add(I?TEXT("East"):TEXT("West"),LabModels::Workpiece::Beacon,FVector(0,I?57.:-57.,54),FVector(.298));
            break;
    }
    ObjectFX=UBurstLiteLibrary::GetOrAddBurstLite(Workpiece);
    if(!ObjectFX) return;
    ObjectFX->Pattern=EBurstPattern(Style);
    ObjectFX->Detail=Tier;
    ObjectFX->Finish=bOriginal?EBurstFinish::Original:EBurstFinish::GPU;
    ObjectFX->bTraceFloor=false;
    // Frame captures and geometry unit checks need a result available in the same call.
    ObjectFX->bAsyncBuild=Job.IsEmpty() || Job==TEXT("ObjectInput");
    ObjectFX->GrainAxis=Model==0?FVector::RightVector:FVector::UpVector;
    ObjectFX->DamageThreshold=6;
    ObjectFX->DamageSeed=137;
}

bool ALabMode::AimObject(FVector O,FVector Direction,FVector& At) const
{
    // Pick the visible shell, including holes, with no dependence on simple collision hulls.
    const FVector D=Direction.GetSafeNormal();
    double Best=100000.;
    for(int32 I=2;I<AimTriangles.Num();I+=3)
    {
        const FVector A=AimTriangles[I-2],AB=AimTriangles[I-1]-A,AC=AimTriangles[I]-A;
        const FVector H=D.Cross(AC);
        const double Det=AB.Dot(H);
        if(FMath::Abs(Det)<1.e-8) continue;
        const FVector Q=O-A;
        const double U=Q.Dot(H)/Det;
        if(U<0. || U>1.) continue;
        const FVector Cross=Q.Cross(AB);
        const double V=D.Dot(Cross)/Det;
        if(V<0. || U+V>1.) continue;
        const double T=AC.Dot(Cross)/Det;
        if(T>=0 && T<Best) Best=T;
    }
    if(Best>=100000.) return false;
    At=O+D*Best;
    return true;
}

void ALabMode::SetStyle(int32 NewStyle)
{
    Style=FMath::Clamp(NewStyle,0,4);
    if(Mode==3) ResetState();
}
void ALabMode::CycleObject(int32 Index)
{
    Model=FMath::Clamp(Index,0,3);
    Select(3);
}
void ALabMode::SwitchFinish()
{
    bOriginal=!bOriginal;
    ResetState();
}
EBurstState ALabMode::SubjectState() const
{
    return Mode==3 && ObjectFX?ObjectFX->GetBurstState():Target->GetBurstState();
}
float ALabMode::Duration() const
{
    return Mode==3 && ObjectFX?ObjectFX->Lifetime:Target->Lifetime;
}
bool ALabMode::SeekSubject(float Seconds,float Rate)
{
    return Mode==3 && ObjectFX?ObjectFX->SetPlayback(Seconds,Rate):Target->SetPlayback(Seconds,Rate);
}

void ALabMode::SetObjectPose(int32 Index,int32 Kind,float T,float View,bool bMaterials,int32 Salt)
{
    const bool bDifferent=Mode!=3 || Model!=Index || Style!=Kind || bOriginal!=bMaterials;
    Style=Kind; bOriginal=bMaterials;
    if(Mode!=3 || Model!=Index) CycleObject(Index);
    else if(bDifferent) ResetState();
    Yaw=View;
    UpdateCamera();
    const float Swing=(Kind==1 || Kind==3)?.32f:Kind==2?.10f:.01f;
    if(T<-Swing)
    {
        if(bLaunched) ResetState();
        return;
    }
    if(!bLaunched || Seed!=Salt || SubjectState()==EBurstState::Spent)
    {
        ResetState();
        Request(Bullseye());
        Seed=Salt;
    }
    bHolding=true;
    if(T<0)
    {
        if(Lead>=0) ObjectFX->Rearm();
        Lead=T;
    }
    else if(Lead<0) Impact(T);
    else SeekSubject(T,0.f);
    // LabTick applies the camera and the impact proxy after selecting the pose.
}

void ALabMode::ObjectShots()
{
    struct FShot {int32 Subject,Effect;float T,Y;bool Original,UI;const TCHAR* Name;};
    const FShot Frames[]={
        {0,0,-.6f,17,false,true,TEXT("U01-Chest")},
        {0,0,.156f,17,false,false,TEXT("U02-Blast")},
        {0,0,.124f,17,false,true,TEXT("U03-BlastUI")},
        {0,1,.178f,-14,false,false,TEXT("U04-Shatter")},
        {0,2,.138f,34,false,false,TEXT("U05-Pierce")},
        {0,3,.147f,17,false,false,TEXT("U06-Splinter")},
        {0,4,.385f,-20,false,false,TEXT("U07-Lift")},
        {0,0,.118f,17,true,false,TEXT("U08-Material")},
        {1,1,-.6f,19,false,true,TEXT("U09-Wheel")},
        {1,1,.102f,19,false,false,TEXT("U10-Jade")},
        {1,2,.121f,10,true,false,TEXT("U11-RingExit")},
        {2,3,-.6f,16,true,true,TEXT("U12-Lantern")},
        {2,3,.133f,16,true,false,TEXT("U13-LanternSplit")},
        {2,4,.291f,15,false,false,TEXT("U14-LanternLift")},
        {3,0,-.6f,11,true,true,TEXT("U15-Assembly")},
        {3,0,.106f,11,true,true,TEXT("U16-AssemblyBurst")},
        {3,0,.160f,11,true,false,TEXT("U17-AssemblyFlight")},
        {0,0,1.45f,-8,true,false,TEXT("U18-Landed")}
    };
    const int32 N=FrameNo-18,K=N/7,Step=N%7;
    if(K>=int32(UE_ARRAY_COUNT(Frames))) {FinishRun();return;}
    const auto& F=Frames[K];
    if(Step==0)
    {
        bShowUI=F.UI;
        bStats=K==15;
        if(N==0) Table=TEXT("file,model,preset,original,source,read,proxy,tri_in,main,chips,sections,tri_out,original_groups,ms\n");
        SetObjectPose(F.Subject,F.Effect,F.T,F.Y,F.Original);
        const bool bHit=F.T>=0;
        Check(SubjectState()==(bHit?EBurstState::Flying:EBurstState::Intact),F.Name);
        const auto& A=ObjectReport;
        if(bHit)
        {
            Check(A.ReadMeshes>0 && !A.ProxyMeshes && Report.ShellPieces>1,TEXT("uses actual source geometry"));
            if(F.Original) Check(A.OriginalMaterialSections>0,TEXT("original material retained"));
        }
        Table+=FString::Printf(TEXT("%s,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.4f\n"),F.Name,F.Subject,F.Effect,
            int32(F.Original),int32(A.Source),A.ReadMeshes,A.ProxyMeshes,A.SourceTriangles,Report.ShellPieces,
            Report.Chips,Report.Sections,Report.Triangles,A.OriginalMaterialSections,LastBuildMs);
    }
    if(Step==5) Capture(F.Name);
}

void ALabMode::ObjectMovie()
{
    const int32 I=FrameNo-18;
    bShowUI=false;
    if(I>=600){FinishRun();return;}
    const int32 Segment=I/100,J=I%100;
    const int32 Subjects[]={0,1,0,2,1,3};
    const int32 Styles[]={0,1,2,3,4,0};
    const bool Original=Segment==3 || Segment==5;
    if(J==0) ResetState();
    float AgeSec;
    if(J<25) AgeSec=(J-25)/(Segment==2?173.f:47.f);
    else if(J<70) AgeSec=(J-25)*(Segment==4?.009f:.0043f);
    else AgeSec=45.f*(Segment==4?.009f:.0043f)+(J-70)/24.f;
    const float View=(Segment%2==0?28.f:-21.f)+(Segment%2==0?-1.f:1.f)*J*.23f;
    SetObjectPose(Subjects[Segment],Styles[Segment],AgeSec,View,Original,991+Segment*17);
    if(J==34) Check(SubjectState()==EBurstState::Flying,TEXT("movie hit"));
    Capture(FString::Printf(TEXT("frame%04d"),I));
}
