#include "Modules/ModuleManager.h"
#if WITH_EDITOR
#include "BurstLiteComponent.h"
#include "Editor.h"
#include "Engine/World.h"
#include "ScopedTransaction.h"
#include "Subsystems/EditorActorSubsystem.h"
#include "ToolMenus.h"
#include "Framework/Commands/UIAction.h"
#include "Framework/Notifications/NotificationManager.h"
#include "Widgets/Notifications/SNotificationList.h"

#define LOCTEXT_NAMESPACE "BurstLiteEditor"
namespace
{
UBurstLiteComponent* ApplyToActor(AActor* Target,EBurstPattern Pattern)
{
    if(!IsValid(Target) || Target->IsTemplate() || Target->IsActorBeingDestroyed() ||
       !Target->GetWorld() || Target->GetWorld()->IsGameWorld() || Target->IsA<ABurstLiteProp>()) return nullptr;
    auto* C=Target->FindComponentByClass<UBurstLiteComponent>();
    Target->Modify();
    if(!C)
    {
        C=NewObject<UBurstLiteComponent>(Target,NAME_None,RF_Transactional);
        Target->AddInstanceComponent(C);
        C->OnComponentCreated();
        C->RegisterComponent();
    }
    C->Modify();
    C->Pattern=Pattern;
    if(C->bBakeOnSave) C->BakeSources();
    Target->MarkPackageDirty();
    return C;
}

void ApplyToSelection(EBurstPattern Pattern)
{
    if(!GEditor || GEditor->PlayWorld) return;
    auto* Actors=GEditor->GetEditorSubsystem<UEditorActorSubsystem>();
    if(!Actors) return;
    const auto Selected=Actors->GetSelectedLevelActors();
    if(Selected.IsEmpty()) return;
    int32 Count=0;
    {
        const FScopedTransaction Transaction(LOCTEXT("ApplyUndo","Apply Burst Lite to selected actors"));
        for(AActor* A:Selected)
            if(ApplyToActor(A,Pattern)) ++Count;
    }
    GEditor->NoteSelectionChange();
    FNotificationInfo Info(FText::Format(LOCTEXT("Attached","Burst Lite 已应用到 {0} 个物体，可用 Ctrl+Z 撤销"),FText::AsNumber(Count)));
    Info.ExpireDuration=3.f;
    FSlateNotificationManager::Get().AddNotification(Info);
}
}

