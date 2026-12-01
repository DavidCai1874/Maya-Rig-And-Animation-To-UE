#include "Modules/ModuleManager.h"
#include "Logging/LogMacros.h"
#include "ToolMenus.h"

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
            FSlateIcon(), FUIAction(FExecuteAction::CreateStatic(&FTemporalImporterModule::OnImportClicked)));
    }

    static void OnImportClicked()
    {
        UE_LOG(LogTemp, Display, TEXT("TemporalImporter: Import from Temporal clicked."));
    }

    void ShutdownModule() override
    {
        UToolMenus::UnRegisterStartupCallback(this);
        UToolMenus::UnregisterOwner(this);
    }
};

IMPLEMENT_MODULE(FTemporalImporterModule, TemporalImporter)

// -----------------------------------------------------------------------------
// Importer headers (disabled)
// -----------------------------------------------------------------------------
// #include "ContentBrowserModule.h"
// #include "IContentBrowserSingleton.h"
// #include "FileHelpers.h"
// #include "Engine/SkeletalMesh.h"
// #include "Framework/Application/SlateApplication.h"
// #include "Widgets/SWindow.h"
// #include "Widgets/Input/SButton.h"
// #include "Widgets/Layout/SScrollBox.h"
// #include "Widgets/Text/STextBlock.h"
// #if PLATFORM_WINDOWS
// #include "Windows/WindowsHWrapper.h"
// #endif
// #include "Animation/AnimSequence.h"
// #include "Animation/Skeleton.h"
// #include "AssetRegistry/AssetRegistryModule.h"
// #include "HAL/FileManager.h"
// #include "InterchangeGenericAnimationPipeline.h"
// #include "InterchangeGenericAssetsPipeline.h"
// #include "InterchangeGenericAssetsPipelineSharedSettings.h"
// #include "InterchangeManager.h"
// #include "Internationalization/Regex.h"
// #include "Misc/MessageDialog.h"
// #include "Misc/PackageName.h"
// #include "Misc/Paths.h"

// -----------------------------------------------------------------------------
// Import data (disabled)
// -----------------------------------------------------------------------------
// namespace
// {
// const FString CharacterRoot = TEXT("/Game/Character");
//
// // Record the staging tree before import. Remove only these entries, children first.
// struct FStagedEntry
// {
//     FString Path;
//     bool Directory;
//     int64 Size;
//     FDateTime Modified;
// };
//
// struct FJob
// {
//     FString File, Stem, Character;
//     bool Rig;
// };

