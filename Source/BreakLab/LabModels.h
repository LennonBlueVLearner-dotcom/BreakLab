#pragma once
#include "CoreMinimal.h"
#include "ProceduralMeshComponent.h"

namespace LabModels
{
    enum class Workpiece : uint8 { Chest, Wheel, Lantern, Stand, Beacon };
    void Make(FProcMeshSection& Out,Workpiece Piece);
}