class FBurstLiteModule : public IModuleInterface
{
    FDelegateHandle Handle;
    void RegisterMenus()
    {
        FToolMenuOwnerScoped Owner(this);
        auto* Menu=UToolMenus::Get()->ExtendMenu(TEXT("LevelEditor.ActorContextMenu"));
        auto& Section=Menu->FindOrAddSection(TEXT("BurstLiteActions"));
        Section.AddSubMenu(TEXT("BurstLite.Apply"),LOCTEXT("Title","Burst Lite · 应用爆炸破碎"),
            LOCTEXT("Info","添加或更新选中 Actor 的破碎组件。保留原模型、材质和其他参数。"),
            FNewToolMenuDelegate::CreateStatic(&FBurstLiteModule::Effects));
    }
    static void Effects(UToolMenu* Menu)
    {
        auto& Section=Menu->AddSection(TEXT("BurstLiteStyles"),LOCTEXT("Group","选择破碎方式"));
        const auto Add=[&](FName Name,EBurstPattern Pattern,const FText& Title,const FText& Hint)
        {
            Section.AddMenuEntry(Name,Title,Hint,FSlateIcon(),
                FUIAction(FExecuteAction::CreateStatic(&ApplyToSelection,Pattern),
                    FCanExecuteAction::CreateLambda([](){return GEditor && !GEditor->PlayWorld;})));
        };
        Add(TEXT("BurstLite.Blast"),EBurstPattern::Blast,LOCTEXT("Blast","径向爆散  ·  Blast"),
            LOCTEXT("BlastHint","重块向外甩出，细屑和闪光集中在命中点。"));
        Add(TEXT("BurstLite.Shatter"),EBurstPattern::Shatter,LOCTEXT("Shatter","脆性炸裂  ·  Shatter"),
            LOCTEXT("ShatterHint","从落点向外扩散的脆片，适合玻璃和晶体。"));
        Add(TEXT("BurstLite.Pierce"),EBurstPattern::Pierce,LOCTEXT("Pierce","定向贯穿  ·  Pierce"),
            LOCTEXT("PierceHint","沿入射方向高速飞散，入口有反向碎屑。"));
        Add(TEXT("BurstLite.Splinter"),EBurstPattern::Splinter,LOCTEXT("Splinter","顺纹劈裂  ·  Splinter"),
            LOCTEXT("SplinterHint","沿纤维劈出长条，Grain Axis 可调节方向。"));
        Add(TEXT("BurstLite.Lift"),EBurstPattern::Lift,LOCTEXT("Lift","上升消散  ·  Lift"),
            LOCTEXT("LiftHint","从高处开始剥离，旋转升起后渐隐。"));
    }
public:
    virtual void StartupModule() override
    {
        if(!IsRunningCommandlet() && GIsEditor)
            Handle=UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this,&FBurstLiteModule::RegisterMenus));
    }
    virtual void ShutdownModule() override
    {
        if(Handle.IsValid())
        {
            UToolMenus::UnRegisterStartupCallback(Handle);
            UToolMenus::UnregisterOwner(this);
        }
    }
};
IMPLEMENT_MODULE(FBurstLiteModule, BurstLite)

#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "StaticMeshCompiler.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBurstEditorApply,"BurstLite.Object.AttachSelection",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBurstEditorApply::RunTest(const FString& Parameters)
{
    if(!IsRunningCommandlet())
    {
        auto* Menu=UToolMenus::Get()->FindMenu(TEXT("LevelEditor.ActorContextMenu"));
        TestTrue(TEXT("Context menu entry"),Menu && Menu->FindSection(TEXT("BurstLiteActions")) &&
            Menu->FindSection(TEXT("BurstLiteActions"))->FindEntry(TEXT("BurstLite.Apply")));
    }
    UWorld* Preview=UWorld::CreateWorld(EWorldType::EditorPreview,false);
    if(!Preview) return false;
    auto* A=Preview->SpawnActor<AStaticMeshActor>();
    auto* M=LoadObject<UStaticMesh>(nullptr,TEXT("/Engine/BasicShapes/Cube.Cube"));
    if(M && M->IsCompiling()) FStaticMeshCompilingManager::Get().FinishCompilation({&M,1});
    A->GetStaticMeshComponent()->SetStaticMesh(M);
    auto* FX=ApplyToActor(A,EBurstPattern::Blast);
    if(FX)
    {
        TestTrue(TEXT("Persistent component"),A->GetInstanceComponents().Contains(FX) && FX->IsRegistered());
        TestTrue(TEXT("Snapshot for cooked builds"),FX->BakedMeshCount==1 && A->GetStaticMeshComponent()->GetStaticMesh()==M);
        FX->DamageThreshold=23.f;
        TestTrue(TEXT("Reapply and preserve settings"),ApplyToActor(A,EBurstPattern::Pierce)==FX &&
            FX->Pattern==EBurstPattern::Pierce && FX->DamageThreshold==23.f);
        TInlineComponentArray<UBurstLiteComponent*> Found(A);
        TestEqual(TEXT("No duplicate components"),Found.Num(),1);
    }
    else AddError(TEXT("Cannot attach to a stock static mesh actor"));
    Preview->DestroyWorld(false);
    return true;
}
#endif
#undef LOCTEXT_NAMESPACE
#else
IMPLEMENT_MODULE(FDefaultModuleImpl, BurstLite)
#endif
