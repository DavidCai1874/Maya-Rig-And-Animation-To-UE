#include "Modules/ModuleManager.h"
#include "ToolMenus.h"
#include "ContentBrowserModule.h"
#include "IContentBrowserSingleton.h"
#include "FileHelpers.h"
#include "Engine/SkeletalMesh.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/SWindow.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Text/STextBlock.h"
#if PLATFORM_WINDOWS
#include "Windows/WindowsHWrapper.h"
#endif
#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "InterchangeGenericAnimationPipeline.h"
#include "InterchangeGenericAssetsPipeline.h"
#include "InterchangeGenericAssetsPipelineSharedSettings.h"
#include "InterchangeManager.h"
#include "Internationalization/Regex.h"
#include "HAL/PlatformProcess.h"
#include "InterchangeTranslatorBase.h"
#include "Nodes/InterchangeBaseNodeContainer.h"
#include "InterchangeMeshNode.h"
#include "InterchangeAnimationTrackSetNode.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"


namespace { void RunImport(); }

class FTemporalImporterModule : public IModuleInterface
{
    void StartupModule() override
    {
        UToolMenus::RegisterStartupCallback(FSimpleMulticastDelegate::FDelegate::CreateRaw(this, &FTemporalImporterModule::RegisterMenu));
    }

    void RegisterMenu()
    {
        FToolMenuOwnerScoped Owner(this);
        UToolMenus::Get()->ExtendMenu("LevelEditor.MainMenu.Tools")->FindOrAddSection("Maya").AddMenuEntry(
            "ImportTemporal", FText::FromString(TEXT("Import from Temporal")), FText::GetEmpty(),
            FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&RunImport)));
    }

    void ShutdownModule() override
    {
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
    }
};

IMPLEMENT_MODULE(FTemporalImporterModule, TemporalImporter)

