#include "BurstLiteComponent.h"
#include "BurstLiteBudget.h"
#include "BurstLiteDebris.h"
#include "Components/PrimitiveComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Kismet/GameplayStatics.h"
#include "Materials/MaterialInterface.h"
#include "Sound/SoundBase.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/ObjectSaveContext.h"
#if WITH_EDITOR
#include "Engine/BlueprintGeneratedClass.h"
#include "Engine/SimpleConstructionScript.h"
#include "Engine/SCS_Node.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshCompiler.h"
#include "Editor.h"
#include "Framework/Application/SlateApplication.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"
#endif

namespace
{
int32 ObjectDistanceTier(const UWorld* World,FVector Point,float Range,int32 Tier)
{
    if(!(Range>0)) return Tier;
    double D=MAX_dbl;
    for(auto It=World->GetPlayerControllerIterator();It;++It)
    {
        const APlayerController* PC=It->Get();
        if (!PC || !PC->IsLocalController()) continue;
        FVector P; FRotator R;
        PC->GetPlayerViewPoint(P,R);
        D=FMath::Min(D,FVector::Dist(P,Point));
    }
    if(D==MAX_dbl) return Tier;
    if(D>Range) return INDEX_NONE;
    return D>Range*.65?0:D>Range*.35?FMath::Min(Tier,1):Tier;
}
double SafeSetting(double X,double Lo,double Hi,double Fallback)
{
    return FMath::IsFinite(X)?FMath::Clamp(X,Lo,Hi):Fallback;
}
}

