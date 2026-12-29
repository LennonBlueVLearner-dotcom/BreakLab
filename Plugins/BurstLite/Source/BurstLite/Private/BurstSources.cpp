#include "BurstObject.h"
#include "Engine/StaticMesh.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Components/ShapeComponent.h"
#include "Components/SkinnedMeshComponent.h"
#include "Components/DynamicMeshComponent.h"
#include "Components/SphereComponent.h"
#include "Components/CapsuleComponent.h"
#include "DynamicMesh/DynamicMesh3.h"
#include "DynamicMesh/DynamicMeshAttributeSet.h"
#include "UDynamicMesh.h"
#include "PhysicsEngine/BodySetup.h"
#include "Chaos/TriangleMeshImplicitObject.h"

namespace BurstObject
{
namespace
{
constexpr int32 MaxParts=32;

struct FTransformPoint
{
    FTransform Local;
    FVector InverseScale;
    bool bMirrored;
    FTransformPoint(const FTransform& Transform,FVector Origin):Local(Transform)
    {
        Local.AddToTranslation(-Origin);
        InverseScale=FTransform::GetSafeScaleReciprocal(Local.GetScale3D());
        bMirrored=Local.GetDeterminant()<0;
    }
    FPoint Make(FVector P,FVector N,FVector U,FVector2D UV,FColor C,bool Flip=false) const
    {
        FPoint Q;
        Q.P=FVector3f(Local.TransformPosition(P));
        Q.N=FVector3f(Local.TransformVectorNoScale(N*InverseScale).GetSafeNormal());
        Q.U=FVector3f(Local.TransformVector(U).GetSafeNormal());
        Q.UV=FVector2f(UV);
        Q.Color=C;
        Q.bFlip=Flip!=bMirrored;
        return Q;
    }
};

void AddFace(FPart& Part,const FPoint& A,const FPoint& B,const FPoint& C,int32 Slot,bool bReverse=false)
{
    if(A.P.ContainsNaN() || B.P.ContainsNaN() || C.P.ContainsNaN() ||
        (B.P-A.P).Cross(C.P-A.P).SizeSquared()<1.e-11f) return;
    FFace& T=Part.Faces.AddDefaulted_GetRef();
    T.V[0]=A; T.V[bReverse?2:1]=B; T.V[bReverse?1:2]=C;
    T.Slot=Slot;
}

void Flat(FPart& Part,FVector A,FVector B,FVector C,int32 Slot)
{
    FVector N=(B-A).Cross(C-A).GetSafeNormal();
    if(N.IsNearlyZero() || N.ContainsNaN()) return;
    FPoint V[3];
    const FVector P[]={A,B,C};
    for(int32 I=0;I<3;++I)
    {
        V[I].P=FVector3f(P[I]); V[I].N=FVector3f(N);
        V[I].U=FVector3f((B-A).GetSafeNormal());
    }
    AddFace(Part,V[0],V[1],V[2],Slot);
}

int32 ClosestInstance(const UInstancedStaticMeshComponent* ISM,FVector Hit)
{
    const int32 Count=ISM->GetInstanceCount();
    if(Count<1) return INDEX_NONE;
    int32 Best=INDEX_NONE;
    double MinD=MAX_dbl;
    // Very large instance sets should pass the engine hit item explicitly.
    if(Count>4096) return INDEX_NONE;
    for(int32 I=0;I<Count;++I)
    {
        FTransform T;
        if(!ISM->GetInstanceTransform(I,T,true) || T.GetScale3D().GetAbsMax()<.001) continue;
        const double D=FVector::DistSquared(T.GetLocation(),Hit);
        if(D<MinD){MinD=D;Best=I;}
    }
    return Best;
}

bool FromStatic(const FChoice& Choice,FInput& Input,FPart& Part,const FBurstStaticSnapshot& Base)
{
    const int32 N=Base.Positions.Num();
    if(N<3 || Base.Indices.Num()<3 || Base.Tangents.Num()!=N || Base.Normals.Num()!=N ||
        Base.UV.Num()!=N || Base.Colors.Num()!=N || Base.Slots.Num()*3!=Base.Indices.Num()) return false;
    TArray<FPoint> Converted;
    Converted.Reserve(N);
    const FTransformPoint T(Choice.Pose,Input.Origin);
    USplineMeshComponent* Spline=Cast<USplineMeshComponent>(Choice.Primitive);
    const int32 Axis=Spline?int32(Spline->GetForwardAxis()):0;
    for(int32 I=0;I<N;++I)
    {
        FVector P(Base.Positions[I]),Normal(Base.Normals[I]),Tangent(Base.Tangents[I]);
        if(Spline)
        {
            const FTransform Slice=Spline->CalcSliceTransform(P[Axis]);
            P[Axis]=0; P=Slice.TransformPosition(P);
            Normal=Slice.TransformVectorNoScale(Normal);
            Tangent=Slice.TransformVectorNoScale(Tangent);
        }
        Converted.Add(T.Make(P,Normal,Tangent,FVector2D(Base.UV[I]),Base.Colors[I],Base.Flip.IsValidIndex(I) && Base.Flip[I]));
    }
    Part.Faces.Reserve(Base.Slots.Num());
    TMap<int32,int32> Slots;
    for(int32 I=0;I<Base.Slots.Num();++I)
    {
        const int32 Id=Base.Slots[I];
        int32* Slot=Slots.Find(Id);
        if(!Slot) Slot=&Slots.Add(Id,Input.Slot(Choice.Primitive->GetMaterial(Id),true));
        const uint32 A=Base.Indices[3*I],B=Base.Indices[3*I+1],C=Base.Indices[3*I+2];
        if(A>=uint32(N) || B>=uint32(N) || C>=uint32(N)) continue;
        AddFace(Part,Converted[A],Converted[B],Converted[C],*Slot,T.bMirrored);
    }
    return !Part.Faces.IsEmpty();
}

bool FromCollision(const FChoice& Choice,FInput& Input,FPart& Part,int32 Limit)
{
    UBodySetup* Body=Choice.Primitive->GetBodySetup();
    if(!Body) return false;
    FTransform T=Choice.Pose;
    T.AddToTranslation(-Input.Origin);
    for(const auto& Mesh:Body->TriMeshGeometries)
    {
        if(!Mesh) continue;
        const auto& Data=Mesh->Elements();
        const int32 N=Data.GetNumTriangles();
        if(N<1 || Part.Faces.Num()+N>Limit) continue;
        const auto& Particles=Mesh->Particles();
        const auto Emit=[&](const auto& Tris)
        {
            TMap<int32,int32> Slots;
            for(int32 I=0;I<N;++I)
            {
                const auto Indices=Tris[I];
                const int32 M=Mesh->GetMaterialIndex(I);
                const int32 MaterialIndex=M>=0 && M<Choice.Primitive->GetNumMaterials()?M:0;
                int32* Slot=Slots.Find(MaterialIndex);
                if(!Slot) Slot=&Slots.Add(MaterialIndex,Input.Slot(Choice.Primitive->GetMaterial(MaterialIndex),false));
                const auto P=[&](int32 Index){return T.TransformPosition(FVector(Particles.GetX(Index)));};
                Flat(Part,P(Indices[0]),P(Indices[1]),P(Indices[2]),*Slot);
            }
        };
        if(Data.RequiresLargeIndices()) Emit(Data.GetLargeIndexBuffer());
        else Emit(Data.GetSmallIndexBuffer());
    }
    if(!Part.Faces.IsEmpty()) return true;
    const int32 Slot=Input.Slot(Choice.Primitive->GetMaterial(0),false);
    const auto& Shapes=Body->AggGeom;
    for(const auto& Hull:Shapes.ConvexElems)
    {
        if(Part.Faces.Num()+Hull.IndexData.Num()/3>Limit) break;
        const auto X=Hull.GetTransform()*T;
        for(int32 I=2;I<Hull.IndexData.Num();I+=3)
        {
            auto P=[&](int32 Offset){return X.TransformPosition(Hull.VertexData[Hull.IndexData[I+Offset]]);};
            Flat(Part,P(-2),P(-1),P(0),Slot);
        }
    }
    for(const auto& Shape:Shapes.BoxElems)
    {
        if(Part.Faces.Num()+12>Limit) break;
        AppendBox(Part,FVector(Shape.X,Shape.Y,Shape.Z),Shape.GetTransform()*Choice.Pose,Slot,Input.Origin);
    }
    for(const auto& Shape:Shapes.SphereElems)
    {
        if(Part.Faces.Num()+80>Limit) break;
        AppendRound(Part,FVector(Shape.Radius),0,Shape.GetTransform()*Choice.Pose,Slot,Input.Origin);
    }
    for(const auto& Shape:Shapes.SphylElems)
    {
        if(Part.Faces.Num()+80>Limit) break;
        AppendRound(Part,FVector(Shape.Radius),Shape.Length*.5,Shape.GetTransform()*Choice.Pose,Slot,Input.Origin);
    }
    return !Part.Faces.IsEmpty();
}

bool FromProc(const FChoice& Choice,FInput& Input,FPart& Part,int32 Limit,bool& Reduced)
{
    auto* Proc=Cast<UProceduralMeshComponent>(Choice.Primitive);
    if(!Proc) return false;
    int32 Num=0,VertexCount=0;
    for(int32 I=0;I<Proc->GetNumSections();++I)
        if(auto* Sec=Proc->GetProcMeshSection(I);Sec && Sec->bSectionVisible)
        {
            Num+=Sec->ProcIndexBuffer.Num()/3;
            VertexCount+=Sec->ProcVertexBuffer.Num();
            if(Num>FMath::Max(6000,Limit*4) || VertexCount>FMath::Max(18000,Limit*12)) return false;
        }
    if(Num>Limit)
    {
        FBurstStaticSnapshot S;
        S.Indices.Reserve(Num*3); S.Slots.Reserve(Num);
        S.Positions.Reserve(VertexCount); S.Normals.Reserve(VertexCount);
        S.Tangents.Reserve(VertexCount); S.UV.Reserve(VertexCount); S.Colors.Reserve(VertexCount);
        for(int32 I=0;I<Proc->GetNumSections();++I)
        {
            auto* Sec=Proc->GetProcMeshSection(I);
            if(!Sec || !Sec->bSectionVisible) continue;
            const int32 Offset=S.Positions.Num();
            for(const auto& V:Sec->ProcVertexBuffer)
            {
                if(V.Position.ContainsNaN()) return false;
                S.Positions.Add(FVector3f(V.Position)); S.Normals.Add(FVector3f(V.Normal));
                S.Tangents.Add(FVector3f(V.Tangent.TangentX)); S.UV.Add(FVector2f(V.UV0));S.Colors.Add(V.Color);
                S.Flip.Add(V.Tangent.bFlipTangentY);
            }
            for(const uint32 J:Sec->ProcIndexBuffer)
            {
                if(J>=uint32(Sec->ProcVertexBuffer.Num())) return false;
                S.Indices.Add(Offset+J);
            }
            if(S.Indices.Num()%3!=0) return false;
            for(int32 J=0;J<Sec->ProcIndexBuffer.Num()/3;++J) S.Slots.Add(I);
        }
        if(!ReduceSnapshot(S,Limit) || !FromStatic(Choice,Input,Part,S)) return false;
        Reduced=true;
        return true;
    }
    Part.Faces.Reserve(Num);
    const FTransformPoint X(Choice.Pose,Input.Origin);
    for(int32 I=0;I<Proc->GetNumSections();++I)
    {
        auto* Section=Proc->GetProcMeshSection(I);
        if(!Section || !Section->bSectionVisible) continue;
        const auto& Indices=Section->ProcIndexBuffer;
        const auto& Verts=Section->ProcVertexBuffer;
        if(Part.Faces.Num()+Indices.Num()/3>Limit) {Part.Faces.Reset();return false;}
        const int32 Slot=Input.Slot(Proc->GetMaterial(I),true);
        auto Convert=[&](int32 Id)
        {
            const auto& V=Verts[Id];
            return X.Make(V.Position,V.Normal,V.Tangent.TangentX,V.UV0,V.Color,V.Tangent.bFlipTangentY);
        };
        for(int32 J=2;J<Indices.Num();J+=3)
        {
            const int32 A=Indices[J-2],B=Indices[J-1],C=Indices[J];
            if(Verts.IsValidIndex(A) && Verts.IsValidIndex(B) && Verts.IsValidIndex(C))
                AddFace(Part,Convert(A),Convert(B),Convert(C),Slot,X.bMirrored);
        }
    }
    return !Part.Faces.IsEmpty();
}

bool FromDynamic(const FChoice& Choice,FInput& Input,FPart& Part,int32 Limit)
{
    auto* C=Cast<UDynamicMeshComponent>(Choice.Primitive);
    if(!C || !C->GetDynamicMesh()) return false;
    const FTransformPoint T(Choice.Pose,Input.Origin);
    C->GetDynamicMesh()->ProcessMesh([&](const UE::Geometry::FDynamicMesh3& Mesh)
    {
        if(Mesh.TriangleCount()>Limit) return;
        const auto* A=Mesh.Attributes();
        const auto* UV=A?A->PrimaryUV():nullptr;
        const auto* Norm=A?A->PrimaryNormals():nullptr;
        const auto* Mat=A?A->GetMaterialID():nullptr;
        TMap<int32,int32> Slots;
        for(int32 Id:Mesh.TriangleIndicesItr())
        {
            const auto Indices=Mesh.GetTriangle(Id);
            const FVector Normal=Mesh.GetTriNormal(Id);
            const FVector Tan=(Mesh.GetVertex(Indices.B)-Mesh.GetVertex(Indices.A)).GetSafeNormal();
            const int32 M=Mat?Mat->GetValue(Id):0;
            int32* Slot=Slots.Find(M);
            if(!Slot) Slot=&Slots.Add(M,Input.Slot(C->GetMaterial(M),true));
            FPoint V[3];
            for(int32 J=0;J<3;++J)
            {
                const FVector2D Tex=UV && UV->IsSetTriangle(Id)?FVector2D(UV->GetElement(UV->GetTriangle(Id)[J])):FVector2D::ZeroVector;
                const FVector N=Norm && Norm->IsSetTriangle(Id)?FVector(Norm->GetElement(Norm->GetTriangle(Id)[J])):Normal;
                V[J]=T.Make(Mesh.GetVertex(Indices[J]),N,Tan,Tex,FColor::White);
            }
            AddFace(Part,V[0],V[1],V[2],*Slot,T.bMirrored);
        }
    });
    return !Part.Faces.IsEmpty();
}
}

void AppendBox(FPart& Part,FVector Size,FTransform Pose,int32 Slot,FVector Origin)
{
    Pose.AddToTranslation(-Origin);
    const FVector H=Size.GetAbs().ComponentMax(FVector(.15))*.5;
    FVector V[8];
    for(int32 I=0;I<8;++I)
        V[I]=Pose.TransformPosition(FVector(I&1?H.X:-H.X,I&2?H.Y:-H.Y,I&4?H.Z:-H.Z));
    for(const auto& F:TArray<FIntVector4>{{0,2,3,1},{4,5,7,6},{0,1,5,4},{2,6,7,3},{0,4,6,2},{1,3,7,5}})
    {
        Flat(Part,V[F.X],V[F.Y],V[F.Z],Slot);
        Flat(Part,V[F.X],V[F.Z],V[F.W],Slot);
    }
}

void AppendRound(FPart& Part,FVector Extent,double HalfLength,FTransform Pose,int32 Slot,FVector Origin,int32 Sides)
{
    Pose.AddToTranslation(-Origin);
    const auto Point=[&](int32 I,int32 J)
    {
        const double U=UE_TWO_PI*I/Sides,V=(J/5.-.5)*UE_PI;
        return Pose.TransformPosition(Extent*FVector(FMath::Cos(V)*FMath::Cos(U),FMath::Cos(V)*FMath::Sin(U),FMath::Sin(V))
            +FVector(0,0,J<3?-HalfLength:HalfLength));
    };
    for(int32 I=0;I<Sides;++I)
    for(int32 J=0;J<5;++J)
    {
        const FVector A=Point(I,J),B=Point(I+1,J),C=Point(I+1,J+1),D=Point(I,J+1);
        if(J>0) Flat(Part,A,B,C,Slot);
        if(J<4) Flat(Part,A,C,D,Slot);
    }
}

void SelectParts(const UBurstLiteComponent& Config,UPrimitiveComponent* Only,const FVector& Hit,int32 Item,TArray<FChoice>& Out)
{
    AActor* Owner=Config.GetOwner();
    if(!Owner) return;
    TInlineComponentArray<UPrimitiveComponent*> Parts;
    Owner->GetComponents(Parts,Config.bIncludeChildActors);
    auto GatherType=[&](bool bOther)
    {
        for(UPrimitiveComponent* P:Parts)
        {
            if(!IsValid(P) || !P->IsRegistered() || (Only && P!=Only) ||
                (!Config.IgnoreTag.IsNone() && P->ComponentHasTag(Config.IgnoreTag)) ||
                (!Config.SourceTag.IsNone() && !P->ComponentHasTag(Config.SourceTag))) continue;
            const bool bExplicit=Only || !Config.SourceTag.IsNone();
            if(!bExplicit && (!P->IsVisible() || P->bHiddenInGame || P->IsA<UShapeComponent>())) continue;
            if(P->IsA<UMeshComponent>()==bOther) continue;
            if(bOther && !bExplicit && (P->IsEditorOnly() || P->Bounds.SphereRadius<=.01 || P->Bounds.SphereRadius>50000.)) continue;
            FChoice Q;
            Q.Primitive=P;
            Q.Pose=P->GetComponentTransform();
            Q.World=P->Bounds.GetBox();
            if(auto* ISM=Cast<UInstancedStaticMeshComponent>(P))
            {
                Q.Item=Item==INDEX_NONE?ClosestInstance(ISM,Hit):Item;
                if(Q.Item<0 || Q.Item>=ISM->GetInstanceCount() || !ISM->GetStaticMesh() ||
                    !ISM->GetInstanceTransform(Q.Item,Q.Pose,true)) continue;
                Q.World=ISM->GetStaticMesh()->GetBoundingBox().TransformBy(Q.Pose);
            }
            if(Q.Pose.ContainsNaN() || Q.World.GetCenter().ContainsNaN() || Q.Pose.GetScale3D().GetAbsMin()<1.e-6) continue;
            Out.Add(Q);
        }
    };
    GatherType(false);
    if(Out.IsEmpty()) GatherType(true);
}

void Gather(const UBurstLiteComponent& Config,const TArray<FChoice>& Targets,FInput& Input,FBurstObjectReport& Report)
{
    TRACE_CPUPROFILER_EVENT_SCOPE(BurstLite_CollectMesh);
    int32 Remaining=Input.SourceLimit;
    FBox WorldBox(ForceInit);
    for(const auto& Q:Targets) WorldBox+=Q.World;
    const auto Record=[&](EBurstSource Kind,int32 Count,bool bProxy)
    {
        Report.Source=Report.Source==EBurstSource::None?Kind:Report.Source==Kind?Kind:EBurstSource::Mixed;
        if(bProxy) {Report.bUsedProxy=true;++Report.ProxyMeshes;} else ++Report.ReadMeshes;
        Report.SourceTriangles+=Count;
        Remaining-=Count;
    };
    const auto BoxFallback=[&](FVector Size,FTransform Transform,UMaterialInterface* Material)
    {
        auto& Part=Input.Parts.AddDefaulted_GetRef();
        AppendBox(Part,Size,Transform,Input.Slot(Material,false),Input.Origin);
        Record(EBurstSource::Bounds,Part.Faces.Num(),true);
    };
    if(Targets.IsEmpty() || Targets.Num()>MaxParts)
    {
        const FVector Size=WorldBox.IsValid?WorldBox.GetSize():Config.FallbackSize.GetAbs().ComponentMax(FVector(1));
        BoxFallback(Size,FTransform(Input.Origin),nullptr);
        return;
    }
    for(int32 I=0;I<Targets.Num();++I)
    {
        const FChoice& Q=Targets[I];
        auto* P=Q.Primitive;
        const int32 Limit=FMath::Max(12,Remaining-12*(Targets.Num()-I-1));
        FPart Part;
        EBurstSource Kind=EBurstSource::None;
        bool bProxy=false;
        if(auto* Static=Cast<UStaticMeshComponent>(P))
        {
            const UStaticMesh* Mesh=Static->GetStaticMesh();
            const FBurstStaticSnapshot* Stored=Config.GetSnapshots().FindByPredicate([Mesh](const auto& E){return E.Mesh==Mesh;});
            FBurstStaticSnapshot Live;
            bool bSaved=Stored && Stored->Slots.Num()<=Limit;
            if(Stored && !bSaved)
            {
                // A large baked LOD remains useful on low tiers even when the cooked GPU streams are closed.
                Live=*Stored;
                bSaved=ReduceSnapshot(Live,Limit);
                Stored=bSaved?&Live:nullptr;
            }
            if(!Stored)
                Stored=ReadStatic(Static->GetStaticMesh(),Live,Limit)?&Live:nullptr;
            if(Stored && FromStatic(Q,Input,Part,*Stored))
            {
                Kind=bSaved?EBurstSource::BakedMesh:EBurstSource::RenderMesh;
                Report.bSimplified|=Stored->bReduced;
            }
            else if(FromCollision(Q,Input,Part,Limit)) {Kind=EBurstSource::CollisionMesh;bProxy=true;}
        }
        else if(FromProc(Q,Input,Part,Limit,Report.bSimplified)) Kind=EBurstSource::ProceduralMesh;
        else if(FromDynamic(Q,Input,Part,Limit)) Kind=EBurstSource::DynamicMesh;
        else if(P->IsA<USkinnedMeshComponent>())
        {
            const int32 Previous=Input.SourceLimit;
            Input.SourceLimit=Limit;
            if(ReadSkinned(Q,Input,Part)) Kind=EBurstSource::SkinnedPose;
            else if(ShapeBones(Q,Input,Part)) {Kind=EBurstSource::BoneShapes;bProxy=true;}
            Input.SourceLimit=Previous;
        }
        if(!Part.Faces.IsEmpty())
        {
            Record(Kind,Part.Faces.Num(),bProxy);
            Input.Parts.Add(MoveTemp(Part));
            continue;
        }
        FBox Bounds=P->CalcBounds(FTransform::Identity).GetBox();
        if(const auto* ISM=Cast<UInstancedStaticMeshComponent>(P)) Bounds=ISM->GetStaticMesh()->GetBoundingBox();
        if(!Bounds.IsValid || Bounds.GetSize().GetMax()<.01 || Bounds.GetCenter().ContainsNaN())
        {
            BoxFallback(Q.World.GetSize().ComponentMax(FVector(1)),FTransform(Q.World.GetCenter()),nullptr);
            continue;
        }
        FTransform Pose=Q.Pose;
        Pose.SetLocation(Pose.TransformPosition(Bounds.GetCenter()));
        BoxFallback(Bounds.GetSize(),Pose,P->GetMaterial(0));
    }
    if(Input.Parts.IsEmpty())
        BoxFallback(Config.FallbackSize,FTransform(Input.Origin),nullptr);
}
}
