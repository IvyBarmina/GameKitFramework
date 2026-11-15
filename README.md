# GameKitFramework

GameKitFramework is a reusable Unreal Engine plugin with framework-level Runtime systems and opt-in Editor authoring tools.

## Supported Unreal Engine version

- Unreal Engine 5.8

## Modules

- `GameKitFramework` (`Runtime`) — application configuration and lifecycle, UI flow, input profile/router, presentation widgets, and shared framework types.
- `GameKitFrameworkEditor` (`Editor`) — GKit Dev Tools, project/map initialization helpers, rendering baseline operations, and selected-actor lighting tools.

The plugin content mount point remains `/GameKitFramework/`.

## Plugin dependencies

The descriptor enables the Unreal plugins `CommonUI`, `EnhancedInput`, and `NiagaraUIRenderer`. Runtime module dependencies are Unreal engine modules, including CommonUI and Enhanced Input. The Editor module uses standard Unreal Editor/Slate modules. `ModelContextProtocol` is optional, Editor-only integration; GKit Runtime does not depend on it.

## Use GKit Dev Tools

Enable `GameKitFramework` in the project, open the Unreal Editor, then use **Tools → GKit Dev Tools**. The panel exposes configured application/UI assets and explicit project authoring actions, including map initialization, rendering baseline application, and selected-actor lighting setup. These project changes are initiated by the developer; loading the plugin does not apply them automatically.

The current map-template initializer uses Corporate Graveyard donor levels at `/Game/CorporateGraveyard/Maps/` as its source. This is an Editor authoring dependency of that initializer, not a Runtime module dependency.

## Screen Registry tags

`Content/Data/Configuration/ScreenRegistryTags.ini`, beside `DA_GKitAppConfig`, contains the default `UI.Window.Frontend` and `UI.Window.Pause` routes. The Runtime module registers this directory with `GameplayTagsManager` at startup, and its `.ini` files are included in packaged builds. Add custom route tags to this file and matching entries to your Screen Registry, then restart the Editor to reload the tag source. The two built-in routes also remain registered as native gameplay tags.

## Connect as a Git submodule

For this workstation's local repository:

```powershell
git submodule add file:///D:/Games/EpicGames/UE/Modules/GameKitFramework Plugins/GameKitFramework
```

After cloning the parent project, initialize its submodules with:

```powershell
git submodule update --init --recursive
```

The `file://` source above is local to this machine. To share the plugin with other machines, configure a separately managed repository source before distributing the parent project.