UBurstLiteComponent::UBurstLiteComponent()
{
    PrimaryComponentTick.bCanEverTick=false;
#if WITH_EDITOR
    if(IsRunningCommandlet() && FParse::Param(FCommandLine::Get(),TEXT("BurstAuthoring"))) return;
#endif
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> A(TEXT("/BurstLite/Art/M_BL_Fragments.M_BL_Fragments"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> B(TEXT("/BurstLite/Art/M_BL_Crystal.M_BL_Crystal"));
    static ConstructorHelpers::FObjectFinder<UMaterialInterface> C(TEXT("/BurstLite/Art/M_BL_Flare.M_BL_Flare"));
    ShardMaterial=A.Object; GlassMaterial=B.Object; AccentMaterial=C.Object;
}

void UBurstLiteComponent::BeginPlay()
{
    Super::BeginPlay();
    if(AActor* Actor=GetOwner())
    {
        Actor->OnActorHit.AddUniqueDynamic(this,&UBurstLiteComponent::OnImpact);
        Actor->OnTakeAnyDamage.AddUniqueDynamic(this,&UBurstLiteComponent::AnyDamage);
        Actor->OnTakePointDamage.AddUniqueDynamic(this,&UBurstLiteComponent::PointDamage);
        Actor->OnTakeRadialDamage.AddUniqueDynamic(this,&UBurstLiteComponent::RadialDamage);
    }
}

void UBurstLiteComponent::EndPlay(const EEndPlayReason::Type Reason)
{
    if(AActor* Actor=GetOwner())
    {
        Actor->OnActorHit.RemoveDynamic(this,&UBurstLiteComponent::OnImpact);
        Actor->OnTakeAnyDamage.RemoveDynamic(this,&UBurstLiteComponent::AnyDamage);
        Actor->OnTakePointDamage.RemoveDynamic(this,&UBurstLiteComponent::PointDamage);
        Actor->OnTakeRadialDamage.RemoveDynamic(this,&UBurstLiteComponent::RadialDamage);
        if(Reason==EEndPlayReason::Destroyed && !Actor->IsActorBeingDestroyed() && !Actor->IsPendingKillPending())
            RestoreSources();
    }
    ReleasePlayback();
    Earlier.Reset();
    Previous.Reset();
    Super::EndPlay(Reason);
}

void UBurstLiteComponent::ReleasePlayback()
{
    // An already launched burst belongs to the world. A paused one must expire even if its source leaves.
    if (IsValid(Active) && !Active->IsActorBeingDestroyed())
    {
        Active->ResumeIfPaused();
        Earlier.RemoveAllSwap([](const auto& Ref){return !Ref.IsValid();},EAllowShrinking::No);
        Earlier.Add(Active);
    }
    Active=nullptr;
}

void UBurstLiteComponent::CaptureSources()
{
    TArray<UStaticMesh*> List;
    const auto Add=[&](UStaticMeshComponent* Part)
    {
        if(!Part || (!IgnoreTag.IsNone() && Part->ComponentHasTag(IgnoreTag)) ||
            (!SourceTag.IsNone() && !Part->ComponentHasTag(SourceTag))) return;
        if(UStaticMesh* Asset=Part->GetStaticMesh()) List.AddUnique(Asset);
    };
    if(const AActor* Actor=GetOwner())
    {
        TInlineComponentArray<UStaticMeshComponent*> Parts;
        Actor->GetComponents(Parts,bIncludeChildActors);
        for(auto* Part:Parts) Add(Part);
    }
#if WITH_EDITOR
    // Blueprint component templates live under the generated class, before an actor exists.
    if(auto* BC=GetTypedOuter<UBlueprintGeneratedClass>())
    {
        for(auto* Parent=BC;Parent;Parent=Cast<UBlueprintGeneratedClass>(Parent->GetSuperClass()))
        {
            if(USimpleConstructionScript* SCS=Parent->SimpleConstructionScript)
                for(USCS_Node* Node:SCS->GetAllNodes())
                    if(Node) Add(Cast<UStaticMeshComponent>(Node->ComponentTemplate));
        }
    }
#endif
    if(List.IsEmpty() && IsTemplate()) return;
#if WITH_EDITOR
    // Wait only in authoring contexts. Gameplay always uses ready data or a bounded fallback.
    if(!GetWorld() || !GetWorld()->IsGameWorld())
    {
        TArray<UStaticMesh*> Compiling;
        for(auto* Mesh:List) if(Mesh->IsCompiling()) Compiling.Add(Mesh);
        if(!Compiling.IsEmpty()) FStaticMeshCompilingManager::Get().FinishCompilation(Compiling);
    }
#endif
    TArray<FBurstStaticSnapshot> NewData;
    int32 Remaining=24000;
    for(UStaticMesh* Mesh:List)
    {
        if(Remaining<12 || NewData.Num()>=24) break;
        FBurstStaticSnapshot Cache;
        if(BurstObject::ReadStatic(Mesh,Cache,FMath::Min(8000,Remaining),true))
        {
            Remaining-=Cache.Indices.Num()/3;
            NewData.Add(MoveTemp(Cache));
        }
        else if(const auto* Old=Snapshots.FindByPredicate([Mesh](const auto& V){return V.Mesh==Mesh;}))
        {
            Remaining-=Old->Indices.Num()/3;
            NewData.Add(*Old);
        }
    }
    Snapshots=MoveTemp(NewData);
    BakedMeshCount=Snapshots.Num();
}

void UBurstLiteComponent::BakeSources()
{
#if WITH_EDITOR
    if(!GetWorld() || !GetWorld()->IsGameWorld()) Modify();
#endif
    CaptureSources();
}

void UBurstLiteComponent::ClearBakedSources()
{
#if WITH_EDITOR
    if(!GetWorld() || !GetWorld()->IsGameWorld()) Modify();
#endif
    Snapshots.Reset();
    BakedMeshCount=0;
}

#if WITH_EDITOR
void UBurstLiteComponent::PreSave(FObjectPreSaveContext SaveContext)
{
    Super::PreSave(SaveContext);
    if(bBakeOnSave && !HasAnyFlags(RF_ClassDefaultObject) && !IsRunningDedicatedServer())
        CaptureSources();
}
#endif

FVector UBurstLiteComponent::GetBurstCenter() const
{
    const FVector Center=GetOwner()?GetOwner()->GetActorLocation():FVector::ZeroVector;
    TArray<BurstObject::FChoice> Targets;
    BurstObject::SelectParts(*this,nullptr,Center,INDEX_NONE,Targets);
    FBox Box(ForceInit);
    for(const auto& Q:Targets) Box+=Q.World;
    return Box.IsValid?Box.GetCenter():Center;
}

void UBurstLiteComponent::TestOrReset()
{
    UBurstLiteComponent* Instance=this;
#if WITH_EDITOR
    if(!GetWorld() || !GetWorld()->IsGameWorld())
    {
        Instance=nullptr;
        if(GEditor && GEditor->PlayWorld && IsValid(GetOwner()))
            if(auto* Counterpart=EditorUtilities::GetSimWorldCounterpartActor(GetOwner()))
                Instance=Counterpart->FindComponentByClass<UBurstLiteComponent>();
        if(!Instance && !IsRunningCommandlet() && FSlateApplication::IsInitialized())
        {
            FNotificationInfo Info(NSLOCTEXT("BurstLite","TrySimulation","请先开始模拟（Simulate），然后在实例上点击试爆。编辑中的关卡不会被破坏。"));
            Info.ExpireDuration=4.f;
            FSlateNotificationManager::Get().AddNotification(Info);
        }
    }
#endif
    if(!IsValid(Instance) || !Instance->GetWorld() || !Instance->GetWorld()->IsGameWorld()) return;
    if(Instance->GetBurstState()==EBurstState::Intact)
        Instance->ExplodeAtCenter(Instance->DamageStrength,Instance->DamageSeed);
    else Instance->Rearm();
}

bool UBurstLiteComponent::Strike(FVector WorldHit,FVector WorldDirection,float Strength,int32 Seed)
{
    return Execute(nullptr,WorldHit,WorldDirection,INDEX_NONE,Strength,Seed,false);
}

bool UBurstLiteComponent::ExplodeAtCenter(float Strength,int32 Seed)
{
    if(!GetOwner()) return false;
    return Execute(nullptr,GetOwner()->GetActorLocation(),GetOwner()->GetActorForwardVector(),INDEX_NONE,Strength,Seed,true);
}

bool UBurstLiteComponent::StrikePart(UPrimitiveComponent* Part,FVector WorldHit,FVector WorldDirection,
    int32 InstanceIndex,float Strength,int32 Seed)
{
    return IsValid(Part) && Execute(Part,WorldHit,WorldDirection,InstanceIndex,Strength,Seed,false);
}

bool UBurstLiteComponent::StrikeHit(const FHitResult& Hit,FVector Direction,float Strength,int32 Seed,bool bOnlyHitPart)
{
    if(!Hit.GetComponent()) return false;
    if(Direction.IsNearlyZero()) Direction=(Hit.TraceEnd-Hit.TraceStart).GetSafeNormal(1.e-8,-Hit.ImpactNormal);
    if(bOnlyHitPart || Hit.GetComponent()->IsA<UInstancedStaticMeshComponent>())
        return StrikePart(Hit.GetComponent(),Hit.ImpactPoint,Direction,Hit.Item,Strength,Seed);
    if(Hit.GetActor()!=GetOwner()) return false;
    return Strike(Hit.ImpactPoint,Direction,Strength,Seed);
}

bool UBurstLiteComponent::Execute(UPrimitiveComponent* Only,FVector Hit,FVector Direction,int32 Item,
    float Strength,int32 Seed,bool bCenter)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BurstLite_ExplodeObject);
    const double RequestTime=FPlatformTime::Seconds();
    UWorld* World=GetWorld();
    AActor* Actor=GetOwner();
    if((bSpent && !(Only && bPartHits)) || !IsValid(Actor) || Actor->IsActorBeingDestroyed() || !World || !World->IsGameWorld() ||
       Hit.ContainsNaN() || Direction.ContainsNaN() || !FMath::IsFinite(Strength) || Strength<=0 ||
       Actor->IsA<ABurstLiteDebris>()) return false;
    TArray<BurstObject::FChoice> Targets;
    BurstObject::SelectParts(*this,Only,Hit,Item,Targets);
    if(Targets.IsEmpty())
    {
        if(Only || !SourceTag.IsNone()) return false;
        TInlineComponentArray<UMeshComponent*> Meshes;
        Actor->GetComponents(Meshes,bIncludeChildActors);
        if(!Meshes.IsEmpty()) return false; // A hidden or explicitly ignored mesh is not an empty actor.
    }
    if(Only && (Targets.Num()!=1 || Previous.ContainsByPredicate([&](const FSourceState& S)
        {return S.Part.Get()==Only && S.Index==Targets[0].Item;}))) return false;
    FBox Box(ForceInit);
    for(const auto& Q:Targets) Box+=Q.World;
    if(!Box.IsValid) Box=FBox::BuildAABB(Actor->GetActorLocation(),FallbackSize.GetAbs().ComponentMax(FVector(1))*.5);
    if(!Box.IsValid || Box.GetCenter().ContainsNaN()) return false;
    if(bCenter) Hit=Box.GetCenter();
    else Hit=Box.GetClosestPointTo(Hit);
    Direction=Direction.GetSafeNormal(1.e-8,Actor->GetActorForwardVector());
    if(bSpent) ReleasePlayback();
    bPartHits=Only!=nullptr;
    bSpent=true; PlayedLife=0;
    Report={};
    Report.Pattern=Pattern;
    Report.AffectedComponents=Targets.Num();
    if(Targets.Num()==1) Report.InstanceIndex=Targets[0].Item;
    auto& R=Report.Burst;
    R.Seed=Seed; R.ImpactPoint=Hit; R.Direction=Direction;
    const FVector Origin=Box.GetCenter();
    const int32 Preferred=ObjectDistanceTier(World,Hit,CullDistance,FMath::Clamp(int32(Detail),0,2));
    auto* Budget=World->GetSubsystem<UBurstLiteBudget>();
    UMaterialInterface* Material=Pattern==EBurstPattern::Shatter && bTranslucentShards && GlassMaterial && Finish==EBurstFinish::GPU ? GlassMaterial.Get():ShardMaterial.Get();
    int32 Reservation=0;
    FIntVector Costs;
    BurstObject::FInput Input;
    for(int32 I=0;I<3;++I)
    {
        BurstObject::Plan(*this,I,Input);
        Costs[I]=Input.MainLimit+Input.NumChips;
    }
    int32 Tier=INDEX_NONE;
    if(Actor->GetNetMode()==NM_DedicatedServer) R.Outcome=EBurstOutcome::Server;
    else if(Preferred==INDEX_NONE) R.Outcome=EBurstOutcome::Distance;
    else if(!Material) R.Outcome=EBurstOutcome::MissingMaterial;
    else if(!Budget || (Tier=Budget->ReserveCustom(Preferred,Costs,Reservation))==INDEX_NONE)
        R.Outcome=EBurstOutcome::Budget;
    else
    {
        BurstObject::Plan(*this,Tier,Input);
        if(Tier==0) Material=ShardMaterial.Get();
        auto& S=Input.Spec;
        S.Tier=Tier;
        S.Direction=Direction;
        S.Strength=SafeSetting(Strength,.15,2.5,1.);
        S.Seed=Seed;
        S.Width=S.Height=FMath::Max(2.,Box.GetSize().GetMax());
        S.bGlass=(Pattern==EBurstPattern::Shatter || Pattern==EBurstPattern::Lift);
        S.Hit=Hit-Origin;
        S.Depth=Box.GetExtent().Z+SafeSetting(FloorDepth,0,3000,0);
        if(bTraceFloor)
        {
            FHitResult Floor;
            FCollisionQueryParams Params(SCENE_QUERY_STAT(BurstLiteFloor),false,Actor);
            for(const auto& Q:Targets) if(Q.Primitive) Params.AddIgnoredActor(Q.Primitive->GetOwner());
            if(World->LineTraceSingleByChannel(Floor,Origin,Origin-FVector(0,0,S.Depth+2800.),ECC_Visibility,Params)
                && Floor.ImpactPoint.Z<=Box.Min.Z+5.)
                S.Depth=FMath::Max(0.,Origin.Z-Floor.ImpactPoint.Z);
        }
        S.Tuning=Tuning;
        S.Tuning.AxialScale=SafeSetting(Tuning.AxialScale,0,2.5,1);
        S.Tuning.SpreadScale=SafeSetting(Tuning.SpreadScale,0,2.5,1);
        S.Tuning.SpinScale=SafeSetting(Tuning.SpinScale,0,2.5,1);
        S.Tuning.DelayScale=SafeSetting(Tuning.DelayScale,0,3,1);
        S.Tuning.ExtraLift=SafeSetting(Tuning.ExtraLift,-150,300,0);
        S.Tuning.bAccents&=IsValid(AccentMaterial);
        Input.Pattern=Pattern;
        Input.Origin=Origin;
        Input.Tint=Tint.GetClamped(0.f,4.f);
        Input.Parameter=ColorParameter;
        Input.bOriginal=Finish==EBurstFinish::Original;
        Input.Grain=GrainAxis.IsNearlyZero()?FVector::ZeroVector:Actor->GetActorQuat().RotateVector(GrainAxis.GetSafeNormal());
        R.Detail=EBurstDetail(Tier);
        BurstObject::Gather(*this,Targets,Input,Report);
        BurstObject::FOutput Data;
        const bool bBackground=bAsyncBuild && !Input.bOriginal && Report.SourceTriangles>=384 &&
            FPlatformProcess::SupportsMultithreading();
        if(!bBackground)
        {
            const double At=FPlatformTime::Seconds();
            BurstObject::Fracture(Input,Data);
            BurstObject::Describe(Data,Report);
            Report.GeometryMs=float(1000.*(FPlatformTime::Seconds()-At));
        }
        FActorSpawnParameters Spawn;
        Spawn.ObjectFlags|=RF_Transient;
        Spawn.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
        Active=World->SpawnActor<ABurstLiteDebris>(ABurstLiteDebris::StaticClass(),Origin,FRotator::ZeroRotator,Spawn);
        if(IsValid(Active) && (bBackground || R.Triangles>0) && Material)
        {
            PlayedLife=SafeSetting(Lifetime,.45,5,2.1);
            if(bBackground)
            {
                Active->StartBackground(MoveTemp(Input),Material,AccentMaterial,PlayedLife,Reservation,this,RequestTime);
            }
            else
            {
                const int32 Actual=R.ShellPieces+R.Chips;
                check(Actual>0 && Actual<=Reservation);
                Budget->Counters.ActivePieces-=Reservation-Actual;
                const double At=FPlatformTime::Seconds();
                Active->Start(MoveTemp(Data),Material,AccentMaterial,PlayedLife,float(S.Depth),Actual);
                const double Done=FPlatformTime::Seconds();
                Report.CommitMs=float(1000.*(Done-At));
                Report.ReadyMs=float(1000.*(Done-RequestTime));
            }
            R.Outcome=EBurstOutcome::Played;
            if(ImpactSound) UGameplayStatics::PlaySoundAtLocation(this,ImpactSound,Hit);
        }
        else
        {
            Budget->Release(Reservation);
            if(IsValid(Active)) Active->Destroy();
            Active=nullptr;
            R.Outcome=EBurstOutcome::MissingMaterial;
        }
    }

    for(const auto& Q:Targets)
    {
        UPrimitiveComponent* P=Q.Primitive;
        if(!IsValid(P)) continue;
        FSourceState State;
        State.Part=P;
        if(Q.Item!=INDEX_NONE)
        {
            auto* Instances=Cast<UInstancedStaticMeshComponent>(P);
            if(!Instances || !Instances->GetInstanceTransform(Q.Item,State.Instance,false)) continue;
            State.Index=Q.Item;
            State.Masked=State.Instance;
            State.Masked.SetScale3D(FVector::ZeroVector);
            State.bChangedHidden=bHideSource && Instances->UpdateInstanceTransform(Q.Item,State.Masked,false,true,true);
            Previous.Add(State);
            continue;
        }
        State.bWasHidden=P->bHiddenInGame;
        State.Collision=P->GetCollisionEnabled();
        State.bWasSimulating=P->IsSimulatingPhysics();
        State.bChangedHidden=bHideSource && !State.bWasHidden;
        State.bChangedCollision=bDisableSourceCollision && State.Collision!=ECollisionEnabled::NoCollision;
        if(State.bChangedHidden)
        {
            if(Report.bBuilding && IsValid(Active)) Active->KeepShellUntilReady(P);
            else P->SetHiddenInGame(true,false);
        }
        if(State.bChangedCollision)
        {
            if(State.bWasSimulating) P->SetSimulatePhysics(false);
            P->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        }
        Previous.Add(State);
    }
    const FBurstReport Snapshot=R;
    ABurstLiteDebris* Submitted=Active;
    OnBroken.Broadcast(Snapshot);
    if(IsValid(Submitted) && Active==Submitted && !Report.bBuilding) OnFragmentsReady.Broadcast(Snapshot);
    return true;
}

