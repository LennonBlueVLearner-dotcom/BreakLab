#include "BurstLiteDebris.h"
#include "BurstLiteBudget.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Engine/World.h"
#include "TimerManager.h"

ABurstLiteDebris::ABurstLiteDebris()
{
    PrimaryActorTick.bCanEverTick=true;
    PrimaryActorTick.bStartWithTickEnabled=false;
    PrimaryActorTick.TickGroup=TG_PostPhysics;
    SetCanBeDamaged(false);
    Mesh=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("BurstBatch"));
    SetRootComponent(Mesh);
    Mesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Mesh->SetGenerateOverlapEvents(false);
    Mesh->SetCanEverAffectNavigation(false);
    Mesh->SetCastShadow(false);
    Mesh->SetReceivesDecals(false);
    Mesh->ComponentTags.Add(TEXT("BurstIgnore"));
}

void ABurstLiteDebris::SetupFlight(UMaterialInterface* Material)
{
    Flight=UMaterialInstanceDynamic::Create(Material,this);
    Flight->SetVectorParameterValue(TEXT("WorldUp"),FLinearColor(0,0,1,0));
    Flight->SetScalarParameterValue(TEXT("Life"),Duration);
    Flight->SetScalarParameterValue(TEXT("Depth"),Plane);
}

void ABurstLiteDebris::Start(BurstObject::FOutput&& Data,UMaterialInterface* SurfaceMaterial,
    UMaterialInterface* AccentMaterial,float Life,float Depth,int32 Reservation)
{
    Duration=Life;
    Plane=Depth;
    Reserved=Reservation;
    int32 Slot=0;
    if(!Data.GPU.Main.ProcIndexBuffer.IsEmpty())
    {
        SetupFlight(SurfaceMaterial);
        Mesh->SetMaterial(Slot,Flight);
        Mesh->SetProcMeshSection(Slot++,Data.GPU.Main);
    }
    if(Data.GPU.Accents && AccentMaterial)
    {
        Accents=UMaterialInstanceDynamic::Create(AccentMaterial,this);
        Mesh->SetMaterial(Slot,Accents);
        Mesh->SetProcMeshSection(Slot++,Data.GPU.Accent);
    }
    FirstGroup=Slot;
    Groups=MoveTemp(Data.Original);
    if(!Groups.IsEmpty())
    {
        Motion=MoveTemp(Data.Motion);
        Poses.SetNum(Motion.Num());
        for(auto& G: Groups)
        {
            Mesh->SetMaterial(Slot,G.Material);
            Mesh->SetProcMeshSection(Slot++,G.Mesh);
            const int32 Num=G.Ids.Num();
            G.Positions.SetNumUninitialized(Num);
            G.Normals.SetNumUninitialized(Num);
            G.Tangents.SetNum(Num);
        }
    }
    Seek(0,1);
}

void ABurstLiteDebris::StartBackground(BurstObject::FInput&& Input,UMaterialInterface* SurfaceMaterial,UMaterialInterface* AccentMaterial,
    float Life,int32 Reservation,UBurstLiteComponent* OwnerFX,double RequestTime)
{
    check(!Input.bOriginal && IsInGameThread());
    RequestedAt=RequestTime;
    Source=OwnerFX;
    BurstObject::FOutput Flash;
    BurstObject::ImpactLayer(Input,Flash);
    auto& Report=OwnerFX->Report;
    Report.bBuilding=true;
    Report.bBackground=true;
    BurstObject::Describe(Flash,Report);
    const float Depth=float(Input.Spec.Depth);
    // No UObjects are read on a worker. Material parameters were already sampled by Gather.
    for(auto& M:Input.Slots){M.Material=nullptr; M.bTransfer=false;}
    Input.Spec.Tuning.bAccents=false;
    Pending=MakeShared<FWork,ESPMode::ThreadSafe>();
    Pending->Input=MoveTemp(Input);
    WorkTask=UE::Tasks::Launch(UE_SOURCE_LOCATION,[Work=Pending]()
    {
        const double At=FPlatformTime::Seconds();
        BurstObject::Fracture(Work->Input,Work->Result);
        Work->Input={};
        Work->GeometryMs=float(1000.*(FPlatformTime::Seconds()-At));
    });
    Plane=Depth;
    Duration=Life;
    SetupFlight(SurfaceMaterial);
    Start(MoveTemp(Flash),SurfaceMaterial,AccentMaterial,Life,Depth,Reservation);
}

