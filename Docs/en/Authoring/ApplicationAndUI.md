# Application and UI

`UGKitApplicationSubsystem` owns application phases and map travel for a GameInstance. It uses the active `UGKitApplicationConfig` to choose maps and presentation classes, while UI Flow is scoped to each local player. Keep maps, UI Roots, and routes in project-owned assets so the project can replace the starter presentation.

## Default setup sequence

1. In the Application Config, assign the **Frontend Map**, **Loading Map**, and **Default Game Map**.
2. Assign the **Frontend UI Root Class**, **Game UI Root Class**, **Transition Overlay Class**, and **Loading Presentation Class**.
3. Assign the project **Screen Registry** and, if used, **Default Input Profile**.
4. In each UI Root Blueprint, compose the required widgets and register its Window and Modal stacks with `RegisterFlowStacks`. Register the HUD, overlays, notification host, interaction view, or cinematic shutters the Root uses.
5. Set the project config as **Default Application Config** in **Project Settings → Game → GameKit Framework**.

The lifecycle phases are `Boot`, `Frontend`, `Loading`, `Gameplay`, and `Paused`. Use `StartNewGame`, `TravelToMap`, `ReturnToFrontend`, `PauseGame`, and `ResumeGame` from `UGKitApplicationSubsystem` instead of duplicating travel and pause logic in menu Blueprints.

## Screen Registry routes

Each `FGKitScreenRoute` maps a Gameplay Tag to a `UGKitWindowWidget` class, a `Window` or `Modal` stack, an instance policy, and an input/world-interaction policy. The included registry has `UI.Window.Frontend` and `UI.Window.Pause` routes. A route must exist in both Gameplay Tags and the Screen Registry before UI Flow can open its widget.

Start with the default policy: `UIOnly` input, world interaction blocked, and **Allow Multiple Instances** disabled. Enable multiple instances only for windows that should stack. Choose `GameAndUI` or allow world interaction only when the screen is designed to leave gameplay input available.

Add custom tags to the plugin's `Content/Data/Configuration/ScreenRegistryTags.ini` or to a project Gameplay Tags source, then add matching entries to the project registry. Restart the Editor after changing a `.ini` tag source so `GameplayTagsManager` reloads it.

## UI Root composition

`UGKitUIRootWidget` is the Blueprint composition point for a local player's Frontend or Gameplay UI. A Root can register CommonUI Window and Modal stacks, HUD and overlay panels, a notification host, an interaction view, and a cinematic-shutters widget. Add only the layers the project needs, and pass `UCommonActivatableWidgetStack` instances to `RegisterFlowStacks`.

## Examples

- UI Roots: `Content/UI/Widgets/WBP_GKitApplicationRoot` and `WBP_GKitGameRoot`.
- Screens and presentation: `WBP_GKitFrontend`, `WBP_GKitPauseMenu`, `WBP_GKitNotificationView`, and `WBP_GKitInteractionView`.
- Registry and tags: `Content/Data/UI/DA_GKitScreenRegistry_Default` and `Content/Data/Configuration/ScreenRegistryTags.ini`.
- Runtime API: `UGKitApplicationSubsystem`, `UGKitUIRootHostComponent`, `UGKitUIRootWidget`, `UGKitUIFlowSubsystem`, and `UGKitScreenRegistry`.