void UBurstLiteComponent::RestoreSources()
{
    for(const auto& S:Previous)
    {
        UPrimitiveComponent* P=S.Part.Get();
        if(!IsValid(P)) continue;
        if(S.Index!=INDEX_NONE)
        {
            auto* C=Cast<UInstancedStaticMeshComponent>(P);
            FTransform Current;
            // A zero-scale instance is stored as a matrix and loses its rotation on readback.
            if(S.bChangedHidden && C && C->GetInstanceTransform(S.Index,Current,false)
                && Current.GetTranslation().Equals(S.Masked.GetTranslation(),.001)
                && Current.GetScale3D().IsNearlyZero(.00001))
                C->UpdateInstanceTransform(S.Index,S.Instance,false,true,true);
            continue;
        }
        if(S.bChangedHidden && P->bHiddenInGame) P->SetHiddenInGame(S.bWasHidden,false);
        if(S.bChangedCollision && P->GetCollisionEnabled()==ECollisionEnabled::NoCollision)
        {
            P->SetCollisionEnabled(S.Collision);
            if(S.bWasSimulating) P->SetSimulatePhysics(true);
        }
    }
    Previous.Reset();
}

void UBurstLiteComponent::Rearm()
{
    FinishBurst();
    RestoreSources();
    Report={}; bSpent=false; bPartHits=false; PlayedLife=0;
}
void UBurstLiteComponent::FinishBurst()
{
    if(IsValid(Active)) Active->Destroy();
    Active=nullptr;
    for(auto& Ref:Earlier)
        if(auto* Old=Ref.Get()) Old->Destroy();
    Earlier.Reset();
}
EBurstState UBurstLiteComponent::GetBurstState() const
{
    if(!bSpent) return EBurstState::Intact;
    if(IsValid(Active) && !Active->IsActorBeingDestroyed()) return EBurstState::Flying;
    for(const auto& Ref:Earlier) if(Ref.IsValid()) return EBurstState::Flying;
    return EBurstState::Spent;
}
float UBurstLiteComponent::GetAge() const
{
    return IsValid(Active)?Active->Age():PlayedLife;
}
bool UBurstLiteComponent::SetPlayback(float Seconds,float Rate)
{
    return IsValid(Active) && Active->Seek(Seconds,Rate);
}

