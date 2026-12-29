#pragma once

#include "CoreMinimal.h"
#include "BurstLiteProp.h"
#include "BurstLiteComponent.h"
#include "GameFramework/GameModeBase.h"
#include "GameFramework/HUD.h"
#include "GameFramework/PlayerController.h"
#include "LabMode.generated.h"

class ACameraActor;
class UBurstLiteBudget;
class UProceduralMeshComponent;

UCLASS()
class ALabController : public APlayerController
{
    GENERATED_BODY()
public:
    virtual void PostProcessInput(const float DeltaSeconds, const bool bGamePaused) override;
};

UCLASS()
class ALabHUD : public AHUD
{
    GENERATED_BODY()
public:
    virtual void DrawHUD() override;
};

UCLASS()
class ALabMode : public AGameModeBase
{
    GENERATED_BODY()

public:
    ALabMode();

    UFUNCTION(BlueprintCallable, Category="Break Lab|Authoring")
    static bool BakeDemoModels();
    virtual void StartPlay() override;
    virtual void Tick(float DeltaSeconds) override;
    void Controls(float DT);
    void Draw(UCanvas* Canvas);

private:
    UPROPERTY() TObjectPtr<ALabController> PC;
    UPROPERTY() TObjectPtr<ACameraActor> Camera;
    UPROPERTY() TObjectPtr<AActor> Room;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Frame;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Stand;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Shade;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Hammer;
    UPROPERTY() TObjectPtr<UProceduralMeshComponent> Round;
    UPROPERTY() TObjectPtr<ABurstLiteProp> Target;
    UPROPERTY() TArray<TObjectPtr<ABurstLiteProp>> Rack;
    UPROPERTY() TObjectPtr<UBurstLiteBudget> Budget;
    UPROPERTY() TObjectPtr<AActor> Workpiece;
    UPROPERTY() TObjectPtr<UBurstLiteComponent> ObjectFX;
    UPROPERTY() TObjectPtr<class UStaticMesh> TestCube;
    UPROPERTY() TObjectPtr<class USkeletalMesh> TestBones;

    int32 Model=0,Style=0;
    bool bOriginal=false;
    FBurstObjectReport ObjectReport;
    TArray<FVector> AimTriangles;
    void MakeObject();
    void DeleteObject();
    void SetStyle(int32 NewStyle);
    void CycleObject(int32 Index);
    void SwitchFinish();
    bool AimObject(FVector O,FVector D,FVector& At) const;
    EBurstState SubjectState() const;
    float Duration() const;
    bool SeekSubject(float Seconds,float Rate);

    int32 Mode=0, Series=0, Considered=0, Played=0, Reduced=0;
    int32 Seed=761;
    EBurstDetail Tier=EBurstDetail::Balanced;
    FBurstReport Report;
    float Strength=1.f, Yaw=6.f, Tilt=7.f, Zoom=1.f;
    float Lead=0.f, Speed=1.f, SeekPos=0.f, WarningTime=0.f;
    bool bLaunched=false, bHolding=false, bSlow=false, bShowUI=true, bStats=false, bScrub=false;
    bool bReady=false, bLoop=false, bCameraKick=true, bBurstTogether=false;
    bool bHasLast=false;
    double LastFrameStart=0;
    FVector Hit=FVector::ZeroVector, Incoming=FVector::ForwardVector;
    FVector MousePoint=FVector::ZeroVector;
    bool bHover=false;
    float MouseX=0,MouseY=0, UIMult=1, ViewW=1600, ViewH=900;
    float FrameMS=16.7f, LastBuildMs=0;
    FString Warning;
    double LaunchStamp=0;
    void Select(int32 Which);
    void ResetState();
    void MakeRack(int32 Count);
    void Request(FVector Point, bool bReplay=false);
    void Impact(float InitialAge=0.f);
    bool Aim(float PX,float PY,FVector& At) const;
    FVector Bullseye() const;
    float Age() const;
    void ChangeTime(float T,bool bPause);
    void ApplyRate();
    void UpdatePose();
    void UpdateCamera();
    void TogglePause();
    void ClickUI();
    void Warn(const FString& Msg);
    void StartRack(bool bAllAtOnce);
    void RackStep();

    // Deterministic lab runs, invoked only with explicit command-line flags.
    FString Job, Out, Table, Details;
    int32 FrameNo=0, Errors=0, Checks=0;
    int32 ExpectedShots=0, WaitForShots=0;
    double PrevClock=0;
    bool bFinishing=false;
    void LabTick();
    void Check(bool bOK, const FString& Label);
    void Capture(const FString& File);
    void FinishRun();
    void SetPose(int32 Scene,float T,float View,float Energy=1.f,int32 RandomSeed=761);
    void TakeShots();
    void TakeMovie();
    void Functional();
    void VerifyControls();
    void MotionCheck();
    void Stress();
    void Profile();
    void ProfileCrowd();
    void ProfileImpact();
    void ObjectTest();
    void ObjectFallback();
    void ObjectAsync();
    void ObjectShots();
    void ObjectMovie();
    void ObjectPerf();
    void ObjectInput();
    void SetObjectPose(int32 Index,int32 Kind,float T,float View,bool bMaterials=false,int32 Salt=991);
};
