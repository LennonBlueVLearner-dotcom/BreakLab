#pragma once

#include "CoreMinimal.h"
#include "BurstLiteProp.h"
#include "Components/ActorComponent.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "BurstLiteComponent.generated.h"

class ABurstLiteDebris;
class UStaticMesh;
class UMaterialInterface;
class UPrimitiveComponent;
class FObjectPreSaveContext;

// Keep these names stable for Blueprint serialization.
UENUM(BlueprintType)
enum class EBurstPattern : uint8
{
    Blast UMETA(DisplayName="Blast / Radial chunks"),
    Shatter UMETA(DisplayName="Shatter / Brittle shards"),
    Pierce UMETA(DisplayName="Pierce / Directional jet"),
    Splinter UMETA(DisplayName="Splinter / Long strips"),
    Lift UMETA(DisplayName="Lift / Rising fragments")
};

UENUM(BlueprintType)
enum class EBurstFinish : uint8
{
    GPU UMETA(DisplayName="GPU / Tinted fragments"),
    Original UMETA(DisplayName="Original materials / Batched CPU motion")
};

UENUM(BlueprintType)
enum class EBurstSource : uint8
{
    RenderMesh, BakedMesh, ProceduralMesh, DynamicMesh, SkinnedPose,
    CollisionMesh, BoneShapes, Bounds, Mixed, None
};

USTRUCT(BlueprintType)
struct BURSTLITE_API FBurstObjectReport
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Burst") FBurstReport Burst;
    UPROPERTY(BlueprintReadOnly, Category="Burst") EBurstPattern Pattern = EBurstPattern::Blast;
    UPROPERTY(BlueprintReadOnly, Category="Burst") EBurstSource Source = EBurstSource::None;
    UPROPERTY(BlueprintReadOnly, Category="Burst") int32 AffectedComponents = 0;
    UPROPERTY(BlueprintReadOnly, Category="Burst") int32 ReadMeshes = 0;
    UPROPERTY(BlueprintReadOnly, Category="Burst") int32 ProxyMeshes = 0;
    UPROPERTY(BlueprintReadOnly, Category="Burst") int32 SourceTriangles = 0;
    UPROPERTY(BlueprintReadOnly, Category="Burst") int32 OriginalMaterialSections = 0;
    UPROPERTY(BlueprintReadOnly, Category="Burst") int32 InstanceIndex = -1;
    UPROPERTY(BlueprintReadOnly, Category="Burst") bool bSimplified = false;
    UPROPERTY(BlueprintReadOnly, Category="Burst") bool bUsedProxy = false;
    UPROPERTY(BlueprintReadOnly, Category="Burst") bool bBuilding = false;
    UPROPERTY(BlueprintReadOnly, Category="Burst") bool bBackground = false;
    UPROPERTY(BlueprintReadOnly, Category="Burst") float GeometryMs = 0.f;
    UPROPERTY(BlueprintReadOnly, Category="Burst") float CommitMs = 0.f;
    UPROPERTY(BlueprintReadOnly, Category="Burst") float ReadyMs = 0.f;
};

USTRUCT()
struct FBurstStaticSnapshot
{
    GENERATED_BODY()

    UPROPERTY() TObjectPtr<UStaticMesh> Mesh;
    UPROPERTY() bool bReduced=false;
    UPROPERTY() TArray<FVector3f> Positions;
    UPROPERTY() TArray<FVector3f> Normals;
    UPROPERTY() TArray<FVector3f> Tangents;
    UPROPERTY() TArray<FVector2f> UV;
    UPROPERTY() TArray<uint8> Flip;
    UPROPERTY() TArray<FColor> Colors;
    UPROPERTY() TArray<uint32> Indices;
    UPROPERTY() TArray<int32> Slots;
};

/** Apply to an existing actor. No asset edits, original mesh replacement, or per-piece actors required. */
UCLASS(Blueprintable, ClassGroup=(Effects), meta=(BlueprintSpawnableComponent,DisplayName="Burst Lite Fracture"))
class BURSTLITE_API UBurstLiteComponent : public UActorComponent
{
    GENERATED_BODY()

public:
    UBurstLiteComponent();

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Effect")
    EBurstPattern Pattern=EBurstPattern::Blast;

