#include "LabMode.h"
#include "BurstLiteBudget.h"
#include "Components/BoxComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/HierarchicalInstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/DamageEvents.h"
#include "Engine/GameViewportClient.h"
#include "Engine/SkeletalMesh.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "UDynamicMesh.h"
#include "InputKeyEventArgs.h"
#include "ProceduralMeshComponent.h"
#include "PhysicsEngine/BodySetup.h"
#include "RHIStats.h"
#include "RenderTimer.h"
#include "DynamicRHI.h"

void ALabMode::ObjectTest()
{
    const int32 I=FrameNo-18;
    auto Passed=[this](const UBurstLiteComponent* C)
    {
        return C && C->GetBurstState()==EBurstState::Flying && C->GetLastReport().Burst.Outcome==EBurstOutcome::Played;
    };
    if(I==0)
    {
        CycleObject(0);
        Check(IsValid(ObjectFX) && !ObjectFX->PrimaryComponentTick.bCanEverTick,TEXT("generic no component tick"));
        Check(UBurstLiteLibrary::GetOrAddBurstLite(Workpiece)==ObjectFX,TEXT("reuse component"));
        Check(!ObjectFX->Strike({},FVector::ForwardVector,0),TEXT("zero strength rejected"));
        auto* P=Workpiece->FindComponentByClass<UStaticMeshComponent>();
        Check(P && P->GetStaticMesh(),TEXT("sample is a static mesh"));
        if(!P || !P->GetStaticMesh()){FinishRun();return;}
        Check(ObjectFX->ExplodeAtCenter() && Passed(ObjectFX),TEXT("explode a static mesh"));
        const auto R=ObjectFX->GetLastReport();
        UE_LOG(LogTemp,Display,TEXT("BREAKLAB_FIRST source=%d faces=%d parts=%d chips=%d groups=%d"),
            int32(R.Source),R.SourceTriangles,R.Burst.ShellPieces,R.Burst.Chips,R.Burst.Sections);
        Check(R.Source==EBurstSource::RenderMesh && R.ReadMeshes==1 && !R.bUsedProxy,TEXT("reads the visible triangles"));
        Check(R.Burst.ShellPieces>=5 && R.Burst.ShellPieces<=22 && R.Burst.Chips==25 && R.Burst.Sections==2,TEXT("blast geometry"));
        Check(P->bHiddenInGame && !P->IsCollisionEnabled(),TEXT("source hidden and unblocked"));
        Check(!ObjectFX->ExplodeAtCenter(),TEXT("prevent duplicate explosion"));
        Check(ObjectFX->SetPlayback(.152f,0),TEXT("freeze GPU motion"));
    }
    if(I==4)
    {
        Check(FMath::IsNearlyEqual(ObjectFX->GetAge(),.152f,.00001f),TEXT("held pose"));
        ObjectFX->Rearm();
        auto* P=Workpiece->FindComponentByClass<UStaticMeshComponent>();
        Check(P && !P->bHiddenInGame && P->GetCollisionEnabled()==ECollisionEnabled::QueryOnly,TEXT("source restored"));
        Check(!Budget->GetCounters().ActivePieces,TEXT("reservation restored"));
        ObjectFX->BakeSources();
        ObjectFX->Finish=EBurstFinish::Original;
        Check(ObjectFX->BakedMeshCount==1,TEXT("snapshot authoring"));
        ObjectFX->Strike(Bullseye(),FVector::ForwardVector,1.12f,333);
        Check(ObjectFX->GetLastReport().Source==EBurstSource::BakedMesh,TEXT("reads component bake"));
        Check(ObjectFX->GetLastReport().OriginalMaterialSections==1,TEXT("source material preserved"));
        Check(ObjectFX->SetPlayback(.08f,.4f),TEXT("material path plays"));
    }
    if(I==10)
    {
        Check(ObjectFX->GetAge()>.1f,TEXT("material path advances"));
        ObjectFX->Rearm();
        ObjectFX->ClearBakedSources();
        auto* P=Workpiece->FindComponentByClass<UStaticMeshComponent>();
        P->ComponentTags.Add(TEXT("BurstIgnore"));
        Check(!ObjectFX->ExplodeAtCenter() && !P->bHiddenInGame,TEXT("ignored mesh cannot create a fallback burst"));
        P->ComponentTags.Remove(TEXT("BurstIgnore"));
        ObjectFX->SourceTag=TEXT("DestructiblePart");
        Check(!ObjectFX->ExplodeAtCenter() && !P->bHiddenInGame,TEXT("unknown tag safe"));
        P->ComponentTags.Add(ObjectFX->SourceTag);
        FPointDamageEvent D;
        D.HitInfo=FHitResult(Workpiece,P,FVector(-40,8,38),-FVector::ForwardVector);
        D.ShotDirection=FVector(.68,.64,.22).GetSafeNormal();
        Workpiece->TakeDamage(2,D,PC,nullptr);
        Check(SubjectState()==EBurstState::Intact,TEXT("below damage threshold"));
        Workpiece->TakeDamage(8,D,PC,nullptr);
        const auto R=ObjectFX->GetLastReport();
        Check(Passed(ObjectFX) && R.Burst.Seed==137 && R.Burst.Direction.Equals(D.ShotDirection,.001),
            TEXT("weapon point damage and direction"));
        Check(R.Burst.ImpactPoint.Equals(D.HitInfo.ImpactPoint,.05),TEXT("point damage hit"));
        Check(Budget->GetCounters().ActiveBursts==1,TEXT("point and generic events do not double spawn"));
    }
    if(I==11)
    {
        CycleObject(1);
        FVector At;
        Check(!AimObject(FVector(-200,0,71),FVector::ForwardVector,At),TEXT("ring hole remains open"));
        Check(AimObject(FVector(-200,40,71),FVector::ForwardVector,At),TEXT("ring surface pick"));
        FHitResult Pick;
        Check(!GetWorld()->LineTraceSingleByChannel(Pick,FVector(-200,0,71),FVector(200,0,71),ECC_Visibility),
            TEXT("simple collision preserves ring hole"));
        Check(GetWorld()->LineTraceSingleByChannel(Pick,FVector(-200,47,71),FVector(200,47,71),ECC_Visibility)
            && Pick.GetActor()==Workpiece,TEXT("simple collision hits rim"));
        auto* P=Workpiece->FindComponentByClass<UStaticMeshComponent>();
        FHitResult HitInfo(Workpiece,P,At,FVector(-1,0,0));
        HitInfo.TraceStart=FVector(-200,40,71);HitInfo.TraceEnd=FVector(300,40,71);
        auto* C=UBurstLiteLibrary::ExplodeHit(HitInfo,FVector::ZeroVector,EBurstPattern::Shatter,1,133);
        Check(Passed(C) && C==ObjectFX && C->GetLastReport().Burst.Direction.Equals(FVector::ForwardVector,.01),TEXT("one-node hit derives trace direction"));
        Check(Passed(C) && C->GetLastReport().Burst.ShellPieces>=5,TEXT("ring partitions"));
        ObjectFX->Rearm();
    }
    if(I==12)
    {
        CycleObject(2);
        FDamageEvent Damage;
        Workpiece->TakeDamage(10.f,Damage,PC,nullptr);
        Check(Passed(ObjectFX) && ObjectFX->GetLastReport().Source==EBurstSource::ProceduralMesh,TEXT("procedural mesh and generic damage"));
        ObjectFX->Rearm();
        ObjectFX->Tuning.bAccents=false;
        ObjectFX->PieceLimit=5;
        ObjectFX->Strike(Bullseye(),{1,0,0});
        Check(ObjectFX->GetLastReport().Burst.Sections==1 && ObjectFX->GetLastReport().Burst.ShellPieces<=5,TEXT("cap and disable accents"));
    }
    if(I==13)
    {
        CycleObject(3);
        auto* A=Workpiece->FindComponentByClass<UStaticMeshComponent>();
        auto* B=Workpiece->FindComponentByClass<UProceduralMeshComponent>();
        Check(A && B && ObjectFX->StrikePart(A,FVector(0,0,99),FVector::ForwardVector),TEXT("single part"));
        Check(A && B && A->bHiddenInGame && !B->bHiddenInGame && ObjectFX->GetLastReport().AffectedComponents==1,TEXT("sibling stays intact"));
        ObjectFX->Rearm();
        A->ComponentTags.Add(TEXT("BurstIgnore"));
        ObjectFX->ExplodeAtCenter();
        Check(!A->bHiddenInGame && B->bHiddenInGame,TEXT("ignore tag"));
        ObjectFX->Rearm();
        A->ComponentTags.Remove(TEXT("BurstIgnore"));
        ObjectFX->Detail=EBurstDetail::CloseUp;
        ObjectFX->ExplodeAtCenter();
        const auto R=ObjectFX->GetLastReport();
        Check(R.AffectedComponents==4 && R.ReadMeshes==4 && R.Source==EBurstSource::Mixed,TEXT("four part assembly"));
        Check(Budget->GetCounters().ActiveBursts==1 && Budget->GetCounters().ActivePieces==R.Burst.ShellPieces+R.Burst.Chips,TEXT("one assembly reservation"));
        ObjectFX->Rearm();
    }
    if(I==14)
    {
        AActor* A=GetWorld()->SpawnActor<AActor>();
        auto* P=NewObject<UInstancedStaticMeshComponent>(A);
        A->SetRootComponent(P); P->SetStaticMesh(TestCube);P->SetMobility(EComponentMobility::Movable);
        P->RegisterComponent();
        const FTransform Start(FRotator(2,25,4),FVector(113,35,14),FVector(1.35,.72,.66));
        P->AddInstance(FTransform::Identity);P->AddInstance(Start);
        FHitResult H(A,P,FVector(94,24,34),-FVector::ForwardVector); H.Item=1;
        auto* C=UBurstLiteLibrary::ExplodeHit(H,FVector::ForwardVector,EBurstPattern::Pierce,1.f,192);
        FTransform Unchanged,Masked;P->GetInstanceTransform(0,Unchanged,false);P->GetInstanceTransform(1,Masked,false);
        Check(Passed(C) && C->GetLastReport().InstanceIndex==1,TEXT("instanced static mesh hit"));
        Check(Unchanged.Equals(FTransform::Identity,.0001) && Masked.GetScale3D().IsNearlyZero() && P->GetInstanceCount()==2,TEXT("instance mask preserves neighbours"));
        Check(!UBurstLiteLibrary::ExplodeHit(H,FVector::ForwardVector),TEXT("duplicate instance rejected"));
        H.Item=0;
        auto* Second=UBurstLiteLibrary::ExplodeHit(H,FVector::ForwardVector,EBurstPattern::Shatter);
        Check(Passed(Second) && Second==C && Budget->GetCounters().ActiveBursts==2,TEXT("independent second instance"));
        if(C) C->Rearm();
        P->GetInstanceTransform(0,Unchanged,false);
        Check(Unchanged.Equals(FTransform::Identity,.0001) && !Budget->GetCounters().ActivePieces,TEXT("restore all instance hits"));
        P->GetInstanceTransform(1,Masked,false);
        Check(Masked.Equals(Start,.002),TEXT("instance restore"));
        A->Destroy();
    }
    if(I==15)
    {
        AActor* A=GetWorld()->SpawnActor<AActor>();
        auto* P=NewObject<UDynamicMeshComponent>(A); A->SetRootComponent(P);P->RegisterComponent();
        P->GetDynamicMesh()->EditMesh([](UE::Geometry::FDynamicMesh3& M){
            M.AppendVertex({-48.,-42.,0.});M.AppendVertex({57.,-42.,0.});M.AppendVertex({0.,49.,0.});M.AppendVertex({0.,0.,112.});
            M.AppendTriangle(0,2,1);M.AppendTriangle(0,1,3);M.AppendTriangle(1,2,3);M.AppendTriangle(2,0,3);
        });
        auto* C=UBurstLiteLibrary::ExplodeActor(A,EBurstPattern::Lift,1.f,113);
        Check(Passed(C) && C->GetLastReport().Source==EBurstSource::DynamicMesh,TEXT("dynamic mesh via one node"));
        Check(Passed(C) && C->GetLastReport().SourceTriangles==4 && C->GetLastReport().Burst.ShellPieces>4,TEXT("low poly mesh gains cuts"));
        if(C) C->FinishBurst();
        A->Destroy();
    }
    if(I==16)
    {
        AActor* A=GetWorld()->SpawnActor<AActor>();
        auto* Bones=NewObject<USkeletalMeshComponent>(A);A->SetRootComponent(Bones);
        Bones->SetSkeletalMeshAsset(TestBones); Bones->RegisterComponent();
        auto* C=UBurstLiteLibrary::ExplodeActor(A,EBurstPattern::Blast);
        Check(TestBones && Passed(C),TEXT("skeletal mesh actor"));
        if(C)
        {
            const auto R=C->GetLastReport();
            UE_LOG(LogTemp,Display,TEXT("BREAKLAB_SKIN source=%d faces=%d"),int32(R.Source),R.SourceTriangles);
            C->Rearm();
        }
        A->Destroy();
    }
    if(I==17)
    {
        AActor* A=GetWorld()->SpawnActor<AActor>();
        auto* Root=NewObject<USceneComponent>(A);A->SetRootComponent(Root);Root->RegisterComponent();
        A->SetActorLocation(FVector(47,-14,44));
        auto* C=UBurstLiteLibrary::ExplodeActor(A,EBurstPattern::Splinter);
        Check(Passed(C) && C->GetLastReport().Source==EBurstSource::Bounds,TEXT("non-mesh actor fallback"));
        if(C) C->Rearm();
        A->Destroy();
        Check(!UBurstLiteLibrary::GetOrAddBurstLite(nullptr),TEXT("null target rejected"));
    }
    if(I==18)
    {
        CycleObject(0);
        FBurstLimits Limits;
        Limits.MaxPieces=18;
        Budget->SetLimits(Limits);
        ObjectFX->Detail=EBurstDetail::CloseUp;
        ObjectFX->ExplodeAtCenter();
        Check(Passed(ObjectFX) && ObjectFX->GetLastReport().Burst.Detail==EBurstDetail::Economy && Budget->GetCounters().ActivePieces<=18,TEXT("shared tier downgrade"));
        ObjectFX->Rearm();
        Limits.MaxPieces=0;Budget->SetLimits(Limits);
        ObjectFX->ExplodeAtCenter();
        Check(ObjectFX->GetLastReport().Burst.Outcome==EBurstOutcome::Budget && !Workpiece->FindComponentByClass<UStaticMeshComponent>()->IsCollisionEnabled(),TEXT("admission denial still removes collider"));
        ObjectFX->Rearm();
        Budget->SetLimits(FBurstLimits{});
        ObjectFX->CullDistance=1;
        ObjectFX->ExplodeAtCenter();
        Check(ObjectFX->GetLastReport().Burst.Outcome==EBurstOutcome::Distance,TEXT("distance skipped"));
        ObjectFX->Rearm();
    }
    if(I==19)
    {
        CycleObject(0);
        ObjectFX->Lifetime=.45f;
        FRadialDamageEvent Event;
        Event.Origin=FVector(-121,0,46);
        Event.Params.BaseDamage=12;
        Event.Params.OuterRadius=550;
        Event.ComponentHits.Emplace(Workpiece,Workpiece->FindComponentByClass<UStaticMeshComponent>(),Bullseye(),-FVector::ForwardVector);
        Workpiece->TakeDamage(12,Event,PC,nullptr);
        Check(Passed(ObjectFX) && ObjectFX->GetLastReport().Burst.Direction.X>.9,TEXT("radial event"));
        ObjectFX->SetPlayback(.1f,0);
        Workpiece->Destroy();
        ObjectFX=nullptr;Workpiece=nullptr;
        Check(Budget->GetCounters().ActiveBursts==1,TEXT("debris survives source removal"));
    }
    if(I==51)
    {
        Check(!Budget->GetCounters().ActiveBursts && !Budget->GetCounters().ActivePieces,TEXT("orphaned held effect auto expires"));
    }
    if(I==52)
    {
        UClass* Cls=LoadClass<AActor>(nullptr,TEXT("/BurstLite/Examples/BP_BurstAny.BP_BurstAny_C"));
        AActor* A=Cls?GetWorld()->SpawnActor<AActor>(Cls,FVector(65,141,18),FRotator(0,32,5)):nullptr;
        auto* FX=A?A->FindComponentByClass<UBurstLiteComponent>():nullptr;
        auto* Mesh=A?A->FindComponentByClass<UStaticMeshComponent>():nullptr;
        Check(A && FX && Mesh && FX->BakedMeshCount==1,TEXT("plain actor blueprint has baked source"));
        if(FX && Mesh)
        {
            A->SetActorScale3D(FVector(-1.13,.87,1.48));
            FDamageEvent Event;
            A->TakeDamage(10.f,Event,PC,nullptr);
            auto R=FX->GetLastReport();
            Check(Passed(FX) && R.Source==EBurstSource::BakedMesh && R.SourceTriangles==768,TEXT("mirrored nonuniform blueprint damage"));
            FX->Rearm();
            Mesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/BurstLite/Examples/SM_JadeWheel.SM_JadeWheel")));
            FX->ExplodeAtCenter();
            R=FX->GetLastReport();
            Check(Passed(FX) && R.Source==EBurstSource::RenderMesh && R.SourceTriangles==2016,TEXT("replacement avoids stale snapshot"));
            FX->Rearm();
            FX->BakeSources(); FX->Detail=EBurstDetail::Economy;
            FX->ExplodeAtCenter();
            R=FX->GetLastReport();
            Check(Passed(FX) && R.Source==EBurstSource::BakedMesh && R.bSimplified && R.SourceTriangles<=770,TEXT("large bake fits budget at low tier"));
            FX->Rearm();
        }
        if(A) A->Destroy();
    }
    if(I==53)
    {
        auto* A=GetWorld()->SpawnActor<AActor>();
        auto* M=NewObject<UHierarchicalInstancedStaticMeshComponent>(A);
        A->SetRootComponent(M); M->SetStaticMesh(TestCube); M->SetMobility(EComponentMobility::Movable);
        M->RegisterComponent();
        M->AddInstance(FTransform::Identity);
        M->AddInstance(FTransform(FVector(0,185,0)));
        FHitResult H(A,M,FVector(35,165,0),-FVector::ForwardVector);
        H.Item=1;
        auto* FX=UBurstLiteLibrary::ExplodeHit(H,FVector::ForwardVector,EBurstPattern::Lift);
        FTransform First,Second;
        M->GetInstanceTransform(0,First,false); M->GetInstanceTransform(1,Second,false);
        Check(Passed(FX) && First.Equals(FTransform::Identity) && Second.GetScale3D().IsNearlyZero(),TEXT("hierarchical instance by item"));
        if(FX) FX->Rearm();
        M->GetInstanceTransform(1,Second,false);
        Check(Second.GetScale3D().Equals(FVector::OneVector),TEXT("hierarchical instance rearmed"));
        A->Destroy();
    }
    if(I==54)
    {
        auto* A=GetWorld()->SpawnActor<AActor>();
        auto* M=NewObject<USplineMeshComponent>(A);
        A->SetRootComponent(M);
        M->SetStaticMesh(LoadObject<UStaticMesh>(nullptr,TEXT("/BurstLite/Examples/SM_SealedChest.SM_SealedChest")));
        M->SetStartAndEnd(FVector(-80,0,10),FVector(100,0,20),FVector(55,38,40),FVector(50,12,46),false);
        M->SetCollisionEnabled(ECollisionEnabled::NoCollision);
        M->RegisterComponent();
        auto* FX=UBurstLiteLibrary::ExplodeActor(A,EBurstPattern::Splinter);
        Check(Passed(FX) && FX->GetLastReport().Source==EBurstSource::RenderMesh,TEXT("spline-deformed mesh"));
        if(FX) FX->Rearm();
        A->Destroy();
    }
    if(I==55)
    {
        CycleObject(2);
        ObjectFX->bHideSource=false; ObjectFX->bDisableSourceCollision=false;ObjectFX->Detail=EBurstDetail::Economy;
        ObjectFX->ExplodeAtCenter();
        auto* P=Workpiece->FindComponentByClass<UProceduralMeshComponent>();
        const auto R=ObjectFX->GetLastReport();
        Check(Passed(ObjectFX) && R.bSimplified && !R.bUsedProxy && R.SourceTriangles<=770,TEXT("low tier procedural reduction"));
        Check(P && !P->bHiddenInGame && P->IsCollisionEnabled(),TEXT("effect-only settings preserve source"));
        ObjectFX->Rearm();
        Check(!Budget->GetCounters().ActiveBursts && !Budget->GetCounters().ActivePieces,TEXT("generic tests release all pieces"));
    }
    if(I==56)
    {
        CycleObject(0);
        AActor* HammerActor=GetWorld()->SpawnActor<AActor>();
        auto* Box=NewObject<UBoxComponent>(HammerActor); HammerActor->SetRootComponent(Box);
        Box->SetCollisionEnabled(ECollisionEnabled::NoCollision); Box->RegisterComponent();
        const auto Contact=[&](FVector Impulse,bool Penetration=false)
        {
            FHitResult Hit(HammerActor,Box,Bullseye(),-FVector::ForwardVector);
            Hit.bBlockingHit=true; Hit.bStartPenetrating=Penetration;
            Workpiece->OnActorHit.Broadcast(Workpiece,HammerActor,Impulse,Hit);
        };
        Contact({8050,0,0});
        Check(SubjectState()==EBurstState::Intact,TEXT("collision is opt in"));
        ObjectFX->bBreakOnHit=true;
        Contact({90,0,0}); Contact({9000,0,0},true);
        Check(SubjectState()==EBurstState::Intact,TEXT("light touch and initial overlap ignored"));
        Contact({7500,0,0});
        Check(Passed(ObjectFX) && ObjectFX->GetLastReport().Burst.Direction.X>.99,TEXT("physics impulse trigger"));
        Check(!HammerActor->FindComponentByClass<UBurstLiteComponent>(),TEXT("actor hit never fractures other actor"));
        ObjectFX->Rearm();
        Box->ComponentVelocity=FVector(20,900,0); Contact(FVector::ZeroVector);
        Check(SubjectState()==EBurstState::Intact,TEXT("glancing velocity ignored"));
        Box->ComponentVelocity=FVector(485,24,0); Contact(FVector::ZeroVector);
        Check(Passed(ObjectFX),TEXT("sweep speed trigger"));
        ObjectFX->Rearm();
        HammerActor->Destroy();
        Check(!Budget->GetCounters().ActivePieces,TEXT("contact budget released"));
    }
    if(I==57)
    {
        CycleObject(0);
        ObjectFX->TestOrReset();
        Check(Passed(ObjectFX),TEXT("simulate test button"));
        ObjectFX->TestOrReset();
        Check(SubjectState()==EBurstState::Intact && !Budget->GetCounters().ActivePieces,TEXT("simulate restore button"));
        ObjectFX->bBreakOnDamage=false;
        ObjectFX->bBreakOnHit=true;
        auto* Striker=GetWorld()->SpawnActor<AActor>();
        auto* Box=NewObject<UBoxComponent>(Striker);
        Striker->SetRootComponent(Box);
        Box->SetMobility(EComponentMobility::Movable);
        Box->SetBoxExtent({7,7,7});
        Box->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
        Box->SetCollisionResponseToAllChannels(ECR_Block);
        Box->SetGenerateOverlapEvents(false);
        Box->SetWorldLocation(FVector(-210,0,58));
        Box->RegisterComponent();
        Box->ComponentVelocity=FVector(720,0,0);
        FHitResult Sweep;
        Striker->SetActorLocation(FVector(30,0,58),true,&Sweep);
        auto* M=Workpiece->FindComponentByClass<UStaticMeshComponent>();
        UE_LOG(LogTemp,Display,TEXT("BREAKLAB_SWEEP actor=%s shapes=%d hit=%d overlap=%d pos=%s velocity=%s"),
            *GetNameSafe(Sweep.GetActor()),M && M->GetBodySetup()?M->GetBodySetup()->AggGeom.GetElementCount():-1,
            int32(Sweep.bBlockingHit),int32(Sweep.bStartPenetrating),*Sweep.ImpactPoint.ToString(),*Striker->GetVelocity().ToString());
        Check(Sweep.IsValidBlockingHit() && Sweep.GetActor()==Workpiece,TEXT("actual blocking sweep"));
        Check(Passed(ObjectFX) && ObjectFX->GetLastReport().Burst.ImpactPoint.Equals(Sweep.ImpactPoint,.1),
            TEXT("swept actor triggers at physical contact"));
        ObjectFX->Rearm();
        Striker->Destroy();
        FinishRun();
    }
}