void UBurstLiteComponent::OnImpact(AActor* SelfActor,AActor* OtherActor,FVector NormalImpulse,const FHitResult& Hit)
{
    if(!bBreakOnHit || bSpent || !IsValid(SelfActor) || SelfActor!=GetOwner() || SelfActor==OtherActor ||
        !Hit.bBlockingHit || Hit.bStartPenetrating || Hit.ImpactPoint.ContainsNaN() || NormalImpulse.ContainsNaN()) return;
    const FVector Relative=(IsValid(OtherActor)?OtherActor->GetVelocity():FVector::ZeroVector)-SelfActor->GetVelocity();
    const FVector N=Hit.ImpactNormal.GetSafeNormal();
    const double Speed=FMath::Abs(Relative.Dot(N));
    const bool ByImpulse=MinHitImpulse>0.f && NormalImpulse.SizeSquared()>=FMath::Square(double(MinHitImpulse));
    const bool BySpeed=MinHitSpeed>0.f && Speed>=MinHitSpeed;
    if(!ByImpulse && !BySpeed) return;
    // OnActorHit describes the other body. Only ever fracture this component's owner.
    const FVector Direction=BySpeed?Relative:NormalImpulse;
    Strike(Hit.ImpactPoint,Direction,DamageStrength,DamageSeed);
}

