#include "Animation/AnimSequence.h"
#include "Animation/Skeleton.h"
#include "AssetRegistry/AssetRegistryModule.h"
#include "HAL/FileManager.h"
#include "InterchangeGenericAnimationPipeline.h"
#include "InterchangeGenericAssetsPipeline.h"
#include "InterchangeGenericAssetsPipelineSharedSettings.h"
#include "InterchangeManager.h"
#include "Internationalization/Regex.h"
#include "Misc/MessageDialog.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"
#include "ToolMenus.h"

namespace
{
const FString CharacterRoot = TEXT("/Game/Character");

struct FJob
{
    FString File;
    FString Stem;
    FString Body;
    FString Version;
    bool IsRig() const { return Body.EndsWith(TEXT("_Rig")); }
};

struct FRig
{
    int64 Version = -1;
    FSoftObjectPath Skeleton;
    bool Ambiguous = false;
};

void RegisterRig(TMap<FString, FRig>& Rigs, const FString& Character, int64 Version, FSoftObjectPath Path)
{
    FRig& Latest = Rigs.FindOrAdd(Character);
    if (Version > Latest.Version)
    {
        Latest = {Version, Path, false};
    }
    else if (Version == Latest.Version && Path != Latest.Skeleton)
    {
        Latest.Ambiguous = true;
    }
}

void RunImport()
{
    const FString Folder = FPaths::ConvertRelativePathToFull(FPaths::ProjectContentDir() / TEXT("Temporal"));
    TArray<FString> Files;
    IFileManager::Get().FindFiles(Files, *(Folder / TEXT("*.fbx")), true, false);
    Files.Sort();
    TArray<FJob> Jobs;
    TArray<FString> Issues;
    const FRegexPattern Pattern(TEXT("^(.+)_[vV]([0-9]{1,18})$"));
    for (const FString& File : Files)
    {
        const FString Stem = FPaths::GetBaseFilename(File);
        FRegexMatcher Match(Pattern, Stem);
        if (Match.FindNext() && FPackageName::IsValidLongPackageName(CharacterRoot / Stem))
        {
            Jobs.Add({File, Stem, Match.GetCaptureGroup(1), Match.GetCaptureGroup(2)});
        }
        else
        {
            Issues.Add(File + TEXT(" - invalid version or asset name"));
        }
    }

    IAssetRegistry& Registry = FModuleManager::LoadModuleChecked<FAssetRegistryModule>("AssetRegistry").Get();
    Registry.ScanPathsSynchronous({CharacterRoot});
    TArray<FAssetData> Assets;
    Registry.GetAssetsByPath(FName(*CharacterRoot), Assets, true);
    TMap<FString, FRig> Rigs;
    TSet<FString> ExistingRigs;
    for (const FAssetData& Asset : Assets)
    {
        if (Asset.AssetClassPath != USkeleton::StaticClass()->GetClassPathName()) continue;
        FString Relative = Asset.PackagePath.ToString();
        if (!Relative.RemoveFromStart(CharacterRoot + TEXT("/"))) continue;
        TArray<FString> Parts;
        Relative.ParseIntoArray(Parts, TEXT("/"));
        if (Parts.Num() == 2 && Parts[1].StartsWith(TEXT("V")))
        {
            const FString Number = Parts[1].Mid(1);
            if (Number.IsEmpty() || Number.Len() > 18 || !Number.IsNumeric()) continue;
            RegisterRig(Rigs, Parts[0], FCString::Atoi64(*Number), Asset.GetSoftObjectPath());
            ExistingRigs.Add(Relative.ToLower());
        }
        else if (Parts.Num() == 1)
        {
            RegisterRig(Rigs, Parts[0], 0, Asset.GetSoftObjectPath());
        }
    }

    int32 Imported = 0;
    int32 Skipped = 0;
    for (bool RigPass : {true, false})
    {
        for (const FJob& Job : Jobs)
        {
            if (Job.IsRig() != RigPass) continue;
            FString Character;
            USkeleton* Skeleton = nullptr;
            FString Destination;
            FString RigKey;
            if (RigPass)
            {
                Character = Job.Body.LeftChop(4);
                RigKey = Character / (TEXT("V") + FString::Printf(TEXT("%03lld"), FCString::Atoi64(*Job.Version)));
                Destination = CharacterRoot / RigKey;
                if (ExistingRigs.Contains(RigKey.ToLower())) { ++Skipped; continue; }
            }
            else
            {
                for (const auto& Pair : Rigs)
                {
                    if (Pair.Key.Len() > Character.Len() && Job.Body.StartsWith(Pair.Key + TEXT("_")))
                        Character = Pair.Key;
                }
                const FRig* Latest = Rigs.Find(Character);
                if (!Latest || Latest->Ambiguous || !(Skeleton = Cast<USkeleton>(Latest->Skeleton.TryLoad())))
                {
                    Issues.Add(Job.File + TEXT(" - missing or ambiguous character skeleton"));
                    continue;
                }
                Destination = CharacterRoot / Character / TEXT("Animations");
                if (FPackageName::DoesPackageExist(Destination / Job.Stem) ||
                    FindPackage(nullptr, *(Destination / Job.Stem)))
                {
                    ++Skipped;
                    continue;
                }
            }

            UInterchangeGenericAssetsPipeline* Pipeline = NewObject<UInterchangeGenericAssetsPipeline>();
            auto* Shared = Pipeline->CommonSkeletalMeshesAndAnimationsProperties.Get();
            Shared->bTryAutoSelectSkeleton = false;
            Shared->Skeleton = Skeleton;
            Shared->bImportOnlyAnimations = !RigPass;
            Pipeline->AnimationPipeline->bImportAnimations = !RigPass;
            FImportAssetParameters Params;
            Params.bIsAutomated = true;
            Params.bReplaceExisting = false;
            Params.DestinationName = Job.Stem;
            Params.OverridePipelines.Add(FSoftObjectPath(Pipeline));
            UInterchangeManager& Manager = UInterchangeManager::GetInterchangeManager();
            TArray<UObject*> Objects;
            bool Found = false;
            if (Manager.ImportAsset(Destination, Manager.CreateSourceData(Folder / Job.File), Params, Objects))
            {
                for (UObject* Object : Objects)
                {
                    if (RigPass && Cast<USkeleton>(Object))
                    {
                        RegisterRig(Rigs, Character, FCString::Atoi64(*Job.Version), FSoftObjectPath(Object));
                        ExistingRigs.Add(RigKey.ToLower());
                        Found = true;
                    }
                    if (const UAnimSequence* Anim = Cast<UAnimSequence>(Object))
                        Found |= !RigPass && Anim->GetSkeleton() == Skeleton;
                }
            }
            if (Found) ++Imported;
            else Issues.Add(Job.File + TEXT(" - check Interchange messages in Output Log"));
        }
    }
    FString Summary = FString::Printf(TEXT("%d imported, %d already present.\n%s"), Imported, Skipped, *Folder);
    if (Issues.Num()) Summary += TEXT("\n") + FString::Join(Issues, TEXT("\n"));
    FMessageDialog::Open(EAppMsgType::Ok, FText::FromString(Summary));
}
}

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