void ALabMode::ObjectFallback()
{
    const int32 I=FrameNo-18;
    if(I==0)
    {
        // A cooked NullRHI process strips static render resources even on Allow CPU Access meshes.
        CycleObject(0);
        ObjectFX->Finish=EBurstFinish::Original;
        ObjectFX->ExplodeAtCenter();
        const auto R=ObjectFX->GetLastReport();
        UE_LOG(LogTemp,Display,TEXT("BREAKLAB_FALLBACK source=%d faces=%d"),int32(R.Source),R.SourceTriangles);
        Check(R.Burst.Outcome==EBurstOutcome::Played && R.Burst.ShellPieces>1,TEXT("no-renderer gameplay still works"));
        if(FPlatformProperties::RequiresCookedData())
        {
            Check(R.Source==EBurstSource::CollisionMesh && R.bUsedProxy && R.ProxyMeshes==1,TEXT("uses cooked collision geometry without render buffers"));
            Check(R.OriginalMaterialSections==0 && R.SourceTriangles==768,TEXT("never binds an original material on collision UVs"));
        }
        ObjectFX->Rearm();
    }
    if(I==1)
    {
        UClass* Cls=LoadClass<AActor>(nullptr,TEXT("/BurstLite/Examples/BP_BurstAny.BP_BurstAny_C"));
        AActor* A=Cls?GetWorld()->SpawnActor<AActor>(Cls,FVector(20,0,39),FRotator::ZeroRotator):nullptr;
        auto* FX=A?A->FindComponentByClass<UBurstLiteComponent>():nullptr;
        Check(FX && FX->BakedMeshCount==1,TEXT("persistent baked asset available without rendering"));
        if(FX)
        {
            FX->Finish=EBurstFinish::Original;
            FX->ExplodeAtCenter();
            const auto R=FX->GetLastReport();
            Check(R.Source==EBurstSource::BakedMesh && !R.bUsedProxy && R.OriginalMaterialSections==1,TEXT("baked exterior and UVs independent of RHI"));
            FX->Rearm();
        }
        if(A) A->Destroy();
    }
    if(I==2)
    {
        auto* A=GetWorld()->SpawnActor<AActor>();
        auto* P=NewObject<UBoxComponent>(A); A->SetRootComponent(P);P->SetBoxExtent({31,35,64}); P->RegisterComponent();
        auto* FX=UBurstLiteLibrary::GetOrAddBurstLite(A);
        Check(FX && FX->StrikePart(P,FVector(31,0,0),-FVector::ForwardVector),TEXT("explicit non-mesh primitive"));
        if(FX)
        {
            const auto R=FX->GetLastReport();
            Check(R.bUsedProxy && R.Source==EBurstSource::Bounds && R.SourceTriangles==12,TEXT("bounds fallback report"));
            FX->Rearm();
        }
        A->Destroy();
        Check(Budget->GetCounters().ActivePieces==0,TEXT("fallback cleanup"));
        FinishRun();
    }
}

