#include "BurstLiteProp.h"
#include "BurstGeometry.h"
#include "BurstLiteBudget.h"
#include "Components/BoxComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

namespace
{
double Valid(double Input, double Min, double Max, double Fallback)
{
    return FMath::IsFinite(Input) ? FMath::Clamp(Input,Min,Max) : Fallback;
}

BurstGeo::FSpec Describe(const ABurstLiteProp& Prop)
{
    BurstGeo::FSpec S;
    S.ToWorld=Prop.GetActorTransform();
    S.bGlass=Prop.Body==EBurstBody::Window;
    S.Width=Valid(Prop.Width,10.,500.,140.);
    S.Height=Valid(Prop.Height,10.,500.,135.);
    S.Wall=Valid(Prop.Thickness,.1,FMath::Min(5.,.09*S.Width),.9);
    S.Depth=Valid(Prop.FloorDepth,0.,1000.,0.);
    S.Tier=FMath::Clamp(int32(Prop.Detail),0,2);
    S.Tuning=Prop.Tuning;
    S.Tuning.AxialScale=Valid(S.Tuning.AxialScale,0,2.5,1);
    S.Tuning.SpreadScale=Valid(S.Tuning.SpreadScale,0,2.5,1);
    S.Tuning.SpinScale=Valid(S.Tuning.SpinScale,0,2.5,1);
    S.Tuning.ExtraLift=Valid(S.Tuning.ExtraLift,-150,300,0);
    S.Tuning.DelayScale=Valid(S.Tuning.DelayScale,0,3,1);
    return S;
}

int32 DistanceTier(const UWorld* World, FVector At, float Range, int32 MaxTier)
{
    if (!(Range>0.f)) return MaxTier;
    double Nearest=MAX_dbl;
    for (auto It=World->GetPlayerControllerIterator();It;++It)
    {
        const APlayerController* PC=It->Get();
        if (!PC || !PC->IsLocalController()) continue;
        FVector P; FRotator Q;
        PC->GetPlayerViewPoint(P,Q);
        Nearest=FMath::Min(Nearest,FVector::DistSquared(At,P));
    }
    if (Nearest==MAX_dbl) return MaxTier;
    if (Nearest>FMath::Square(double(Range))) return INDEX_NONE;
    if (Nearest>FMath::Square(.65*Range)) return 0;
    if (Nearest>FMath::Square(.35*Range)) return FMath::Min(MaxTier,1);
    return MaxTier;
}
}

