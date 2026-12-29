#include "BurstObject.h"
#include "Components/SkinnedMeshComponent.h"
#include "Engine/SkinnedAsset.h"
#include "Rendering/SkeletalMeshRenderData.h"
#include "Rendering/SkeletalMeshLODRenderData.h"
#include "Rendering/SkinWeightVertexBuffer.h"
#include "PhysicsEngine/PhysicsAsset.h"
#include "PhysicsEngine/SkeletalBodySetup.h"

namespace BurstObject
{
// Read a low resident LOD using bone matrices. Never force a render-thread flush or
// toggle skinning on the source, and never dereference streams discarded by the cooker.
bool ReadSkinned(const FChoice& Target,FInput& Input,FPart& Part)
{
    auto* C=Cast<USkinnedMeshComponent>(Target.Primitive);
    if(!C || !C->GetSkinnedAsset() || C->GetNumBones()<1) return false;
    const auto* Render=C->GetSkeletalMeshRenderData();
    if(!Render) return false;
    FTransform T=Target.Pose;
    T.AddToTranslation(-Input.Origin);
    for(int32 Level=Render->CurrentFirstLODIdx;Level<Render->LODRenderData.Num();++Level)
    {
        const auto& LOD=Render->LODRenderData[Level];
        const auto& Buffer=LOD.StaticVertexBuffers;
        const auto* IB=LOD.MultiSizeIndexContainer.GetIndexBuffer();
        if(!IB || !IB->GetNeedsCPUAccess() || IB->Num()<3 || IB->Num()/3>Input.SourceLimit ||
           Buffer.PositionVertexBuffer.GetNumVertices()==0 || !Buffer.PositionVertexBuffer.GetAllowCPUAccess() ||
           !Buffer.PositionVertexBuffer.GetVertexData()) continue;
        const auto* Weights=C->GetSkinWeightBuffer(Level);
        if(!Weights || !Weights->GetNeedsCPUAccess() || Weights->GetNumVertices()<Buffer.PositionVertexBuffer.GetNumVertices()) continue;
        TArray<FMatrix44f> Ref;
        C->GetCurrentRefToLocalMatrices(Ref,Level);
        bool bValid=!Ref.IsEmpty();
        for(const auto& S:LOD.RenderSections)
        {
            for(const auto B:S.BoneMap) bValid&=Ref.IsValidIndex(int32(B));
            bValid&=S.BaseIndex+3*S.NumTriangles<=uint32(IB->Num());
            bValid&=S.BaseVertexIndex+S.NumVertices<=Buffer.PositionVertexBuffer.GetNumVertices();
        }
        if(!bValid) continue;
        TArray<FVector3f> Skinned;
        USkinnedMeshComponent::ComputeSkinnedPositions(C,Skinned,Ref,LOD,*Weights);
        if(Skinned.IsEmpty()) continue;
        const auto& VB=Buffer.StaticMeshVertexBuffer;
        const bool bUV=VB.GetNumVertices()>=uint32(Skinned.Num()) && VB.GetAllowCPUAccess() &&
            VB.GetNumTexCoords()>0 && VB.GetTexCoordData();
        const auto& Colors=Buffer.ColorVertexBuffer;
        const bool bColor=Colors.GetNumVertices()>=uint32(Skinned.Num()) && Colors.GetAllowCPUAccess() && Colors.GetVertexData();
        for(const auto& S:LOD.RenderSections)
        {
            if(S.bDisabled) continue;
            const int32 Slot=Input.Slot(C->GetMaterial(S.MaterialIndex),true);
            for(uint32 I=0;I<S.NumTriangles;++I)
            {
                FFace Face;
                Face.Slot=Slot;
                bool bFace=true;
                for(uint32 J=0;J<3;++J)
                {
                    const int32 Id=IB->Get(S.BaseIndex+I*3+J);
                    if(!Skinned.IsValidIndex(Id) || Skinned[Id].ContainsNaN()){bFace=false;break;}
                    FPoint& V=Face.V[J];
                    V.P=FVector3f(T.TransformPosition(FVector(Skinned[Id])));
                    if(bUV) V.UV=VB.GetVertexUV(Id,0);
                    if(bColor) V.Color=Colors.VertexColor(Id);
                }
                if(!bFace) continue;
                if(T.GetDeterminant()<0) Swap(Face.V[1],Face.V[2]);
                FVector3f U=(Face.V[1].P-Face.V[0].P).GetSafeNormal();
                FVector3f N=(Face.V[2].P-Face.V[0].P).Cross(U).GetSafeNormal();
                if(N.IsNearlyZero()) continue;
                for(auto& V:Face.V){V.N=N; V.U=U;}
                Part.Faces.Add(Face);
            }
        }
        if(!Part.Faces.IsEmpty()) return true;
    }
    return false;
}

bool ShapeBones(const FChoice& Target,FInput& Input,FPart& Part)
{
    auto* C=Cast<USkinnedMeshComponent>(Target.Primitive);
    if(!C || !C->GetSkinnedAsset() || C->GetNumBones()<1) return false;
    const auto* Physics=C->GetPhysicsAsset();
    const int32 Slot=Input.Slot(C->GetMaterial(0),false);
    if(Physics)
    {
        for(const USkeletalBodySetup* Body:Physics->SkeletalBodySetups)
        {
            if(!Body) continue;
            const int32 Id=C->GetBoneIndex(Body->BoneName);
            if(Id==INDEX_NONE) continue;
            const FTransform Bone=C->GetBoneTransform(Id);
            if(Bone.ContainsNaN()) continue;
            for(const auto& Box:Body->AggGeom.BoxElems)
                if(Part.Faces.Num()+12<=Input.SourceLimit)
                    AppendBox(Part,FVector(Box.X,Box.Y,Box.Z),Box.GetTransform()*Bone,Slot,Input.Origin);
            for(const auto& Ball:Body->AggGeom.SphereElems)
                if(Part.Faces.Num()+48<=Input.SourceLimit)
                    AppendRound(Part,FVector(Ball.Radius),0,Ball.GetTransform()*Bone,Slot,Input.Origin,6);
            for(const auto& Tube:Body->AggGeom.SphylElems)
                if(Part.Faces.Num()+48<=Input.SourceLimit)
                    AppendRound(Part,FVector(Tube.Radius),Tube.Length*.5,Tube.GetTransform()*Bone,Slot,Input.Origin,6);
            for(const auto& Convex:Body->AggGeom.ConvexElems)
                if(Part.Faces.Num()+12<=Input.SourceLimit && Convex.ElemBox.IsValid)
                    AppendBox(Part,Convex.ElemBox.GetSize(),FTransform(Convex.ElemBox.GetCenter())*
                        Convex.GetTransform()*Bone,Slot,Input.Origin);
        }
    }
    if(!Part.Faces.IsEmpty()) return true;
    // Pose-only fallback if no physics asset was authored.
    const auto& Ref=C->GetSkinnedAsset()->GetRefSkeleton();
    const int32 Max=FMath::Min3(C->GetNumBones(),Ref.GetNum(),256);
    for(int32 I=1;I<Max && Part.Faces.Num()+12<=Input.SourceLimit;++I)
    {
        const int32 Parent=Ref.GetParentIndex(I);
        if(Parent<0) continue;
        const FVector A=C->GetBoneTransform(Parent).GetLocation(),B=C->GetBoneTransform(I).GetLocation();
        const double L=FVector::Dist(A,B);
        if(L<1.0 || !FMath::IsFinite(L)) continue;
        const FTransform Pose(FRotationMatrix::MakeFromZ(B-A).ToQuat(),(A+B)*.5);
        const double R=FMath::Clamp(L*.42,1.5,Input.Spec.Width*.16);
        AppendBox(Part,FVector(R,R,L),Pose,Slot,Input.Origin);
    }
    return !Part.Faces.IsEmpty();
}
}