void ALabMode::ObjectInput()
{
    const int32 I=FrameNo-18;
    const auto Key=[&](int32 At,FKey Code)
    {
        if (I!=At && I!=At+1) return;
        FInputKeyEventArgs E;
        E.Key=Code; E.InputDevice=FInputDeviceId::CreateFromInternalId(0);
        E.Event=I==At?IE_Pressed:IE_Released; E.AmountDepressed=I==At?1.f:0.f;
        E.Viewport=GetWorld()->GetGameViewport()->Viewport;
        PC->InputKey(E);
    };
    Key(0,EKeys::Four);Key(5,EKeys::SpaceBar);Key(13,EKeys::P);
    Key(19,EKeys::E);Key(23,EKeys::Z);Key(27,EKeys::M);Key(32,EKeys::SpaceBar);
    Key(61,EKeys::S);Key(66,EKeys::P);Key(71,EKeys::Right);Key(77,EKeys::F);Key(87,EKeys::R);
    if(I==4) Check(Mode==3 && Model==0 && ObjectFX,TEXT("4 selects generic mode"));
    if(I==12) Check(SubjectState()==EBurstState::Flying && Report.ShellPieces>1,TEXT("space explodes a normal actor"));
    if(I==17) Check(bHolding && Age()>.02f,TEXT("pause a generic effect"));
    if(I==31) Check(Model==1 && Style==1 && bOriginal,TEXT("E Z M routing"));
    if(I==60) Check(SubjectState()==EBurstState::Flying && ObjectReport.OriginalMaterialSections==1,TEXT("hammer and original material"));
    if(I==70) {SeekPos=Age();Check(bSlow && bHolding,TEXT("slow and hold"));}
    if(I==75) Check(FMath::IsNearlyEqual(Age(),SeekPos+1.f/60,.001f),TEXT("step original material"));
    if(I==81) Check(Lead<0 && Seed==761,TEXT("repeat same input"));
    if(I==90)
    {
        Check(SubjectState()==EBurstState::Intact,TEXT("reset object"));
        MouseX=87;MouseY=182+48*3;ClickUI();
        Check(Style==3 && ObjectFX->Pattern==EBurstPattern::Splinter,TEXT("preset button"));
        MouseX=ViewW-96;MouseY=135;ClickUI();
        Check(Model==2,TEXT("object button"));
        MouseY=202;ClickUI();
        Check(!bOriginal,TEXT("appearance button"));
    }
    if(I==94)
    {
        MouseX=ViewW*.5f;MouseY=ViewH*.5f;
        bHover=Aim(MouseX*UIMult,MouseY*UIMult,MousePoint);
        ClickUI();
        Check(bHover && bLaunched,TEXT("surface click"));
        MouseX=ViewW*.5f-420;MouseY=ViewH-88;ClickUI();
        Check(bHolding && SubjectState()==EBurstState::Flying && Report.ImpactPoint.Equals(MousePoint,.5),TEXT("scrub selected hit"));
    }
    if(I==99)
    {
        Select(0);
        Check(!Workpiece && !ObjectFX && Budget->GetCounters().ActivePieces==0,TEXT("no leaked batch on mode change"));
        FinishRun();
    }
}

