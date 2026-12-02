# GameKitFramework

GameKitFramework is a reusable Unreal Engine plugin with runtime systems for application flow, UI, input, cameras, and interaction, plus opt-in Editor tools and starter assets.

## Requirements

- Unreal Engine 5.8
- Unreal plugins: CommonUI, Enhanced Input, and Niagara UI Renderer

The plugin contains a `GameKitFramework` Runtime module and a `GameKitFrameworkEditor` Editor module. Runtime code does not depend on the optional Editor-only Model Context Protocol integration.

## Capabilities

- **Application flow:** project configuration, world-role registration, frontend/gameplay/loading phases, map travel, transitions, and pause handling.
- **UI:** CommonUI root and screen flow, registry-based routes, window/modal widgets, and presentation helpers for notifications and interaction prompts.
- **Input:** Enhanced Input profiles and a local-player router that reconciles mapping contexts with application and UI state, including inspect and cinematic modes.
- **Camera:** a per-player camera director with camera rigs, tracking and composition, request stacks, authored shots, and Sequencer-based cinematic cues.
- **Interaction:** reusable interactor/interactable components and Blueprint-facing interaction data and presentation contracts.
- **Starter content:** example maps, GameModes, PlayerController, input assets, UI widgets, camera rigs, and lighting presets.
- **Editor tools:** GKit Dev Tools for rendering baselines, selected-actor lighting setup, and project/map initialization actions. Map-template creation currently depends on project-provided source maps; adapt its source references for the target project before using that action.

## Integration plan

1. Add this repository to the project's `Plugins` directory, enable `GameKitFramework`, and enable its required Unreal plugin dependencies.
2. Create a project-owned `UGKitApplicationConfig`, assign the frontend, loading, and gameplay maps, UI roots, Screen Registry, and optional input profile. Set it as the project's default in **Project Settings → Game → GameKit Framework**.
3. Register each map's world role through its GameMode. Add `UGKitUIRootHostComponent` and `UGKitInputRouterComponent` to the local PlayerController, then configure the PlayerController's camera manager to use `AGKitCameraDirector` if the project uses GKit camera features.
4. Add route tags and matching entries to the Screen Registry; configure the UI layers, widgets, and Enhanced Input mapping contexts for the project's controls.
5. Start from the supplied assets where useful, replace them with project-owned assets, and verify frontend, loading, gameplay, pause, and camera transitions in the target project.

## Screen Registry tags

The plugin includes `UI.Window.Frontend` and `UI.Window.Pause` as default routes. The Runtime module registers the plugin's `Content/Data/Configuration` directory with `GameplayTagsManager`, and its `.ini` files are included in packaged builds. Add custom route tags there and add matching entries to the Screen Registry, then restart the Editor to reload the tag source. The two default routes are also registered as native gameplay tags.

## World Partition and camera ViewTargets

When GKit Camera Director uses a camera rig Actor as the PlayerController ViewTarget, Unreal's native PlayerController World Partition source may use that Actor's eye viewpoint. This can differ from the possessed Pawn and the rendered camera position. GKit warns when World Partition runtime streaming and the native PlayerController source are both enabled; it does not manage streaming sources.

For pawn-based streaming, disable **Enable Streaming Source** on the PlayerController and add a **World Partition Streaming Source Component** to the controlled Pawn. Keep **Streaming Source Enabled** and **Target State = Activated** on that component. `AttachToPawn` is not needed because the component reads its position from its owning Pawn. Projects can choose other streaming origins or add sources for gameplay, remote-view, or cinematic needs.

## Editor tools

Open **Tools → GKit Dev Tools** in Unreal Editor to access configured application/UI assets and explicit project authoring actions. Map initialization, rendering baseline application, and selected-actor lighting setup run only when requested; enabling the plugin does not apply these project changes automatically.

## Documentation

See the [GameKitFramework authoring guides](Docs/README.md) for project setup, Application/UI, Input, Camera, Interaction, lighting, and examples in the plugin's Content folder. English is the primary language; Russian versions are linked from the documentation index.
