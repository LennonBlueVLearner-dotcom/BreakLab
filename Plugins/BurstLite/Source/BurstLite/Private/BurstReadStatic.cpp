#include "BurstObject.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshResources.h"
#include "Materials/MaterialInterface.h"

namespace BurstObject
{
// Reduce a dense render LOD by collapsing vertices in a small 3D grid.
// Keep one representative per cell. UV seams can simplify on this path. Source assets are never changed.
bool ReduceSnapshot(FBurstStaticSnapshot& S, int32 Limit)
{
    if(S.Indices.Num()/3<=Limit) return true;
    const FBox3f Box(S.Positions);
    FVector3f Ext=Box.GetSize();
    const float Longest=FMath::Max(Ext.GetMax(),.001f);
    int32 Grid=FMath::Max(2,FMath::RoundToInt(FMath::Sqrt(float(Limit)*.26f)));
    TArray<int32> Map;
    Map.SetNumUninitialized(S.Positions.Num());
    for(int32 Iter=0;Iter<5;++Iter,Grid=FMath::Max(1,Grid*2/3))
    {
        FBurstStaticSnapshot Result;
        Result.Mesh=S.Mesh;
        TMap<FIntVector,int32> Cells;
        Cells.Reserve(FMath::Min(S.Positions.Num(),Limit));
        const float Scale=float(Grid)/Longest;
        for(int32 V=0;V<S.Positions.Num();++V)
        {
            const FVector3f P=(S.Positions[V]-Box.Min)*Scale;
            const FIntVector Key(FMath::RoundToInt(P.X),FMath::RoundToInt(P.Y),FMath::RoundToInt(P.Z));
            if(const auto* Found=Cells.Find(Key)){Map[V]=*Found;continue;}
            Map[V]=Result.Positions.Add(S.Positions[V]);
            Cells.Add(Key,Map[V]);
            Result.Normals.Add(S.Normals[V]);
            Result.Tangents.Add(S.Tangents[V]);
            Result.UV.Add(S.UV[V]);
            Result.Flip.Add(S.Flip.IsValidIndex(V)?S.Flip[V]:0);
            Result.Colors.Add(S.Colors[V]);
        }
        for(int32 I=0;I<S.Slots.Num();++I)
        {
            const int32 A=Map[S.Indices[3*I]],B=Map[S.Indices[3*I+1]],C=Map[S.Indices[3*I+2]];
            if(A==B || B==C || C==A) continue;
            Result.Indices.Add(A); Result.Indices.Add(B); Result.Indices.Add(C);
            Result.Slots.Add(S.Slots[I]);
            if(Result.Slots.Num()>Limit) break;
        }
        if(Result.Slots.Num()>=1 && Result.Slots.Num()<=Limit)
        {
            Result.bReduced=true;
            S=MoveTemp(Result);
            return true;
        }
        if(Grid<=1) break;
    }
    S={};
    return false;
}

bool ReadStatic(UStaticMesh* Mesh,FBurstStaticSnapshot& Out,int32 Limit,bool bAuthoring)
{
    if(!Mesh || Limit<1) return false;
#if WITH_EDITOR
    if(Mesh->IsCompiling()) return false;
#endif
    const FStaticMeshRenderData* Data=Mesh->GetRenderData();
    if(!Data) return false;
    const FStaticMeshLODResources* Chosen=nullptr;
    const int32 MaxFaces=bAuthoring?96000:FMath::Max(Limit*4,6000);
    int32 Smallest=MaxFaces+1;
    for(int32 I=Data->CurrentFirstLODIdx;I<Data->LODResources.Num();++I)
    {
        const auto& L=Data->LODResources[I];
        const int32 N=L.IndexBuffer.GetNumIndices()/3;
        const auto& Pos=L.VertexBuffers.PositionVertexBuffer;
        if(N<=0 || N>=Smallest || !Pos.GetNumVertices() || Pos.GetNumVertices()>uint32(FMath::Min(MaxFaces*3,180000))) continue;
        // GPU-only cooked streams can keep stale pointers after upload. Check CPU permissions first.
        if(!Pos.GetAllowCPUAccess() || !L.IndexBuffer.GetAllowCPUAccess() || !Pos.GetVertexData()) continue;
        Smallest=N;
        Chosen=&L;
        if(N<=Limit) break;
    }
    if(!Chosen) return false;
    const auto& P=Chosen->VertexBuffers.PositionVertexBuffer;
    const auto& V=Chosen->VertexBuffers.StaticMeshVertexBuffer;
    const auto& C=Chosen->VertexBuffers.ColorVertexBuffer;
    const auto Indices=Chosen->IndexBuffer.GetArrayView();
    const int32 Count=int32(P.GetNumVertices());
    const bool bTangent=V.GetNumVertices()==P.GetNumVertices() && V.GetAllowCPUAccess() && V.GetTangentData();
    const bool bUV=bTangent && V.GetNumTexCoords()>0 && V.GetTexCoordData();
    const bool bColor=C.GetNumVertices()==P.GetNumVertices() && C.GetAllowCPUAccess() && C.GetVertexData();
    Out={};
    Out.Mesh=Mesh;
    Out.bReduced=Chosen!=&Data->LODResources[0];
    Out.Positions.Reserve(Count);Out.Normals.Reserve(Count);
    Out.Tangents.Reserve(Count);Out.UV.Reserve(Count);Out.Colors.Reserve(Count);Out.Flip.Reserve(Count);
    for(int32 I=0;I<Count;++I)
    {
        const FVector3f X=P.VertexPosition(I);
        if(X.ContainsNaN()) return false;
        Out.Positions.Add(X);
        Out.Normals.Add(bTangent?FVector3f(V.VertexTangentZ(I)):FVector3f::UpVector);
        Out.Tangents.Add(bTangent?FVector3f(V.VertexTangentX(I)):FVector3f::ForwardVector);
        Out.Flip.Add(bTangent && Out.Normals.Last().Cross(Out.Tangents.Last()).Dot(FVector3f(V.VertexTangentY(I)))<0.f);
        Out.UV.Add(bUV?V.GetVertexUV(I,0):FVector2f::ZeroVector);
        Out.Colors.Add(bColor?C.VertexColor(I):FColor::White);
    }
    Out.Indices.Reserve(Smallest*3);
    Out.Slots.Reserve(Smallest);
    for(const auto& Section:Chosen->Sections)
    {
        const uint32 Start=Section.FirstIndex;
        if(Start+3*Section.NumTriangles>uint32(Indices.Num())) return false;
        for(uint32 J=0;J<Section.NumTriangles;++J)
        {
            for(uint32 K=0;K<3;++K)
            {
                const uint32 Id=Indices[Start+J*3+K];
                if(Id>=uint32(Count)) return false;
                Out.Indices.Add(Id);
            }
            Out.Slots.Add(Section.MaterialIndex);
        }
    }
    return !Out.Indices.IsEmpty() && ReduceSnapshot(Out,Limit);
}

int32 FInput::Slot(UMaterialInterface* Material,bool bTransfer)
{
    bTransfer=bTransfer && bOriginal && IsValid(Material);
    for(int32 I=0;I<Slots.Num();++I)
        if(Slots[I].Material==Material && Slots[I].bTransfer==bTransfer) return I;
    FSlot S;
    S.Material=Material;
    S.bTransfer=bTransfer;
    if(Material)
    {
        FLinearColor C;
        for(const FName Param:{Parameter,FName(TEXT("BaseColor")),FName(TEXT("Color")),FName(TEXT("Tint")),
                                FName(TEXT("Base Color")),FName(TEXT("Albedo")),FName(TEXT("DiffuseColor"))})
        {
            if(!Param.IsNone() && Material->GetVectorParameterValue(FMaterialParameterInfo(Param),C) &&
                FMath::IsFinite(C.R+C.G+C.B))
            {
                S.Color=C.GetClamped(.015f,1.f);
                break;
            }
        }
    }
    return Slots.Add(S);
}
}