void ALabMode::ObjectAsync()
{
    const int32 I=FrameNo-18;
    bShowUI=false;
    if(I==0)
    {
        CycleObject(1);
        ObjectFX->bAsyncBuild=true;
        SetObjectPose(1,1,.102f,19,false);
        Check(ObjectReport.bBuilding && ObjectReport.bBackground && Report.AccentShapes>0 && Report.ShellPieces==0,
            TEXT("immediate impact while cuts run on worker"));
        auto* P=Workpiece->FindComponentByClass<UStaticMeshComponent>();
        Check(P && !P->bHiddenInGame && !P->IsCollisionEnabled(),TEXT("retain visible shell without gameplay collision until ready"));
        Check(Budget->GetCounters().ActiveBursts==1 && Budget->GetCounters().ActivePieces==77,TEXT("reserves maximum before background cut"));
    }
    if(I==25)
    {
        Check(!ObjectReport.bBuilding && ObjectReport.ReadyMs>0 && ObjectReport.GeometryMs>0 && ObjectReport.CommitMs>0,
            TEXT("completion and timing"));
        Check(FMath::IsNearlyEqual(ObjectFX->GetAge(),.102f,.0001f) && Report.ShellPieces>0,TEXT("finish in paused pose"));
        Check(Workpiece->FindComponentByClass<UStaticMeshComponent>()->bHiddenInGame,TEXT("hide source at geometry submission"));
        Check(Budget->GetCounters().ActivePieces==Report.ShellPieces+Report.Chips,TEXT("reservation corrected to final count"));
        Table=FString::Printf(TEXT("path,main,triangles,vertices\nworker,%d,%d,%d\n"),Report.ShellPieces,Report.Triangles,Report.Vertices);
        Capture(TEXT("worker"));
    }
    if(I==29)
    {
        const auto Before=Report;
        ResetState();
        ObjectFX->bAsyncBuild=false;
        SetObjectPose(1,1,.102f,19,false);
        Check(!ObjectReport.bBuilding && !ObjectReport.bBackground && Report.ShellPieces==Before.ShellPieces &&
            Report.Triangles==Before.Triangles && Report.Vertices==Before.Vertices && Report.Chips==Before.Chips,
            TEXT("same topology for immediate and worker paths"));
        Table+=FString::Printf(TEXT("immediate,%d,%d,%d\n"),Report.ShellPieces,Report.Triangles,Report.Vertices);
    }
    if(I==35) Capture(TEXT("immediate"));
    if(I==38)
    {
        ResetState();
        ObjectFX->bAsyncBuild=true;
        for(int32 J=0;J<4;++J)
        {
            ObjectFX->ExplodeAtCenter(1.f,89+J);
            Check(ObjectFX->GetLastReport().bBuilding,TEXT("admitted pending effect"));
            ObjectFX->Rearm();
            Check(!Budget->GetCounters().ActivePieces && !ObjectFX->GetLastReport().bBuilding &&
                !Workpiece->FindComponentByClass<UStaticMeshComponent>()->bHiddenInGame,TEXT("reset drains in-flight job"));
        }
    }
    if(I==40)
    {
        CycleObject(2);
        ObjectFX->bAsyncBuild=true;
        ObjectFX->Lifetime=.45f;
        ObjectFX->Tuning.bAccents=false;
        ObjectFX->ExplodeAtCenter();
        ObjectFX->SetPlayback(.10f,0);
        Check(ObjectFX->GetLastReport().bBuilding && !ObjectFX->GetLastReport().Burst.AccentShapes,TEXT("background without accents"));
        Workpiece->Destroy(); Workpiece=nullptr;ObjectFX=nullptr;
        Check(Budget->GetCounters().ActiveBursts==1,TEXT("pending work outlives source"));
    }
    if(I==74)
    {
        Check(!Budget->GetCounters().ActiveBursts && !Budget->GetCounters().ActivePieces,TEXT("no held reservations after deletion"));
        CycleObject(0);
        ObjectFX->bAsyncBuild=true; ObjectFX->CullDistance=0;
        auto* First=Workpiece->FindComponentByClass<UStaticMeshComponent>();
        for(int32 J=1;J<12;++J)
        {
            auto* P=NewObject<UStaticMeshComponent>(Workpiece);
            P->SetStaticMesh(First->GetStaticMesh());
            P->SetupAttachment(Workpiece->GetRootComponent());
            P->SetRelativeLocation(FVector(0,170.*J,1.5));
            P->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
            P->SetGenerateOverlapEvents(false);
            P->RegisterComponent();
        }
        ObjectFX->BakeSources();
        Check(ObjectFX->BakedMeshCount==1,TEXT("one shared snapshot for twelve parts"));
    }
    if(I==74 || I==75)
    {
        int32 Started=0,Skipped=0;
        TInlineComponentArray<UStaticMeshComponent*> Parts(Workpiece);
        for(auto* P:Parts)
        {
            const int32 J=FMath::RoundToInt(P->GetRelativeLocation().Y/170.);
            if((I==74)!=(J<8)) continue;
            ObjectFX->Pattern=EBurstPattern(J%5);
            Check(ObjectFX->StrikePart(P,P->Bounds.Origin,FVector::ForwardVector,INDEX_NONE,1,19+J),TEXT("logical break for each sub-part"));
            const auto R=ObjectFX->GetLastReport();
            Started+=R.Burst.Outcome==EBurstOutcome::Played;
            Skipped+=R.Burst.Outcome==EBurstOutcome::Budget;
        }
        Check(Started==(I==74?4:2) && Skipped==(I==74?4:2),TEXT("shared per-frame admissions"));
        Check(Budget->GetCounters().ActiveBursts==(I==74?4:6) && Budget->GetCounters().ActivePieces<=600,
            TEXT("concurrent pending and active budget"));
    }
    if(I==110)
    {
        TInlineComponentArray<UStaticMeshComponent*> Parts(Workpiece);
        Check(Parts.Num()==12 && Budget->GetCounters().ActiveBursts==6,TEXT("six simultaneous batches"));
        for(auto* P:Parts)
            Check(P->bHiddenInGame && !P->IsCollisionEnabled(),TEXT("admitted and skipped parts both hidden"));
        ObjectFX->Rearm();
        for(auto* P:Parts)
            Check(!P->bHiddenInGame && P->IsCollisionEnabled(),TEXT("restore visibility and collision across parts"));
        Check(!Budget->GetCounters().ActiveBursts && !Budget->GetCounters().ActivePieces,TEXT("multi-part cleanup"));
        FinishRun();
    }
}