// -----------------------------------------------------------------------------
// Import workflow (disabled)
// -----------------------------------------------------------------------------
// bool CollectEntries(const FString& Folder, TArray<FStagedEntry>& Entries);
// bool CleanStaging(const FString& Folder, const TArray<FStagedEntry>& Entries);
// void ShowResults(const FString& Status, const TArray<FString>& Paths);
//
// void RunImport()
// {
//     const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Temporal"));
//     TArray<FStagedEntry> Entries;
//     if (!CollectEntries(Folder, Entries))
//     {
//         ShowResults(TEXT("Cannot read Content/Temporal or it contains a linked path."), {});
//         return;
//     }
//     auto& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
//     Registry.ScanPathsSynchronous({CharacterRoot});
//     TArray<FAssetData> Assets;
//     Registry.GetAssetsByPath(FName(*CharacterRoot), Assets, true);
//     TMultiMap<FName, FSoftObjectPath> Skeletons;
//     TMultiMap<FName, FString> ExistingRigs;
//     TArray<FString> Characters;
//     for (const FAssetData& Asset : Assets)
//     {
//         FString Name = Asset.PackagePath.ToString();
//         if (!Name.RemoveFromStart(CharacterRoot + TEXT("/")) || Name.Contains(TEXT("/"))) continue;
//         const bool IsSkeleton = Asset.AssetClassPath == USkeleton::StaticClass()->GetClassPathName();
//         if (IsSkeleton || Asset.AssetClassPath == USkeletalMesh::StaticClass()->GetClassPathName())
//         {
//             ExistingRigs.Add(FName(*Name), Asset.GetSoftObjectPath().ToString());
//             Characters.AddUnique(Name);
//             if (IsSkeleton) Skeletons.Add(FName(*Name), Asset.GetSoftObjectPath());
//         }
//     }
//
//     TArray<FJob> Jobs;
//     TArray<FString> Errors;
//     const FRegexPattern Clip(TEXT("^(.+)_[vV][0-9]+$"));
//     for (const auto& Entry : Entries)
//     {
//         if (Entry.Directory || !FPaths::IsSamePath(FPaths::GetPath(Entry.Path), Folder)
//             || !Entry.Path.EndsWith(TEXT(".fbx"))) continue;
//         const FString Stem = FPaths::GetBaseFilename(Entry.Path);
//         const bool Rig = Stem.EndsWith(TEXT("_Rig"));
//         FRegexMatcher Match(Clip, Stem);
//         if (!FPackageName::IsValidLongPackageName(CharacterRoot / Stem) ||
//             (Rig ? Stem.Len() <= 4 : !Match.FindNext() || Match.GetCaptureGroup(1).EndsWith(TEXT("_Rig"))))
//         {
//             Errors.Add(TEXT("Unrecognized filename: ") + Stem);
//             continue;
//         }
//         FString Character;
//         if (Rig)
//         {
//             Character = Stem.LeftChop(4);
//             Characters.AddUnique(Character);
//             TArray<FString> Conflicts;
//             ExistingRigs.MultiFind(FName(*Character), Conflicts);
//             if (Conflicts.Num())
//                 Errors.Add(TEXT("Conflicting existing rig. Manually delete the existing rig before importing again, then retarget existing animations.\n") + FString::Join(Conflicts, TEXT("\n")));
//         }
//         Jobs.Add({Entry.Path, Stem, Character, Rig});
//     }
//     for (auto& Job : Jobs)
//     {
//         if (Job.Rig) continue;
//         const FString Body = Job.Stem.Left(Job.Stem.Find(TEXT("_V"), ESearchCase::IgnoreCase, ESearchDir::FromEnd));
//         for (const FString& Name : Characters)
//         {
//             if (Name.Len() > Job.Character.Len() && Body.Len() > Name.Len() + 1 && Body.StartsWith(Name + TEXT("_")))
//                 Job.Character = Name;
//         }
//         if (Job.Character.IsEmpty() || Skeletons.Num(FName(*Job.Character)) > 1)
//             Errors.Add(TEXT("Cannot resolve one character skeleton for ") + Job.Stem);
//     }
//     if (Errors.Num())
//     {
//         FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(FString::Join(Errors, TEXT("\n"))));
//         return;
//     }
//     if (Jobs.IsEmpty()) { ShowResults(TEXT("No FBX files to import. Temporal retained."), {}); return; }
//
//     TArray<FString> Paths;
//     TArray<UPackage*> Packages;
//     for (bool RigPass : {true, false})
//     {
//         for (const auto& Job : Jobs)
//         {
//             if (Job.Rig != RigPass) continue;
//             FString Destination = CharacterRoot / Job.Character;
//             USkeleton* Skeleton = nullptr;
//             if (!Job.Rig)
//             {
//                 auto* Ref = Skeletons.Find(FName(*Job.Character));
//                 Skeleton = Ref ? Cast<USkeleton>(Ref->TryLoad()) : nullptr;
//                 if (!Skeleton) { ShowResults(TEXT("Missing skeleton for ") + Job.Stem + TEXT(". Temporal retained."), Paths); return; }
//                 Destination /= TEXT("Animations");
//             }
//             auto* Pipeline = NewObject<UInterchangeGenericAssetsPipeline>();
//             auto* Shared = Pipeline->CommonSkeletalMeshesAndAnimationsProperties.Get();
//             Shared->bTryAutoSelectSkeleton = false;
//             Shared->Skeleton = Skeleton;
//             Shared->bImportOnlyAnimations = !Job.Rig;
//             Pipeline->AnimationPipeline->bImportAnimations = !Job.Rig;
//             FImportAssetParameters Params;
//             Params.bIsAutomated = true;
//             Params.bReplaceExisting = !Job.Rig;
//             Params.DestinationName = Job.Stem;
//             Params.OverridePipelines.Add(FSoftObjectPath(Pipeline));
//             auto& Manager = UInterchangeManager::GetInterchangeManager();
//             TArray<UObject*> Objects;
//             bool Matched = false;
//             if (Manager.ImportAsset(Destination, Manager.CreateSourceData(Job.File), Params, Objects))
//             {
//                 for (UObject* Object : Objects)
//                 {
//                     Packages.AddUnique(Object->GetOutermost());
//                     Paths.AddUnique(FPackageName::GetLongPackagePath(Object->GetOutermost()->GetName()));
//                     if (auto* Mesh = Cast<USkeletalMesh>(Object); Job.Rig && Mesh && Mesh->GetSkeleton())
//                     {
//                         Skeletons.AddUnique(FName(*Job.Character), FSoftObjectPath(Mesh->GetSkeleton()));
//                         Packages.AddUnique(Mesh->GetSkeleton()->GetOutermost());
//                         Matched = true;
//                     }
//                     if (auto* Anim = Cast<UAnimSequence>(Object); !Job.Rig && Anim && Anim->GetSkeleton() == Skeleton)
//                         Matched = true;
//                 }
//             }
//             if (!Matched || (Job.Rig && Skeletons.Num(FName(*Job.Character)) != 1))
//             {
//                 ShowResults(TEXT("Import failed: ") + Job.Stem + TEXT(". Temporal retained. Check the Output Log."), Paths);
//                 return;
//             }
//         }
//     }
//     if (!UEditorLoadingAndSavingUtils::SavePackages(Packages, false))
//     {
//         ShowResults(TEXT("Saving failed. Temporal retained."), Paths);
//         return;
//     }
//     const bool Clean = CleanStaging(Folder, Entries);
//     ShowResults(Clean ? TEXT("Import saved. Temporal cleared.") :
//         TEXT("Import saved. Cleanup incomplete. Inspect Content/Temporal."), Paths);
// }

