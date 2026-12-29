#pragma once
#include "CoreMinimal.h"
class UProceduralMeshComponent;

namespace LabArt
{
    void BuildRoom(UProceduralMeshComponent* Mesh);
    void BuildFrame(UProceduralMeshComponent* Mesh);
    void BuildStand(UProceduralMeshComponent* Mesh);
    void BuildHammer(UProceduralMeshComponent* Mesh);
    void BuildRound(UProceduralMeshComponent* Mesh);
    void BuildShade(UProceduralMeshComponent* Mesh,bool bVase);
}