void ALabMode::ObjectPerf()
{
    constexpr int32 Trials=32, Warm=12, CaptureFrames=24, Total=Warm+1+CaptureFrames;
    constexpr int32 Profiles=6, Cases=Profiles*4;
    const int32 N=FrameNo-18,Trial=N/Total,J=N%Total;
    const double Now=FPlatformTime::Seconds();
    if(N==0)
    {
        bShowUI=false;bCameraKick=false;
        Table=TEXT("round,case,model,profile,frame,seed,wall_ms,game_ms,render_ms,gpu_ms,trigger_ms,source,proxy,pieces,chips,sections,triangles,original_groups,draws,background,building,geometry_ms,commit_ms,ready_ms,vertices\n");
        Table.Reserve(Cases*Trials*CaptureFrames*164);
    }
    if(Trial>=Trials*Cases){FinishRun();return;}
    const int32 Pass=Trial/Cases, Id=(Trial%Cases+Pass*7)%Cases,Subject=Id/Profiles,ProfileId=Id%Profiles;
    if(J==0)
    {
        Tier=ProfileId==1?EBurstDetail::Economy:ProfileId==4?EBurstDetail::CloseUp:EBurstDetail::Balanced;
        bOriginal=ProfileId==3;
        Style=0;
        if(Mode!=3 || Model!=Subject) CycleObject(Subject);
        else ResetState();
        ObjectFX->bAsyncBuild=ProfileId!=5;
    }
    if(J==Warm && ProfileId>0)
    {
        Request(Bullseye());Seed=101+Pass*187;
        Impact();
        Check(SubjectState()==EBurstState::Flying && Report.Detail==Tier && (Report.ShellPieces>1 || ObjectReport.bBuilding),TEXT("generic admitted"));
    }
    if(J>Warm)
    {
        if(J==Total-1 && ProfileId)
        {
            Check(!ObjectReport.bBuilding && ObjectReport.ReadyMs>0 && Report.ShellPieces>1 && Report.Chips>0,TEXT("fully generated"));
            Check(!ObjectReport.ProxyMeshes && (ProfileId!=3 || ObjectReport.OriginalMaterialSections>0),TEXT("correct geometry source"));
        }
        const double Unit=FPlatformTime::GetSecondsPerCycle()*1.e3;
        Table+=FString::Printf(TEXT("%d,%d,%d,%d,%d,%d,%.6f,%.6f,%.6f,%.6f,%.6f,%d,%d,%d,%d,%d,%d,%d,%d,%d,%d,%.6f,%.6f,%.6f,%d\n"),
            Pass,Id,Subject,ProfileId,J-Warm-1,Seed,(Now-PrevClock)*1.e3,GGameThreadTime*Unit,GRenderThreadTime*Unit,
            RHIGetGPUFrameCycles()*Unit,J==Warm+1?LastBuildMs:0.f,ObjectReport.SourceTriangles,ObjectReport.ProxyMeshes,
            Report.ShellPieces,Report.Chips,Report.Sections,Report.Triangles,ObjectReport.OriginalMaterialSections,GNumDrawCallsRHI[0],
            int32(ObjectReport.bBackground),int32(ObjectReport.bBuilding),ObjectReport.GeometryMs,ObjectReport.CommitMs,ObjectReport.ReadyMs,Report.Vertices);
    }
    PrevClock=Now;
}