// -----------------------------------------------------------------------------
// Scan and cleanup (disabled)
// -----------------------------------------------------------------------------
// bool IsLinked(const FString& Path)
// {
// #if PLATFORM_WINDOWS
//     const DWORD Flags = GetFileAttributesW(*Path);
//     return Flags == INVALID_FILE_ATTRIBUTES || (Flags & FILE_ATTRIBUTE_REPARSE_POINT) != 0;
// #else
//     return IFileManager::Get().IsSymlink(*Path);
// #endif
// }
//
// bool CollectEntries(const FString& Folder, TArray<FStagedEntry>& Entries)
// {
//     if (IsLinked(Folder)) return false;
//     return IFileManager::Get().IterateDirectoryStat(*Folder, [&Entries](const TCHAR* Name, const FFileStatData& Stat)
//     {
//         const FString Path(Name);
//         if (IsLinked(Path) || (Stat.bIsDirectory && !CollectEntries(Path, Entries))) return false;
//         Entries.Add({Path, Stat.bIsDirectory, Stat.FileSize, Stat.ModificationTime});
//         return true;
//     });
// }
//
// bool CleanStaging(const FString& Folder, const TArray<FStagedEntry>& Entries)
// {
//     TArray<FStagedEntry> Current;
//     if (!CollectEntries(Folder, Current) || Current.Num() != Entries.Num()) return false;
//     TMap<FString, FStagedEntry> ByPath;
//     for (const auto& Item : Current) ByPath.Add(Item.Path, Item);
//     for (const auto& Item : Entries)
//     {
//         const auto* Now = ByPath.Find(Item.Path);
//         if (!Now || Now->Directory != Item.Directory || Now->Size != Item.Size || Now->Modified != Item.Modified)
//             return false;
//     }
//     auto& Files = IFileManager::Get();
//     for (const auto& Item : Entries)
//     {
//         if (Item.Directory ? !Files.DeleteDirectory(*Item.Path, true, false) : !Files.Delete(*Item.Path, true))
//             return false;
//     }
//     return true;
// }

// -----------------------------------------------------------------------------
// Results window (disabled)
// -----------------------------------------------------------------------------
// void ShowResults(const FString& Status, const TArray<FString>& Paths)
// {
//     auto Rows = SNew(SVerticalBox);
//     Rows->AddSlot().AutoHeight().Padding(8)[SNew(STextBlock).Text(FText::FromString(Status)).AutoWrapText(true)];
//     for (const FString& Path : Paths)
//     {
//         Rows->AddSlot().AutoHeight().Padding(8)
//         [
//             SNew(SHorizontalBox)
//             + SHorizontalBox::Slot().VAlign(VAlign_Center)[SNew(STextBlock).Text(FText::FromString(Path))]
//             + SHorizontalBox::Slot().AutoWidth()
//             [
//                 SNew(SButton).Text(FText::FromString(TEXT("Go To"))).OnClicked_Lambda([Path]()
//                 {
//                     auto& Browser = FModuleManager::LoadModuleChecked<FContentBrowserModule>("ContentBrowser");
//                     Browser.Get().SyncBrowserToFolders({Path});
//                     return FReply::Handled();
//                 })
//             ]
//         ];
//     }
//     FSlateApplication::Get().AddWindow(SNew(SWindow)
//         .Title(FText::FromString(TEXT("Temporal Import Results"))).ClientSize(FVector2D(620, 260))
//         [SNew(SScrollBox) + SScrollBox::Slot()[Rows]]);
// }
// }
