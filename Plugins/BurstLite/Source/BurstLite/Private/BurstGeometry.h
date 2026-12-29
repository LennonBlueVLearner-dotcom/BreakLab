#pragma once

#include "BurstLiteProp.h"
#include "ProceduralMeshComponent.h"

namespace BurstGeo
{
    struct FSpec
    {
        FTransform ToWorld = FTransform::Identity;
        FVector Hit = FVector::ZeroVector;     // local surface point
        FVector Direction = FVector::ForwardVector; // normalized world direction
        double Width = 164, Height = 142, Wall = .95, Strength = 1, Depth = 0;
        int32 Tier = 1, Seed = 17;
        bool bGlass = true;
        FBurstTuning Tuning;
    };
    struct FBatch
    {
        FProcMeshSection Main;
        FProcMeshSection Accent;
        int32 Pieces = 0, Chips = 0, Accents = 0;
    };

    int32 PieceCost(bool bGlass, int32 Tier);
    bool Ray(const FSpec& S, FVector Origin, FVector Direction, FVector& LocalHit);
    FVector SurfacePoint(const FSpec& S, FVector LocalHit);
    void BuildBody(const FSpec& S, FProcMeshSection& Mesh);
    void Fracture(const FSpec& S, FBatch& Batch);
    void AddImpactLayer(const FSpec& S, FBatch& Batch, FRandomStream& R);
}