void UBurstLiteComponent::AnyDamage(AActor*,float Amount,const UDamageType*,AController*,AActor* Causer)
{
    if(!bBreakOnDamage || bSpent || Amount<=0 || Amount<DamageThreshold) return;
    const FVector P=GetBurstCenter();
    Strike(P,IsValid(Causer)?P-Causer->GetActorLocation():GetOwner()->GetActorForwardVector(),DamageStrength,DamageSeed);
}
void UBurstLiteComponent::PointDamage(AActor*,float Amount,AController*,FVector Point,UPrimitiveComponent* Part,FName,FVector Shot,const UDamageType*,AActor*)
{
    if(!bBreakOnDamage || Amount<=0 || Amount<DamageThreshold) return;
    if(IsValid(Part) && Part->IsA<UInstancedStaticMeshComponent>())
        StrikePart(Part,Point,Shot,INDEX_NONE,DamageStrength,DamageSeed);
    else if(!bSpent) Strike(Point,Shot,DamageStrength,DamageSeed);
}
void UBurstLiteComponent::RadialDamage(AActor*,float Amount,const UDamageType*,FVector Origin,const FHitResult& Hit,AController*,AActor*)
{
    if(!bBreakOnDamage || bSpent || Amount<=0 || Amount<DamageThreshold) return;
    const FVector P=GetBurstCenter();
    Strike(Hit.GetComponent()?FVector(Hit.ImpactPoint):Origin,P-Origin,DamageStrength,DamageSeed);
}

