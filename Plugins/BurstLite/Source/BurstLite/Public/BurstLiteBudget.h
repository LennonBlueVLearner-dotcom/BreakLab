#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "BurstLiteBudget.generated.h"

/** Limits are per UWorld. Starts are charged even if a prop is immediately reset. */
USTRUCT(BlueprintType)
struct BURSTLITE_API FBurstLimits
{
    GENERATED_BODY()

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst", meta=(ClampMin=0))
    int32 MaxBursts = 6;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst", meta=(ClampMin=0))
    int32 MaxPieces = 600;

    UPROPERTY(EditAnywhere, BlueprintReadWrite, Category="Burst", meta=(ClampMin=0))
    int32 MaxStartsPerFrame = 4;
};

USTRUCT(BlueprintType)
struct BURSTLITE_API FBurstCounters
{
    GENERATED_BODY()

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 ActiveBursts = 0;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 ActivePieces = 0;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 Reduced = 0;

    UPROPERTY(BlueprintReadOnly, Category="Burst")
    int32 Denied = 0;
};

UCLASS()
class BURSTLITE_API UBurstLiteBudget : public UWorldSubsystem
{
    GENERATED_BODY()

public:
    /** Changes admissions only. Existing effects keep their reservations until release. */
    UFUNCTION(BlueprintCallable, Category="Burst Lite")
    void SetLimits(FBurstLimits InLimits);

    UFUNCTION(BlueprintPure, Category="Burst Lite")
    FBurstLimits GetLimits() const { return Limits; }

    UFUNCTION(BlueprintPure, Category="Burst Lite")
    FBurstCounters GetCounters() const { return Counters; }

private:
    friend class ABurstLiteProp;
    friend class UBurstLiteComponent;
    friend class ABurstLiteDebris;
    int32 ReserveCustom(int32 PreferredTier, FIntVector Costs, int32& OutPieces);
    int32 Reserve(bool bGlass, int32 PreferredTier, int32& OutPieces);
    void Release(int32 Pieces);

    FBurstLimits Limits;
    FBurstCounters Counters;
    uint64 FrameNumber = MAX_uint64;
    int32 StartsThisFrame = 0;
};
