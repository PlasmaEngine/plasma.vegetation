using PlasmaBuild.Core.Configuration;
using PlasmaBuild.Core.Rules;

public class EditorPluginVegetationTarget : TargetRules
{
    public EditorPluginVegetationTarget(BuildContext context) : base(context)
    {
        Type = TargetType.SharedLibrary;
        OutputName = "plEditorPluginVegetation";
        OutputDirectory = PlasmaPackageSdk.PackageBinaryDirectory(context);
        UsePCHFiles = true;
        UseUnityBuild = true;
        UseAdaptiveUnityBuild = true;
        UseIncrementalLinking = true;

        // Editor plugins load only into the editor, so an Android build of the package is its runtime plugins alone.
        SupportedPlatforms.Remove(TargetPlatform.Android);
        Enabled = context.Platform != TargetPlatform.Android;
        DisabledReason = "Editor plugins are built for the editor's platform only; build the runtime targets for Android.";

        TargetDependencies.Add("VegetationPlugin");
        TargetDependencies.Add("EnginePluginVegetation");
        ExtraModules.Add("EditorPluginVegetationModule");
    }
}
