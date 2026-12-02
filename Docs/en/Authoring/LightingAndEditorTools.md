# Lighting and Editor tools

GKit's Editor tools run explicit authoring actions. Opening the panel or enabling the plugin does not change a level, Project Settings, or existing lighting actors. Open **Tools → GKit Dev Tools** and review the active map and selected actors before applying changes.

## Apply the default lighting preset

1. Open **Tools → GKit Dev Tools → General** and inspect the default preset with **Open Default Lighting Preset**.
2. Select the level's existing Directional Light, Sky Light, Sky Atmosphere, Exponential Height Fog, or Post Process Volume.
3. Click **Check** to compare the resolved actor with `DA_GKitLighting_Default` and review the differences.
4. Click **Setup** to apply only properties that differ from the preset. The tool preserves the actor's location and supports Undo; inspect the result before saving the level.
5. If a required standard lighting actor is missing, click **Create** for that actor type. It creates a tagged actor with preset values and does not modify existing actors.

The preset is an editable `UGKitLightingPreset` Data Asset. Duplicate it into project content before tuning project values; the supplied asset is `Content/Environment/Lighting/DA_GKitLighting_Default`.

## Rendering baseline

**Apply Rendering Baseline** writes the plugin's rendering profile values to the project rendering configuration and Scalability groups. Review the expected settings before applying it; this is a project-wide change, not a per-level lighting operation. Restart the Editor afterward and allow shaders to recompile.

## Finding examples and tools

The General tab can open the active Application Config, configured maps, Project Settings, input assets, and default lighting preset. The UI tab opens the active Screen Registry, its routes, and the Frontend/Game UI Root Blueprints. These shortcuts show which assets the current project actually uses instead of assuming that plugin defaults are active.

Example maps are in `Content/Templates/Maps`, the lighting preset is in `Content/Environment/Lighting`, and widgets are in `Content/UI`. The map-template and initial project-configuration actions still depend on source maps from the host project; adapt those references before using them in another project.