UBurstLiteComponent* UBurstLiteLibrary::GetOrAddBurstLite(AActor* Target)
{
    if(!IsValid(Target) || Target->IsActorBeingDestroyed() || !Target->GetWorld() ||
        !Target->GetWorld()->IsGameWorld() || Target->IsA<ABurstLiteDebris>()) return nullptr;
    if(auto* Found=Target->FindComponentByClass<UBurstLiteComponent>()) return Found;
    auto* Component=NewObject<UBurstLiteComponent>(Target,NAME_None,RF_Transient);
    Component->RegisterComponent();
    return Component;
}

UBurstLiteComponent* UBurstLiteLibrary::ExplodeActor(AActor* Target,EBurstPattern Pattern,float Strength,int32 Seed)
{
    auto* C=GetOrAddBurstLite(Target);
    if(!C || C->GetBurstState()!=EBurstState::Intact) return nullptr;
    C->Pattern=Pattern;
    return C->ExplodeAtCenter(Strength,Seed)?C:nullptr;
}

UBurstLiteComponent* UBurstLiteLibrary::ExplodeHit(const FHitResult& Hit,FVector Direction,EBurstPattern Pattern,
    float Strength,int32 Seed,bool bOnlyHitPart)
{
    if(!Hit.GetComponent()) return nullptr;
    auto* C=GetOrAddBurstLite(Hit.GetActor());
    if(!C) return nullptr;
    const auto Old=C->Pattern;
    C->Pattern=Pattern;
    if(C->StrikeHit(Hit,Direction,Strength,Seed,bOnlyHitPart)) return C;
    C->Pattern=Old;
    return nullptr;
}