    /** GPU uses vertex colors, a material color parameter and Tint. Original also carries the source material and UV0. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Effect")
    EBurstFinish Finish=EBurstFinish::GPU;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Effect")
    FBurstTuning Tuning;

    /** Optional translucent Shatter effect for single thin surfaces. Economy always uses opaque shading. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Effect")
    bool bTranslucentShards=false;

    /** Multiplier for GPU shard colors and exposed fracture faces. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Effect")
    FLinearColor Tint=FLinearColor::White;

    /** Material vector parameter to sample before looking for common names. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Effect")
    FName ColorParameter=TEXT("BaseColor");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Effect",meta=(ClampMin=.45,ClampMax=5))
    float Lifetime=2.1f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Effect")
    TObjectPtr<USoundBase> ImpactSound;

    /** Local wood-fiber axis for Splinter. Zero selects the longest object dimension. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Effect")
    FVector GrainAxis=FVector::ZeroVector;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Performance")
    EBurstDetail Detail=EBurstDetail::Balanced;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Performance",meta=(ClampMin=0))
    float CullDistance=3500.f;

    /** Offload cuts for complex GPU effects. Disable for immediate access to final geometry counts. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Performance")
    bool bAsyncBuild=true;

    /** Optional. A positive value caps main pieces before detail reduction. Chips are still budgeted. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Performance",meta=(ClampMin=0,ClampMax=72))
    int32 PieceLimit=0;

    /** A single, optional downward visibility trace finds a horizontal catch plane at the hit. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Motion")
    bool bTraceFloor=true;

    /** Fallback ground distance, measured downwards from the bottom of the subject in cm. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Motion",meta=(ClampMin=0,ClampMax=3000))
    float FloorDepth=0.f;

    /** Leave empty to gather visible mesh components. A tag restricts collection to specific primitives. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Target")
    FName SourceTag;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Target")
    FName IgnoreTag=TEXT("BurstIgnore");

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Target")
    bool bIncludeChildActors=false;

    /** Size used for an actor with no renderable primitives. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Target",meta=(ClampMin=1))
    FVector FallbackSize=FVector(64,64,64);

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Target")
    bool bHideSource=true;

    /** Disables selected primitive collision only. A separate capsule or trigger remains under gameplay control. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Target")
    bool bDisableSourceCollision=true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Damage")
    bool bBreakOnDamage=true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Damage",meta=(ClampMin=0))
    float DamageThreshold=1.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Damage")
    int32 DamageSeed=17;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Damage",meta=(ClampMin=.15,ClampMax=2.5))
    float DamageStrength=1.f;

    /** Optional Actor Hit trigger. Physics bodies need Simulation Generates Hit Events. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Contact")
    bool bBreakOnHit=false;

    /** Physics impulse (kg cm/s). Zero disables the impulse test. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Contact",meta=(ClampMin=0))
    float MinHitImpulse=3500.f;

    /** Relative speed along the contact normal (cm/s), useful for swept movement. Zero disables this test. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Contact",meta=(ClampMin=0))
    float MinHitSpeed=350.f;

    /** Editor only. Capture a bounded LOD per unique static mesh when the actor is saved. */
    UPROPERTY(EditAnywhere, BlueprintReadOnly, Category="Burst Lite|Source")
    bool bBakeOnSave=true;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Burst Lite|Source")
    int32 BakedMeshCount=0;

    /** Store mesh data on this component for GPU-only cooked static meshes. Does not edit source assets. */
    UFUNCTION(BlueprintCallable, CallInEditor, Category="Burst Lite|Source")
    void BakeSources();

    UFUNCTION(BlueprintCallable, CallInEditor, Category="Burst Lite|Source")
    void ClearBakedSources();

    /** Try the selected preset in Simulate/PIE. The second press restores the instance. */
    UFUNCTION(BlueprintCallable, CallInEditor, Category="Burst Lite|Preview",meta=(DisplayName="试爆或复原 / Test or Reset"))
    void TestOrReset();

    /** Fires once per logical break even when the visual budget is exhausted. */
    UPROPERTY(BlueprintAssignable, Category="Burst Lite")
    FBurstLiteBroken OnBroken;

    /** Latest effect has submitted its complete mesh. Query Get Last Report for final counts. */
    UPROPERTY(BlueprintAssignable, Category="Burst Lite")
    FBurstLiteBroken OnFragmentsReady;

    UFUNCTION(BlueprintCallable, Category="Burst Lite")
    bool Strike(FVector WorldHit,FVector WorldDirection,float Strength=1.f,int32 Seed=17);

    UFUNCTION(BlueprintCallable, Category="Burst Lite")
    bool ExplodeAtCenter(float Strength=1.f,int32 Seed=17);

    /** Independent hits can break multiple parts of the same actor. For ISM/HISM pass Hit.Item. Rearm restores them together. */
    UFUNCTION(BlueprintCallable, Category="Burst Lite")
    bool StrikePart(UPrimitiveComponent* Part,FVector WorldHit,FVector WorldDirection,int32 InstanceIndex=-1,float Strength=1.f,int32 Seed=17);

