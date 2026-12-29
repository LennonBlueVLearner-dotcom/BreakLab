#pragma once
#include "BurstGeometry.h"

namespace BurstGeo
{
    constexpr int32 EdgeSteps[] = {3,4,6};
    constexpr int32 RingCount[] = {2,3,4};
    constexpr int32 Columns[] = {7,10,13};
    constexpr int32 Rows[] = {4,6,8};
    constexpr int32 GlassChips[] = {12,46,90};
    constexpr int32 VaseChips[] = {10,36,76};

    // Material CPU/GPU contract. UV0/1 store world-space relative position and delay.
    // UV2/3 store world velocity and spin (or lifetime for additive accents).
    struct FMotion
    {
        FVector Pivot = FVector::ZeroVector;
        FVector Velocity = FVector::ZeroVector;
        double Delay = 0;
        double Spin = 0;
    };

    struct FWriter
    {
        const FSpec& S;
        FProcMeshSection& M;
        FMotion Motion;
        bool bMoving = true;

        FWriter(const FSpec& Spec, FProcMeshSection& Section, bool Moving=true) : S(Spec), M(Section), bMoving(Moving) {}
        int32 Count() const { return M.ProcVertexBuffer.Num(); }

        int32 Put(const FVector& Position, const FVector& Normal, FColor Paint, FVector2D UV = FVector2D::ZeroVector)
        {
            const int32 Id = M.ProcVertexBuffer.AddDefaulted();
            FProcMeshVertex& V = M.ProcVertexBuffer[Id];
            V.Position = Position;
            V.Normal = Normal;
            V.Tangent = FProcMeshTangent(
                (FMath::Abs(Normal.Z) < .95 ? FVector::UpVector : FVector::RightVector).Cross(Normal).GetSafeNormal(), false);
            V.Color = Paint;
            if (bMoving)
            {
                const FVector P = S.ToWorld.TransformVector(Position-Motion.Pivot);
                V.UV0 = FVector2D(P.X, P.Y);
                V.UV1 = FVector2D(P.Z, Motion.Delay);
                V.UV2 = FVector2D(Motion.Velocity.X, Motion.Velocity.Y);
                V.UV3 = FVector2D(Motion.Velocity.Z, Motion.Spin);
            }
            else V.UV0 = UV;
            M.SectionLocalBox += Position;
            return Id;
        }

        void Tri(int32 A, int32 B, int32 C)
        {
            M.ProcIndexBuffer.Add(A);
            M.ProcIndexBuffer.Add(B);
            M.ProcIndexBuffer.Add(C);
        }
        void Quad(int32 A, int32 B, int32 C, int32 D)
        {
            Tri(A,B,C);
            Tri(A,C,D);
        }
        void Face(const FVector& A, const FVector& B, const FVector& C, const FVector& D, FColor Paint)
        {
            const FVector N = (B-A).Cross(D-A).GetSafeNormal(1.e-12, FVector::UpVector);
            const int32 K = Put(A,N,Paint);
            Put(B,N,Paint); Put(C,N,Paint); Put(D,N,Paint);
            Quad(K,K+1,K+2,K+3);
        }
    };

    void GlazedBody(const FSpec& S, FWriter& Writer);
    void SplitPottery(const FSpec& S, FBatch& Batch, FRandomStream& Rand);
    double Radius(const FSpec& S, double UnitZ);
    bool PotteryRay(const FSpec& S, FVector O, FVector D, FVector& Hit);
    FMotion Launch(const FSpec& S, FVector Center, FRandomStream& Rand);
}
