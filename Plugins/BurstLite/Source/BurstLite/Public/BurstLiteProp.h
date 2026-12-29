#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BurstLiteProp.generated.h"

class UProceduralMeshComponent;
class UBoxComponent;
class UMaterialInstanceDynamic;
class USoundBase;

UENUM(BlueprintType)
enum class EBurstBody : uint8
{
    Window,
    Vase
};

UENUM(BlueprintType)
enum class EBurstDetail : uint8
{
    Economy,
    Balanced,
    CloseUp
};

UENUM(BlueprintType)
enum class EBurstState : uint8
{
    Intact,
    Flying,
    Spent
};

UENUM(BlueprintType)
enum class EBurstOutcome : uint8
{
    Played,
    Distance,
    Budget,
    Server,
    MissingMaterial,
    NotTriggered
};

USTRUCT(BlueprintType)
struct BURSTLITE_API FBurstTuning
{
    GENERATED_BODY()

    /** Speed parallel to the blow, including entry spall in the opposite direction. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst", meta=(ClampMin=0, ClampMax=2.5))
    float AxialScale = 1.f;

    /** Spread in the plane perpendicular to the blow. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst", meta=(ClampMin=0, ClampMax=2.5))
    float SpreadScale = 1.f;

    /** World-space vertical boost (cm/s), before the overall impact multiplier. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst", meta=(ClampMin=-150, ClampMax=300))
    float ExtraLift = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst", meta=(ClampMin=0, ClampMax=2.5))
    float SpinScale = 1.f;

    /** Zero = break simultaneously. Larger values separate central and peripheral release. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst", meta=(ClampMin=0, ClampMax=3))
    float DelayScale = 1.f;

    /** Disable the additive impact layer independently of shard count. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst")
    bool bAccents = true;
};

USTRUCT(BlueprintType)
struct BURSTLITE_API FBurstReport
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    EBurstOutcome Outcome = EBurstOutcome::NotTriggered;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    EBurstDetail Detail = EBurstDetail::Balanced;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 ShellPieces = 0;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 Chips = 0;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 AccentShapes = 0;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 Sections = 0;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 Triangles = 0;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 Vertices = 0;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    FVector ImpactPoint = FVector::ZeroVector;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    FVector Direction = FVector::ForwardVector;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 Seed = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FBurstLiteBroken, const FBurstReport&, Report);

/**
 * A complete, self-contained breakable object. Origin = centre of base; pane faces local -X.
 * Place in a level or spawn a Blueprint subclass. Keep transform fixed during flight.
 */
UCLASS(Blueprintable, ClassGroup=(Effects))
class BURSTLITE_API ABurstLiteProp : public AActor
{
    GENERATED_BODY()

public:
    ABurstLiteProp();

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Burst Lite")
    TObjectPtr<UBoxComponent> HitProxy;

    UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category="Burst Lite")
    TObjectPtr<UProceduralMeshComponent> Surface;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Shape", meta=(ExposeOnSpawn=true))
    EBurstBody Body = EBurstBody::Window;

    /** Pane width or maximum outside diameter, in centimetres. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Shape", meta=(ClampMin=10,ClampMax=500,ExposeOnSpawn=true))
    float Width = 164.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Shape", meta=(ClampMin=10,ClampMax=500,ExposeOnSpawn=true))
    float Height = 142.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Shape", meta=(ClampMin=0.1,ClampMax=5))
    float Thickness = 0.95f;

    /** Horizontal catch plane, world cm below the actor origin. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Motion", meta=(ClampMin=0,ClampMax=1000))
    float FloorDepth = 0.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Motion", meta=(ClampMin=0.45,ClampMax=5))
    float Lifetime = 2.1f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Motion")
    FBurstTuning Tuning;

    /** Maximum tier, subject to distance and the per-world budget. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Performance")
    EBurstDetail Detail = EBurstDetail::Balanced;

    /** At 35% of this range cap detail to Balanced, at 65% to Economy. Zero disables distance LOD. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Performance", meta=(ClampMin=0))
    float CullDistance = 2600.f;

    /** One thin translucent face plus cut edges. Economy always uses opaque wedges. */
    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Performance")
    bool bTranslucentGlass = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Gameplay")
    bool bBreakOnDamage = true;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Gameplay", meta=(ClampMin=0))
    float DamageThreshold = 1.f;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Gameplay")
    int32 DamageSeed = 17;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst Lite|Gameplay")
    TObjectPtr<USoundBase> ImpactSound;

    /** Broadcasts the logical break even when visual admission fails. */
    UPROPERTY(BlueprintAssignable, Category="Burst Lite|Gameplay")
    FBurstLiteBroken OnBroken;

    /** Direction points along the blow, not the outward surface normal. No double break. */
    UFUNCTION(BlueprintCallable, Category="Burst Lite")
    bool Strike(FVector WorldHit, FVector WorldDirection, float Strength=1.f, int32 Seed=17);

    /** Intersection with the pane or the actual swept profile. Works even for aiming a replay. */
    UFUNCTION(BlueprintPure, Category="Burst Lite")
    bool AimRay(FVector WorldOrigin, FVector WorldDirection, FVector& WorldHit) const;

    /** Rebuilds from current shape parameters and restores the simple blocking volume. */
    UFUNCTION(BlueprintCallable, Category="Burst Lite")
    void Rearm();

    /** Seek an active effect. Rate zero holds the pose and its budget until resumed or released. */
    UFUNCTION(BlueprintCallable, Category="Burst Lite|Playback")
    bool SetPlayback(float Seconds, float Rate=1.f);

    UFUNCTION(BlueprintPure, Category="Burst Lite|Playback")
    float GetAge() const;

    UFUNCTION(BlueprintPure, Category="Burst Lite")
    EBurstState GetBurstState() const { return State; }

    UFUNCTION(BlueprintPure, Category="Burst Lite")
    FBurstReport GetLastReport() const { return LastReport; }

    UFUNCTION(BlueprintCallable, Category="Burst Lite")
    void FinishBurst();

    virtual void OnConstruction(const FTransform& Transform) override;
    virtual void BeginPlay() override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    virtual float TakeDamage(float Amount, const FDamageEvent& Event, AController* InstigatorController, AActor* Causer) override;

private:
    void RestoreBody();
    void ReleaseBudget();
    void SetClock(float Seconds, float Rate);

    UPROPERTY() TObjectPtr<UMaterialInterface> Pane;
    UPROPERTY() TObjectPtr<UMaterialInterface> Glaze;
    UPROPERTY() TObjectPtr<UMaterialInterface> Flight;
    UPROPERTY() TObjectPtr<UMaterialInterface> Flare;
    UPROPERTY() TObjectPtr<UMaterialInterface> Crystal;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> ShellMI;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FlightMI;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> FlareMI;

    EBurstState State = EBurstState::Intact;
    FBurstReport LastReport;
    FTimerHandle Expire;
    float ClockStart = 0.f;
    float ClockOffset = 0.f;
    float ClockRate = 1.f;
    float ActiveLife = 0.f;
    int32 Reserved = 0;
    bool bCrystalActive = false;
};

UCLASS(Blueprintable)
class BURSTLITE_API ABurstLiteVase : public ABurstLiteProp
{
    GENERATED_BODY()
public:
    ABurstLiteVase();
};