    UFUNCTION(BlueprintCallable, Category="Burst Lite")
    bool StrikeHit(const FHitResult& Hit,FVector Direction,float Strength=1.f,int32 Seed=17,bool bOnlyHitPart=false);

    /** Restore all selected parts and instances and stop their effects. */
    UFUNCTION(BlueprintCallable, Category="Burst Lite")
    void Rearm();

    UFUNCTION(BlueprintCallable, Category="Burst Lite")
    void FinishBurst();

    UFUNCTION(BlueprintPure, Category="Burst Lite")
    EBurstState GetBurstState() const;

    UFUNCTION(BlueprintPure, Category="Burst Lite")
    FBurstObjectReport GetLastReport() const {return Report;}

    UFUNCTION(BlueprintPure, Category="Burst Lite|Playback")
    float GetAge() const;

    UFUNCTION(BlueprintCallable, Category="Burst Lite|Playback")
    bool SetPlayback(float Seconds,float Rate=1.f);

    UFUNCTION(BlueprintPure, Category="Burst Lite")
    FVector GetBurstCenter() const;

    /** Safe to call in construction and before the first hit. */
    const TArray<FBurstStaticSnapshot>& GetSnapshots() const {return Snapshots;}

    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
#if WITH_EDITOR
    virtual void PreSave(FObjectPreSaveContext SaveContext) override;
#endif

private:
    friend class ABurstLiteDebris;
    struct FSourceState
    {
        TWeakObjectPtr<UPrimitiveComponent> Part;
        bool bWasHidden=false;
        bool bWasSimulating=false;
        bool bChangedHidden=false;
        bool bChangedCollision=false;
        ECollisionEnabled::Type Collision=ECollisionEnabled::NoCollision;
        int32 Index=INDEX_NONE;
        FTransform Instance=FTransform::Identity;
        FTransform Masked=FTransform::Identity;
    };
    TArray<FSourceState> Previous;
    TArray<TWeakObjectPtr<ABurstLiteDebris>> Earlier;
    bool bPartHits=false;
    void ReleasePlayback();
    UPROPERTY() TArray<FBurstStaticSnapshot> Snapshots;
    UPROPERTY(Transient) TObjectPtr<ABurstLiteDebris> Active;
    UPROPERTY() TObjectPtr<UMaterialInterface> ShardMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> GlassMaterial;
    UPROPERTY() TObjectPtr<UMaterialInterface> AccentMaterial;
    FBurstObjectReport Report;
    bool bSpent=false;
    float PlayedLife=0.f;
    bool Execute(UPrimitiveComponent* Only,FVector Hit,FVector Direction,int32 Item,float Strength,int32 Seed,bool bCenter);
    void RestoreSources();
    void CaptureSources();
    UFUNCTION() void OnImpact(AActor* SelfActor,AActor* OtherActor,FVector NormalImpulse,const FHitResult& Hit);
    UFUNCTION() void AnyDamage(AActor* Damaged,float Amount,const UDamageType* Type,AController* Instigator,AActor* Causer);
    UFUNCTION() void PointDamage(AActor* Damaged,float Amount,AController* Instigator,FVector Point,UPrimitiveComponent* Part,FName Bone,FVector Shot,const UDamageType* Type,AActor* Causer);
    UFUNCTION() void RadialDamage(AActor* Damaged,float Amount,const UDamageType* Type,FVector Origin,const FHitResult& Hit,AController* Instigator,AActor* Causer);
};

/** Blueprint entry points for objects that were not authored as breakable. */
UCLASS()
class BURSTLITE_API UBurstLiteLibrary : public UBlueprintFunctionLibrary
{
    GENERATED_BODY()
public:
    UFUNCTION(BlueprintCallable, Category="Burst Lite", meta=(DisplayName="Get or Add Burst Lite",DefaultToSelf="Target"))
    static UBurstLiteComponent* GetOrAddBurstLite(AActor* Target);

    UFUNCTION(BlueprintCallable, Category="Burst Lite", meta=(DisplayName="Explode Actor",DefaultToSelf="Target"))
    static UBurstLiteComponent* ExplodeActor(AActor* Target,EBurstPattern Pattern=EBurstPattern::Blast,float Strength=1.f,int32 Seed=17);

    UFUNCTION(BlueprintCallable, Category="Burst Lite", meta=(DisplayName="Explode Hit"))
    static UBurstLiteComponent* ExplodeHit(const FHitResult& Hit,FVector Direction,EBurstPattern Pattern=EBurstPattern::Pierce,float Strength=1.f,int32 Seed=17,bool bOnlyHitPart=false);
};
