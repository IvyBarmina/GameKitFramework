# Set Up a Project

Use this guide to connect GameKitFramework's systems and starter assets to a new Unreal project. Configuration is asset-driven: enabling the plugin does not create maps, change Project Settings, or apply lighting or rendering values.

## 1. Enable the plugin

Add GameKitFramework to the project and enable it in Unreal Editor. Also enable CommonUI, Enhanced Input, and Niagara UI Renderer, which are plugin dependencies.

## 2. Create the project Application Config

Create a project-owned `UGKitApplicationConfig` Data Asset, or duplicate the supplied `DA_GKitAppConfig` into the project's Content folder. Assign the Frontend, Loading, and Default Gameplay maps, then set the UI roots, transition overlay, loading presentation, Screen Registry, and optional `UGKitInputProfile`.

In **Project Settings → Game → GameKit Framework**, assign the project asset to **Default Application Config**. The project-level **Default Input Profile** is a fallback when the active Application Config has no profile. Keep the plugin Data Asset as an example and make game-specific changes in the project copy.

## 3. Configure the PlayerController and GameModes

Add `UGKitUIRootHostComponent` and `UGKitInputRouterComponent` to the local PlayerController Blueprint. For GKit camera features, set its **Player Camera Manager Class** to `AGKitCameraDirector` or the supplied `BP_GKitCameraDirector` Blueprint.

Each map's GameMode must register its `EGKitWorldRole` through `UGKitApplicationSubsystem`: `Frontend`, `Gameplay`, or `Loading`. The supplied GameMode Blueprints show role-aware defaults; choose the role that matches each map when creating project-owned GameModes.

## 4. Check the setup in Editor

Open **Tools → GKit Dev Tools → General**. The panel provides shortcuts to the active Application Config, configured maps, input assets, and Project Settings; it does not assign these settings automatically.

Before the first run, confirm that all references resolve, the current GameMode registers the correct role, and the PlayerController has the required components. Then check the Frontend, Loading, Gameplay, Pause, and Return to Frontend flows in the running project.

## Editor action limitation

**Prepare GKit Map Templates** and **Initialize Project Application Config** currently use source maps associated with the host project. They are not generic project installers, so adapt their source-map references before using them in another project. The manual Application Config setup above does not depend on either action.

## Examples

- Maps: `Content/Templates/Maps/L_GKitFrontend`, `L_GKitLoading`, and `L_GKitGameplay`.
- GameModes: `Content/Blueprints/GameMode/BP_GKitFrontendGameMode`, `BP_GKitLoadingGameMode`, and `BP_GKitGameMode`.
- Player and camera setup: `Content/Blueprints/Player/BP_GKitPlayerController` and `Content/Blueprints/Camera/BP_GKitCameraDirector`.
- Config and registry: `Content/Data/Configuration/DA_GKitAppConfig` and `Content/Data/UI/DA_GKitScreenRegistry_Default`.
