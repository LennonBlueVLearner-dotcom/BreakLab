#include "BurstLiteBudget.h"
#include "BurstGeometry.h"

void UBurstLiteBudget::SetLimits(FBurstLimits InLimits)
{
    Limits.MaxBursts = FMath::Max(0, InLimits.MaxBursts);
    Limits.MaxPieces = FMath::Max(0, InLimits.MaxPieces);
    Limits.MaxStartsPerFrame = FMath::Max(0, InLimits.MaxStartsPerFrame);
}

int32 UBurstLiteBudget::Reserve(bool bGlass, int32 PreferredTier, int32& OutPieces)
{
    return ReserveCustom(PreferredTier,FIntVector(BurstGeo::PieceCost(bGlass,0),BurstGeo::PieceCost(bGlass,1),BurstGeo::PieceCost(bGlass,2)),OutPieces);
}

int32 UBurstLiteBudget::ReserveCustom(int32 PreferredTier,FIntVector Costs,int32& OutPieces)
{
    check(IsInGameThread());
    if (GFrameCounter != FrameNumber)
    {
        FrameNumber = GFrameCounter;
        StartsThisFrame = 0;
    }
    OutPieces = 0;
    if (Counters.ActiveBursts < Limits.MaxBursts && StartsThisFrame < Limits.MaxStartsPerFrame)
    {
        for (int32 Tier = FMath::Min(2, PreferredTier); Tier >= 0; --Tier)
        {
            const int32 Cost = Costs[Tier];
            if (Cost <= Limits.MaxPieces - Counters.ActivePieces)
            {
                OutPieces = Cost;
                Counters.ActivePieces += Cost;
                ++Counters.ActiveBursts;
                ++StartsThisFrame;
                if (Tier != PreferredTier) ++Counters.Reduced;
                return Tier;
            }
        }
    }
    ++Counters.Denied;
    return INDEX_NONE;
}

void UBurstLiteBudget::Release(int32 Pieces)
{
    check(IsInGameThread());
    check(Counters.ActiveBursts > 0 && Counters.ActivePieces >= Pieces);
    --Counters.ActiveBursts;
    Counters.ActivePieces -= Pieces;
}