// -----------------------------------------------------------------------------
// Import data
// -----------------------------------------------------------------------------
namespace
{
const FString CharacterRoot = TEXT("/Game/_Universal_Assets/Characters");

// Record the staging tree before import. Remove only these entries, children first.
struct FStagedEntry
{
    FString Path;
    bool Directory;
    int64 Size;
    FDateTime Modified;
};

struct FIssue
{
    FString Path;
    FString Reason;
};

struct FJob
{
    FString File, Stem, Character;
    bool Rig;
};

// -----------------------------------------------------------------------------
// Import workflow
// -----------------------------------------------------------------------------
bool CollectEntries(const FString& Folder, TArray<FStagedEntry>& Entries);
bool CleanStaging(const FString& Folder, const TArray<FStagedEntry>& Entries);
void ShowResults(const FString& Status, const TArray<FString>& Paths, const TArray<FIssue>& Issues = {});
FString ValidateFbx(const FJob& Job);

void RunImport()
{
    const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Temporal"));
    TArray<FStagedEntry> Entries;
    if (!CollectEntries(Folder, Entries))
    {
        ShowResults(TEXT("Cannot read Content/Temporal or it contains a linked path."), {});
        return;
    }
    auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    Registry.ScanPathsSynchronous({CharacterRoot});
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(FName(*CharacterRoot), Assets, true);
    TMultiMap<FName, FSoftObjectPath> Skeletons;
    TMultiMap<FName, FString> ExistingRigs;
    TArray<FString> Characters;
    for (const FAssetData& Asset : Assets)
    {
        FString Name = Asset.PackagePath.ToString();
        if (!Name.RemoveFromStart(CharacterRoot + TEXT("/")) || Name.Contains(TEXT("/"))) continue;
        const bool IsSkeleton = Asset.AssetClassPath == USkeleton::StaticClass()->GetClassPathName();
        if (IsSkeleton || Asset.AssetClassPath == USkeletalMesh::StaticClass()->GetClassPathName())
        {
            ExistingRigs.Add(FName(*Name), Asset.GetSoftObjectPath().ToString());
            Characters.AddUnique(Name);
            if (IsSkeleton) Skeletons.Add(FName(*Name), Asset.GetSoftObjectPath());
        }
    }

    TArray<FJob> Jobs;
    TArray<FIssue> Errors;
    TSet<FName> IncomingRigs;
    const FRegexPattern Clip(TEXT("^(.+)_[vV][0-9]+$"));
    for (const auto& Entry : Entries)
    {
        if (Entry.Directory) continue;
        if (!FPaths::IsSamePath(FPaths::GetPath(Entry.Path), Folder))
        {
            Errors.Add({Entry.Path, TEXT("Move the file directly into Content/Temporal.")});
            continue;
        }
        if (!Entry.Path.EndsWith(TEXT(".fbx")))
        {
            Errors.Add({Entry.Path, TEXT("Unsupported file type. Only FBX files can be imported.")});
            continue;
        }
        const FString Stem = FPaths::GetBaseFilename(Entry.Path);
        const bool Rig = Stem.EndsWith(TEXT("_Rig"));
        FRegexMatcher Match(Clip, Stem);
        if (!FPackageName::IsValidLongPackageName(CharacterRoot / Stem) ||
            (Rig ? Stem.Len() <= 4 : !Match.FindNext() || Match.GetCaptureGroup(1).EndsWith(TEXT("_Rig"))))
        {
            Errors.Add({Entry.Path, TEXT("Expected Name_Rig.fbx or Name_Sequence_V###.fbx.")});
            continue;
        }
        FString Character;
        if (Rig)
        {
            Character = Stem.LeftChop(4);
            IncomingRigs.Add(FName(*Character));
            Characters.AddUnique(Character);
            TArray<FString> Conflicts;
            ExistingRigs.MultiFind(FName(*Character), Conflicts);
            if (Conflicts.Num())
                Errors.Add({Entry.Path, TEXT("Conflicting existing rig. Manually delete the existing rig before importing again, then retarget existing animations.\n") + FString::Join(Conflicts, TEXT("\n"))});
        }
        Jobs.Add({Entry.Path, Stem, Character, Rig});
    }
    for (auto& Job : Jobs)
    {
        if (Job.Rig) continue;
        const FString Body = Job.Stem.Left(Job.Stem.Find(TEXT("_V"), ESearchCase::IgnoreCase, ESearchDir::FromEnd));
        for (const FString& Name : Characters)
        {
            if (Name.Len() > Job.Character.Len() && Body.Len() > Name.Len() + 1 && Body.StartsWith(Name + TEXT("_")))
                Job.Character = Name;
        }
        if (IncomingRigs.Contains(FName(*Job.Character))) continue;
        const auto* Ref = Skeletons.Find(FName(*Job.Character));
        if (!Ref || Skeletons.Num(FName(*Job.Character)) != 1 || !Cast<USkeleton>(Ref->TryLoad()))
            Errors.Add({Job.File, TEXT("Cannot resolve exactly one Skeleton for this character.")});
    }
    if (Errors.IsEmpty())
    {
        for (const auto& Job : Jobs)
        {
            const FString Problem = ValidateFbx(Job);
            if (!Problem.IsEmpty()) Errors.Add({Job.File, Problem});
        }
    }
    if (Errors.Num())
    {
        ShowResults(TEXT("Preflight failed. Nothing imported. Temporal retained."), {}, Errors);
        return;
    }
    if (Jobs.IsEmpty()) { ShowResults(TEXT("No FBX files to import. Temporal retained."), {}); return; }

    TArray<FString> Paths;
    TArray<UPackage*> Packages;
    for (bool RigPass : {true, false})
    {
        for (const auto& Job : Jobs)
        {
            if (Job.Rig != RigPass) continue;
            FString Destination = CharacterRoot / Job.Character;
            USkeleton* Skeleton = nullptr;
            if (!Job.Rig)
            {
                auto* Ref = Skeletons.Find(FName(*Job.Character));
                Skeleton = Ref ? Cast<USkeleton>(Ref->TryLoad()) : nullptr;
                if (!Skeleton) { ShowResults(TEXT("Import stopped. Temporal retained."), Paths, {{Job.File, TEXT("Missing Skeleton.")}}); return; }
                Destination /= TEXT("Animations");
            }
            auto* Pipeline = NewObject<UInterchangeGenericAssetsPipeline>();
            auto* Shared = Pipeline->CommonSkeletalMeshesAndAnimationsProperties.Get();
            Shared->bTryAutoSelectSkeleton = false;
            Shared->Skeleton = Skeleton;
            Shared->bImportOnlyAnimations = !Job.Rig;
            Pipeline->AnimationPipeline->bImportAnimations = !Job.Rig;
            FImportAssetParameters Params;
            Params.bIsAutomated = true;
            Params.bReplaceExisting = !Job.Rig;
            Params.DestinationName = Job.Stem;
            Params.OverridePipelines.Add(FSoftObjectPath(Pipeline));
            auto& Manager = UInterchangeManager::GetInterchangeManager();
            TArray<UObject*> Objects;
            bool Matched = false;
            if (Manager.ImportAsset(Destination, Manager.CreateSourceData(Job.File), Params, Objects))
            {
                for (UObject* Object : Objects)
                {
                    Packages.AddUnique(Object->GetOutermost());
                    Paths.AddUnique(FPackageName::GetLongPackagePath(Object->GetOutermost()->GetName()));
                    if (auto* Mesh = Cast<USkeletalMesh>(Object); Job.Rig && Mesh && Mesh->GetSkeleton())
                    {
                        Skeletons.AddUnique(FName(*Job.Character), FSoftObjectPath(Mesh->GetSkeleton()));
                        Packages.AddUnique(Mesh->GetSkeleton()->GetOutermost());
                        Matched = true;
                    }
                    if (auto* Anim = Cast<UAnimSequence>(Object); !Job.Rig && Anim && Anim->GetSkeleton() == Skeleton)
                        Matched = true;
                }
            }
            if (!Matched || (Job.Rig && Skeletons.Num(FName(*Job.Character)) != 1))
            {
                ShowResults(TEXT("Import stopped. Temporal retained."), Paths, {{Job.File, TEXT("Import failed. Check the Output Log.")}});
                return;
            }
        }
    }
    if (!UEditorLoadingAndSavingUtils::SavePackages(Packages, false))
    {
        ShowResults(TEXT("Saving failed. Temporal retained."), Paths);
        return;
    }
    const bool Clean = CleanStaging(Folder, Entries);
    ShowResults(Clean ? TEXT("Import saved. Temporal cleared.") :
        TEXT("Import saved. Cleanup incomplete. Inspect Content/Temporal."), Paths);
}

// -----------------------------------------------------------------------------
// FBX preflight
// -----------------------------------------------------------------------------
FString ValidateFbx(const FJob& Job)
{
    UE::Interchange::FScopedSourceData Source(Job.File);
    auto& Manager = UInterchangeManager::GetInterchangeManager();
    TStrongObjectPtr<UInterchangeTranslatorBase> Translator(Manager.GetTranslatorForSourceData(Source.GetSourceData()));
    if (!Translator.IsValid()) return TEXT("No Interchange translator can read this FBX.");

    TStrongObjectPtr<UInterchangeResultsContainer> Results(NewObject<UInterchangeResultsContainer>());
    TStrongObjectPtr<UInterchangeBaseNodeContainer> Nodes(NewObject<UInterchangeBaseNodeContainer>());
    Translator->SetResultsContainer(Results.Get());
    const bool Read = Translator->Translate(*Nodes.Get());
    Translator->ReleaseSource();
    Translator->ImportFinish();
    for (const auto* Message : Results->GetResults())
    {
        if (Message && Message->GetResultType() == EInterchangeResultType::Error)
            return TEXT("FBX read error: ") + Message->GetText().ToString();
    }
    if (!Read) return TEXT("Interchange could not read the FBX.");
    TArray<FString> IDs;
    if (Job.Rig)
    {
        Nodes->GetNodes(UInterchangeMeshNode::StaticClass(), IDs);
        for (const FString& ID : IDs)
        {
            const auto* Mesh = Cast<UInterchangeMeshNode>(Nodes->GetNode(ID));
            if (Mesh && Mesh->IsSkinnedMesh()) return {};
        }
        return TEXT("Rig FBX contains no skinned mesh.");
    }
    Nodes->GetNodes(UInterchangeSkeletalAnimationTrackNode::StaticClass(), IDs);
    return IDs.IsEmpty() ? TEXT("Animation FBX contains no skeletal animation track.") : FString();
}

// -----------------------------------------------------------------------------
// Scan and cleanup
// -----------------------------------------------------------------------------
bool IsLinked(const FString& Path)
{
#if PLATFORM_WINDOWS
    const DWORD Flags = GetFileAttributesW(*Path);
    return Flags == INVALID_FILE_ATTRIBUTES || (Flags & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
#else
    return IFileManager::Get().IsSymlink(*Path);
#endif
}

bool CollectEntries(const FString& Folder, TArray<FStagedEntry>& Entries)
{
    if (IsLinked(Folder)) return false;
    return IFileManager::Get().IterateDirectoryStat(*Folder, [&Entries](const TCHAR* Name, const FFileStatData& Stat)
    {
        const FString Path(Name);
        if (IsLinked(Path) || (Stat.bIsDirectory && !CollectEntries(Path, Entries))) return false;
        Entries.Add({Path, Stat.bIsDirectory, Stat.FileSize, Stat.ModificationTime});
        return true;
    });
}

bool CleanStaging(const FString& Folder, const TArray<FStagedEntry>& Entries)
{
    TArray<FStagedEntry> Current;
    if (!CollectEntries(Folder, Current) || Current.Num() != Entries.Num()) return false;
    TMap<FString, FStagedEntry> ByPath;
    for (const auto& Item : Current) ByPath.Add(Item.Path, Item);
    for (const auto& Item : Entries)
    {
        const auto* Now = ByPath.Find(Item.Path);
        if (!Now || Now->Directory != Item.Directory || Now->Size != Item.Size || Now->Modified != Item.Modified)
            return false;
    }
    auto& Files = IFileManager::Get();
    for (const auto& Item : Entries)
    {
        if (Item.Directory ? !Files.DeleteDirectory(*Item.Path, true, false) : !Files.Delete(*Item.Path, true))
            return false;
    }
    return true;
}

// -----------------------------------------------------------------------------
// Results window
// -----------------------------------------------------------------------------
void ShowResults(const FString& Status, const TArray<FString>& Paths, const TArray<FIssue>& Issues)
{
    auto Rows = SNew(SVerticalBox);
    Rows->AddSlot().AutoHeight().Padding(8)[SNew(STextBlock).Text(FText::FromString(Status)).AutoWrapText(true)];
    for (const FString& Path : Paths)
    {
        Rows->AddSlot().AutoHeight().Padding(8)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Path))]
            + SHorizontalBox::Slot().AutoWidth()
            [
                SNew(SButton).Text(FText::FromString(TEXT("Go To"))).OnClicked_Lambda([Path]()
                {
                    auto& Browser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
                    Browser.Get().SyncBrowserToFolders({Path});
                    return FReply::Handled();
                })
            ]
        ];
    }
    for (const FIssue& Issue : Issues)
    {
        const FString Folder = FPaths::GetPath(Issue.Path);
        Rows->AddSlot().AutoHeight().Padding(8)
        [
            SNew(SHorizontalBox)
            + SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
            [
                SNew(STextBlock).AutoWrapText(true)
                .Text(FText::FromString(Issue.Path + TEXT("\n") + Issue.Reason))
            ]
            + SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
            [
                SNew(SButton).Text(FText::FromString(TEXT("Go To")))
                .ToolTipText(FText::FromString(TEXT("Open containing folder in Explorer")))
                .OnClicked_Lambda([Folder]()
                {
                    FPlatformProcess::ExploreFolder(*Folder);
                    return FReply::Handled();
                })
            ]
        ];
    }
    FSlateApplication::Get().AddWindow(SNew(SWindow)
        .Title(FText::FromString(TEXT("Temporal Import Results"))).ClientSize(FVector2D(620, 260))
        [SNew(SScrollBox) + SScrollBox::Slot()[Rows]]);
}
}
