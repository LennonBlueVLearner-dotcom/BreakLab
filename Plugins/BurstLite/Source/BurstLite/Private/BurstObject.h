#pragma once

#include "BurstBuild.h"
#include "BurstLiteComponent.h"

namespace BurstObject
{
    // Positions and normals are world-aligned and relative to the effect origin.
    // Avoid precision loss at large world coordinates by subtracting the origin before narrowing.
    struct FPoint
    {
        FVector3f P=FVector3f::ZeroVector;
        FVector3f N=FVector3f::UpVector;
        FVector3f U=FVector3f::ForwardVector;
        FVector2f UV=FVector2f::ZeroVector;
        FColor Color=FColor::White;
        bool bFlip=false;
    };

    struct FFace
    {
        FPoint V[3];
        int32 Slot=INDEX_NONE; // negative slots mark freshly cut faces
    };

    struct FPart
    {
        TArray<FFace> Faces;
        FBox3f Box=FBox3f(ForceInit);
        float Weight=0;
        bool bEnd=false;
        void Update();
    };

    struct FChoice
    {
        UPrimitiveComponent* Primitive=nullptr;
        FTransform Pose=FTransform::Identity;
        FBox World=FBox(ForceInit);
        int32 Item=INDEX_NONE;
    };

    struct FSlot
    {
        UMaterialInterface* Material=nullptr;
        FLinearColor Color=FLinearColor::White;
        bool bTransfer=false;
    };

    struct FInput
    {
        TArray<FPart> Parts;
        TArray<FSlot> Slots;
        BurstGeo::FSpec Spec;
        EBurstPattern Pattern=EBurstPattern::Blast;
        FVector Grain=FVector::UpVector;
        FLinearColor Tint=FLinearColor::White;
        FName Parameter;
        FVector Origin=FVector::ZeroVector;
        bool bOriginal=false;
        int32 MainLimit=24;
        int32 NumChips=28;
        int32 SourceLimit=2500;
        int32 MaterialLimit=4;
        int32 Slot(UMaterialInterface* Material,bool bTransfer);
    };

    struct FDrawGroup
    {
        UMaterialInterface* Material=nullptr;
        FProcMeshSection Mesh;
        TArray<int32> Ids;
        TArray<FVector> Positions,Normals;
        TArray<FProcMeshTangent> Tangents;
    };

    struct FOutput
    {
        BurstGeo::FBatch GPU;
        TArray<FDrawGroup> Original;
        TArray<BurstGeo::FMotion> Motion;
    };

    bool ReadSkinned(const FChoice& Target,FInput& Input,FPart& Part);
    bool ShapeBones(const FChoice& Target,FInput& Input,FPart& Part);
    void AppendBox(FPart& Part,FVector Size,FTransform Pose,int32 Slot,FVector Origin);
    void AppendRound(FPart& Part,FVector Extent,double HalfLength,FTransform Pose,int32 Slot,FVector Origin,int32 Sides=8);
    void SelectParts(const UBurstLiteComponent& Config,UPrimitiveComponent* Only,const FVector& Hit,int32 Item,TArray<FChoice>& Out);
    bool ReduceSnapshot(FBurstStaticSnapshot& S,int32 Limit);
    bool ReadStatic(UStaticMesh* Mesh,FBurstStaticSnapshot& Out,int32 Limit,bool bAuthoring=false);
    void Gather(const UBurstLiteComponent& Config,const TArray<FChoice>& Targets,FInput& Input,FBurstObjectReport& Report);
    void Plan(const UBurstLiteComponent& Config,int32 Tier,FInput& Input);
    void Divide(FInput& Input,FRandomStream& R);
    void ImpactLayer(const FInput& Input,FOutput& Result);
    void Fracture(FInput& Input,FOutput& Result);
    void Describe(const FOutput& Result,FBurstObjectReport& Report);
}