void ABurstLiteDebris::HideShells()
{
    if(Source.IsValid())
        for(const auto& Part:DeferredHide)
            if(auto* P=Part.Get()) P->SetHiddenInGame(true,false);
    DeferredHide.Reset();
}

void ABurstLiteDebris::CommitBackground()
{
    if(!Pending || !WorkTask.IsCompleted()) return;
    TRACE_CPUPROFILER_EVENT_SCOPE(BurstLite_SubmitReadyMesh);
    const double At=FPlatformTime::Seconds();
    auto Completed=MoveTemp(Pending);
    SetActorTickEnabled(false);
    auto& Out=Completed->Result;
    const int32 Actual=Out.GPU.Pieces+Out.GPU.Chips;
    if(Actual<=0 || Out.GPU.Main.ProcIndexBuffer.IsEmpty())
    {
        Expire();
        return;
    }
    check(Actual<=Reserved);
    if(auto* B=GetWorld()->GetSubsystem<UBurstLiteBudget>()) B->Counters.ActivePieces-=Reserved-Actual;
    Reserved=Actual;
    Mesh->SetMaterial(FirstGroup,Flight);
    Mesh->SetProcMeshSection(FirstGroup,Out.GPU.Main);
    HideShells();
    if(auto* C=Source.Get(); C && C->Active==this)
    {
        auto& Report=C->Report;
        BurstObject::Describe(Out,Report);
        Report.bBuilding=false;
        Report.GeometryMs=Completed->GeometryMs;
        const double Now=FPlatformTime::Seconds();
        Report.CommitMs=float(1000.*(Now-At));
        Report.ReadyMs=float(1000.*(Now-RequestedAt));
        const auto Snapshot=Report.Burst;
        C->OnFragmentsReady.Broadcast(Snapshot);
    }
}

float ABurstLiteDebris::Age() const
{
    return FMath::Clamp(Offset+float(GetWorld()->GetTimeSeconds()-StartTime)*Speed,0.f,Duration);
}

bool ABurstLiteDebris::Seek(float Seconds,float Rate)
{
    if (Reserved<=0 || Rate<0 || !FMath::IsFinite(Seconds) || !FMath::IsFinite(Rate)) return false;
    if (Seconds>=Duration) {Expire();return true;}
    StartTime=GetWorld()->GetTimeSeconds();
    Offset=FMath::Max(0.f,Seconds);
    Speed=Rate>0.f? FMath::Clamp(Rate,.01f,5.f) : 0.f;
    const FLinearColor Clock(float(StartTime),Speed,Offset,0);
    if (Flight) Flight->SetVectorParameterValue(TEXT("Clock"),Clock);
    if (Accents) Accents->SetVectorParameterValue(TEXT("Clock"),Clock);
    SetActorTickEnabled(Pending.IsValid() || (!Groups.IsEmpty() && Speed>0.f));
    if(!Groups.IsEmpty()) Animate(Offset);
    GetWorldTimerManager().ClearTimer(Timer);
    if (Speed>0) GetWorldTimerManager().SetTimer(Timer,this,&ABurstLiteDebris::Expire,(Duration-Offset)/Speed,false);
    return true;
}

void ABurstLiteDebris::Tick(float DeltaSeconds)
{
    Super::Tick(DeltaSeconds);
    if(Pending) { CommitBackground(); return; }
    if(!Groups.IsEmpty() && Reserved>0) Animate(Age());
}

