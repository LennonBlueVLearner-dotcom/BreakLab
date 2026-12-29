#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BurstObject.h"
#include "Tasks/Task.h"
#include "BurstLiteDebris.generated.h"

/** One movable batch per admitted hit, detached from the source actor. */
UCLASS(NotPlaceable, Transient, NotBlueprintable)
class ABurstLiteDebris : public AActor
{
    GENERATED_BODY()
public:
    ABurstLiteDebris();
    void Start(BurstObject::FOutput&& Data, UMaterialInterface* SurfaceMaterial, UMaterialInterface* AccentMaterial,
               float Life,float Depth,int32 Reservation);
    void StartBackground(BurstObject::FInput&& Input,UMaterialInterface* SurfaceMaterial,UMaterialInterface* AccentMaterial,
                         float Life,int32 Reservation,UBurstLiteComponent* OwnerFX,double RequestTime);
    bool Seek(float Seconds,float Rate);
    /** Hold a visible shell while a worker is cutting. Its gameplay collision is disabled immediately. */
    void KeepShellUntilReady(UPrimitiveComponent* Primitive) { DeferredHide.Add(Primitive); }
    float Age() const;
    void ResumeIfPaused() { if(Speed==0.f) Seek(Age(),1.f); }
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;

private:
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Mesh;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Flight;
    UPROPERTY(Transient) TObjectPtr<UMaterialInstanceDynamic> Accents;
    struct FWork
    {
        BurstObject::FInput Input;
        BurstObject::FOutput Result;
        float GeometryMs=0;
    };
    TSharedPtr<FWork,ESPMode::ThreadSafe> Pending;
    UE::Tasks::FTask WorkTask;
    TWeakObjectPtr<UBurstLiteComponent> Source;
    double RequestedAt=0.;
    TArray<TWeakObjectPtr<UPrimitiveComponent>> DeferredHide;
    void HideShells();
    void CommitBackground();
    void SetupFlight(UMaterialInterface* Material);
    TArray<BurstObject::FDrawGroup> Groups;
    TArray<BurstGeo::FMotion> Motion;
    struct FPose { FVector Pivot,Travel; FQuat Rotation; double Fade=1.,Flatten=1.,Floor=0.; };
    TArray<FPose> Poses;
    FTimerHandle Timer;
    double StartTime=0.;
    float Offset=0.f,Speed=1.f,Duration=0.f,Plane=0.f;
    int32 Reserved=0, FirstGroup=0;
    void Animate(float T);
    void Expire();
};