ABurstLiteProp::ABurstLiteProp()
{
    PrimaryActorTick.bCanEverTick=false;
    SetRootComponent(CreateDefaultSubobject<USceneComponent>(TEXT("Origin")));
    HitProxy=CreateDefaultSubobject<UBoxComponent>(TEXT("IntactCollision"));
    HitProxy->SetupAttachment(RootComponent);
    HitProxy->SetCollisionProfileName(TEXT("BlockAllDynamic"));
    HitProxy->SetGenerateOverlapEvents(false);
    Surface=CreateDefaultSubobject<UProceduralMeshComponent>(TEXT("Batch"));
    Surface->SetupAttachment(RootComponent);
    Surface->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    Surface->SetGenerateOverlapEvents(false);
    Surface->SetCanEverAffectNavigation(false);
    Surface->SetCastShadow(false);
    Surface->SetReceivesDecals(false);
#if WITH_EDITOR
    // Only for the isolated authoring commandlet. Referencing a material from a
    // native CDO would root its expressions before the script rebuilds the graph.
    if (IsRunningCommandlet() && FParse::Param(FCommandLine::Get(),TEXT("BurstAuthoring"))) return;
#endif
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> A(TEXT("/BurstLite/Art/M_BL_Pane.M_BL_Pane"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> B(TEXT("/BurstLite/Art/M_BL_Glaze.M_BL_Glaze"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> C(TEXT("/BurstLite/Art/M_BL_Flight.M_BL_Flight"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> D(TEXT("/BurstLite/Art/M_BL_Flare.M_BL_Flare"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> E(TEXT("/BurstLite/Art/M_BL_Crystal.M_BL_Crystal"));
    Pane=A.Object; Glaze=B.Object; Flight=C.Object; Flare=D.Object; Crystal=E.Object;
}

ABurstLiteVase::ABurstLiteVase()
{
    Body=EBurstBody::Vase;
    Width=92.f; Height=132.f; Thickness=1.85f;
}

void ABurstLiteProp::OnConstruction(const FTransform& Transform)
{
    Super::OnConstruction(Transform);
    if (State==EBurstState::Intact) RestoreBody();
}

void ABurstLiteProp::BeginPlay()
{
    Super::BeginPlay();
    // Placed actors may arrive with a serialized mesh but without transient material instances.
    if (State==EBurstState::Intact && (Surface->GetNumSections()==0 || (Body==EBurstBody::Vase && !ShellMI)))
        RestoreBody();
}

void ABurstLiteProp::RestoreBody()
{
    const BurstGeo::FSpec S=Describe(*this);
    HitProxy->SetRelativeLocation(FVector(0,0,S.Height*.5));
    HitProxy->SetBoxExtent(FVector(S.bGlass?FMath::Max(S.Wall*.5,1.):S.Width*.5,S.Width*.5,S.Height*.5));
    HitProxy->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
    if (GetNetMode()==NM_DedicatedServer) return;

    FProcMeshSection Section;
    BurstGeo::BuildBody(S,Section);
    if (!S.bGlass && Glaze)
    {
        if (!ShellMI) ShellMI=UMaterialInstanceDynamic::Create(Glaze,this);
        ShellMI->SetScalarParameterValue(TEXT("Height"),S.Height);
    }
    Surface->SetMaterial(0,S.bGlass?Pane.Get():ShellMI.Get());
    Surface->SetProcMeshSection(0,Section);
    Surface->SetVisibility(true);
}

void ABurstLiteProp::Rearm()
{
    if (State==EBurstState::Flying) FinishBurst();
    State=EBurstState::Intact;
    LastReport={};
    ActiveLife=0.f;
    RestoreBody();
}

bool ABurstLiteProp::AimRay(FVector WorldOrigin, FVector WorldDirection, FVector& WorldHit) const
{
    const BurstGeo::FSpec S=Describe(*this);
    FVector LocalHit;
    if (!BurstGeo::Ray(S,WorldOrigin,WorldDirection,LocalHit)) return false;
    WorldHit=S.ToWorld.TransformPosition(LocalHit);
    return true;
}

bool ABurstLiteProp::Strike(FVector WorldHit, FVector WorldDirection, float Strength, int32 Seed)
{
    if (State!=EBurstState::Intact || WorldHit.ContainsNaN() || WorldDirection.ContainsNaN() ||
        !FMath::IsFinite(Strength) || Strength<=0.f || !GetWorld() || !GetWorld()->IsGameWorld()) return false;
    BurstGeo::FSpec S=Describe(*this);
    if (S.ToWorld.GetScale3D().GetAbsMin()<.01) return false;
    S.Direction=WorldDirection.GetSafeNormal(1.e-8,GetActorForwardVector());
    S.Strength=Valid(Strength,.15,2.5,1.);
    S.Hit=BurstGeo::SurfacePoint(S,S.ToWorld.InverseTransformPosition(WorldHit));
    S.Seed=Seed;
    LastReport={};
    LastReport.ImpactPoint=S.ToWorld.TransformPosition(S.Hit);
    LastReport.Direction=S.Direction;
    LastReport.Seed=S.Seed;

    State=EBurstState::Spent;
    HitProxy->SetCollisionEnabled(ECollisionEnabled::NoCollision);
    UWorld* World=GetWorld();
    const int32 Requested=DistanceTier(World,LastReport.ImpactPoint,CullDistance,S.Tier);
    UBurstLiteBudget* Budget=World->GetSubsystem<UBurstLiteBudget>();
    if (GetNetMode()==NM_DedicatedServer) LastReport.Outcome=EBurstOutcome::Server;
    else if (Requested<0) LastReport.Outcome=EBurstOutcome::Distance;
    else if (!Flight) LastReport.Outcome=EBurstOutcome::MissingMaterial;
    else if (!Budget || (S.Tier=Budget->Reserve(S.bGlass,Requested,Reserved))==INDEX_NONE)
        LastReport.Outcome=EBurstOutcome::Budget;
    else
    {
        TRACE_CPUPROFILER_EVENT_SCOPE(BurstLite_BuildAndSubmit);
        S.Tuning.bAccents=S.Tuning.bAccents && IsValid(Flare);
        BurstGeo::FBatch Batch;
        BurstGeo::Fracture(S,Batch);
        ActiveLife=Valid(Lifetime,.45,5.,2.1);
        State=EBurstState::Flying;
        LastReport.Outcome=EBurstOutcome::Played;
        LastReport.Detail=EBurstDetail(S.Tier);
        LastReport.ShellPieces=Batch.Pieces;
        LastReport.Chips=Batch.Chips;
        LastReport.AccentShapes=Batch.Accents;
        LastReport.Sections=Batch.Accents?2:1;
        LastReport.Vertices=Batch.Main.ProcVertexBuffer.Num()+Batch.Accent.ProcVertexBuffer.Num();
        LastReport.Triangles=(Batch.Main.ProcIndexBuffer.Num()+Batch.Accent.ProcIndexBuffer.Num())/3;
        const bool bClear=S.bGlass && S.Tier>0 && bTranslucentGlass && Crystal;
        if (!FlightMI || bClear!=bCrystalActive)
            FlightMI=UMaterialInstanceDynamic::Create(bClear?Crystal.Get():Flight.Get(),this);
        bCrystalActive=bClear;
        if (Batch.Accents && !FlareMI) FlareMI=UMaterialInstanceDynamic::Create(Flare,this);
        const FVector Up=S.ToWorld.GetRotation().UnrotateVector(FVector::UpVector)*S.ToWorld.GetScale3D();
        FlightMI->SetVectorParameterValue(TEXT("WorldUp"),FLinearColor(Up.X,Up.Y,Up.Z,0));
        FlightMI->SetScalarParameterValue(TEXT("Life"),ActiveLife);
        FlightMI->SetScalarParameterValue(TEXT("Depth"),S.Depth);
        if (!bClear) FlightMI->SetScalarParameterValue(TEXT("Height"),S.Height);
        SetClock(0.f,1.f);
        Surface->SetMaterial(0,FlightMI);
        Surface->SetProcMeshSection(0,Batch.Main);
        if (Batch.Accents)
        {
            Surface->SetMaterial(1,FlareMI);
            Surface->SetProcMeshSection(1,Batch.Accent);
        }
        if (ImpactSound) UGameplayStatics::PlaySoundAtLocation(this,ImpactSound,LastReport.ImpactPoint);
    }
    if (State==EBurstState::Spent)
    {
        Surface->SetVisibility(false);
        Surface->ClearAllMeshSections();
    }
    const FBurstReport Snapshot=LastReport;
    OnBroken.Broadcast(Snapshot);
    return true;
}

void ABurstLiteProp::SetClock(float Seconds, float Rate)
{
    ClockStart=GetWorld()->GetTimeSeconds();
    ClockOffset=Seconds;
    ClockRate=Rate;
    const FLinearColor Timing(ClockStart,ClockRate,ClockOffset,0);
    FlightMI->SetVectorParameterValue(TEXT("Clock"),Timing);
    if (LastReport.AccentShapes && FlareMI) FlareMI->SetVectorParameterValue(TEXT("Clock"),Timing);
    FTimerManager& Timers=GetWorldTimerManager();
    Timers.ClearTimer(Expire);
    if (Rate>0.f) Timers.SetTimer(Expire,this,&ABurstLiteProp::FinishBurst,(ActiveLife-Seconds)/Rate,false);
}

bool ABurstLiteProp::SetPlayback(float Seconds, float Rate)
{
    if (State!=EBurstState::Flying || !FMath::IsFinite(Seconds) || !FMath::IsFinite(Rate) || Rate<0.f) return false;
    if (Seconds>=ActiveLife) { FinishBurst(); return true; }
    SetClock(FMath::Max(0.f,Seconds), Rate>0 ? FMath::Clamp(Rate,.01f,5.f) : 0.f);
    return true;
}

float ABurstLiteProp::GetAge() const
{
    if (State!=EBurstState::Flying) return State==EBurstState::Intact ? 0.f : ActiveLife;
    return FMath::Clamp(ClockOffset+float(GetWorld()->GetTimeSeconds()-ClockStart)*ClockRate,0.f,ActiveLife);
}

void ABurstLiteProp::ReleaseBudget()
{
    if (Reserved<=0) return;
    if (UWorld* World=GetWorld())
        if (UBurstLiteBudget* Budget=World->GetSubsystem<UBurstLiteBudget>()) Budget->Release(Reserved);
    Reserved=0;
}

void ABurstLiteProp::FinishBurst()
{
    if (State!=EBurstState::Flying) return;
    State=EBurstState::Spent;
    GetWorldTimerManager().ClearTimer(Expire);
    Surface->SetVisibility(false);
    Surface->ClearAllMeshSections();
    ReleaseBudget();
}

void ABurstLiteProp::EndPlay(const EEndPlayReason::Type Reason)
{
    GetWorldTimerManager().ClearTimer(Expire);
    ReleaseBudget();
    Super::EndPlay(Reason);
}

float ABurstLiteProp::TakeDamage(float Amount, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer)
{
    const float Applied=Super::TakeDamage(Amount,Event,InstigatorController,Causer);
    if (!bBreakOnDamage || Applied<=0.f || Applied<DamageThreshold || State!=EBurstState::Intact) return Applied;
    FVector P=GetActorTransform().TransformPosition(FVector(0,0,Height*.48));
    FVector D=Causer ? P-Causer->GetActorLocation() : GetActorForwardVector();
    if (Event.IsOfType(FPointDamageEvent::ClassID))
    {
        const auto& Point=static_cast<const FPointDamageEvent&>(Event);
        P=Point.HitInfo.ImpactPoint;
        D=Point.ShotDirection;
        FVector Refined;
        if (AimRay(Point.HitInfo.TraceStart,D,Refined)) P=Refined;
    }
    else if (Event.IsOfType(FRadialDamageEvent::ClassID))
    {
        const auto& Explosion=static_cast<const FRadialDamageEvent&>(Event);
        D=P-Explosion.Origin;
        FVector Refined;
        if (AimRay(Explosion.Origin,D,Refined)) P=Refined;
    }
    Strike(P,D,FMath::Clamp(FMath::Sqrt(Applied/FMath::Max(1.f,DamageThreshold)),.4f,1.65f),DamageSeed);
    return Applied;
}