void ABurstLiteDebris::Animate(float Seconds)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BurstLite_OriginalMaterialMotion);
    // Match MaterialSource/Flight.hlsl so original exterior materials meet the GPU caps.
    for(int32 I=0;I<Motion.Num();++I)
    {
        const auto& M=Motion[I];
        FPose& Pose=Poses[I];
        const double T=FMath::Max(0.,Seconds-M.Delay);
        const FVector& V=M.Velocity;
        FVector Axis(V.Y+71.,-V.X+107.,V.Z*.31+36.);
        Axis+=FVector(5.1,-3.7,2.)*M.Spin;
        Pose.Rotation=FQuat(Axis.GetSafeNormal(1.e-12,FVector::UpVector),M.Spin*FMath::Min(T,.82));
        const double H=FMath::Max(0.,M.Pivot.Z+Plane);
        const double Fall=FMath::Sqrt(V.Z*V.Z+1960.*H);
        const double First=FMath::Max(0.,(V.Z+Fall)/980.);
        const double Rebound=Fall*.255,Interval=Rebound*(2./980.);
        const double A=FMath::Min(T,First);
        const double B=FMath::Clamp(T-First,0.,Interval);
        const double C=FMath::Clamp(T-First-Interval,0.,Interval*.25);
        const double L=A/(1.+.58*A)+.26*B+.09*C;
        Pose.Travel=FVector(V.X*L,V.Y*L,A*(V.Z-490.*A)+B*(Rebound-490.*B)+C*(.25*Rebound-490.*C));
        const double Rest=FMath::SmoothStep(First,First+.17,T);
        Pose.Fade=1.-FMath::SmoothStep(Duration*(.69+FMath::Frac(FMath::Abs(M.Spin)*1.813)*.16),double(Duration),double(Seconds));
        Pose.Flatten=1.-.86*Rest;
        Pose.Floor=M.Pivot.Z-H+FMath::Min(.45,H)*Rest*Pose.Fade;
        Pose.Pivot=M.Pivot;
    }
    static const TArray<FVector2D> NoUV;
    static const TArray<FColor> NoColors;
    int32 Index=FirstGroup;
    for(auto& G:Groups)
    {
        for(int32 I=0;I<G.Ids.Num();++I)
        {
            const auto& V=G.Mesh.ProcVertexBuffer[I];
            const FPose& P=Poses[G.Ids[I]];
            FVector Arm=P.Rotation.RotateVector(V.Position-P.Pivot)*P.Fade;
            Arm.Z*=P.Flatten;
            FVector& Position=G.Positions[I];
            Position=P.Pivot+P.Travel+Arm;
            Position.Z=FMath::Max(P.Floor,Position.Z);
            G.Normals[I]=P.Rotation.RotateVector(V.Normal);
            G.Tangents[I]=FProcMeshTangent(P.Rotation.RotateVector(V.Tangent.TangentX),V.Tangent.bFlipTangentY);
        }
        Mesh->UpdateMeshSection(Index++,G.Positions,G.Normals,NoUV,NoColors,G.Tangents);
    }
}

void ABurstLiteDebris::Expire()
{
    if(!IsActorBeingDestroyed()) Destroy();
}

void ABurstLiteDebris::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(Timer);
    if(Reserved>0)
    {
        if(auto* B=GetWorld()->GetSubsystem<UBurstLiteBudget>()) B->Release(Reserved);
        Reserved=0;
    }
    if(Pending)
    {
        // Jobs have no game-thread dependencies. Drain before a level unload or immediate reset.
        if(Reason==EEndPlayReason::Destroyed) HideShells();
        WorkTask.Wait();
        Pending.Reset();
        if(auto* C=Source.Get(); C && C->Active==this) C->Report.bBuilding=false;
    }
    Super::EndPlay(Reason);
}
