# GameKitFramework Documentation

English is the primary language for these authoring guides. They describe the current Runtime APIs and plugin assets; older project migration notes are not part of this documentation.

## Authoring guides

- [Set up a project](en/Authoring/ProjectSetup.md) — enable the plugin, configure the Application Config, register map roles, and make the first Editor checks.
- [Application and UI](en/Authoring/ApplicationAndUI.md) — maps, UI Roots, screen routes, layers, and input policies.
- [Input](en/Authoring/Input.md) — input profiles, Mapping Contexts, Input Actions, and default look sensitivity.
- [Camera](en/Authoring/Camera.md) — Camera Director, rig setup, shots, and cinematic cues.
- [Interaction](en/Authoring/Interaction.md) — Interactor profiles, interactable actors, action slots, and prompts.
- [Lighting and Editor tools](en/Authoring/LightingAndEditorTools.md) — lighting presets, explicit authoring actions, and the rendering baseline.

## Examples in the plugin

Starter assets are grouped in `Content/Blueprints`, `Content/Data`, `Content/Input`, `Content/UI`, `Content/Environment/Lighting`, and `Content/Templates/Maps`. Open the relevant Data Assets and Blueprints to inspect their references and component setup before making project-owned copies.

Open **Tools → GKit Dev Tools** to find the active Application Config, Screen Registry, UI Roots, Input Profile, Mapping Contexts, example Blueprints, and default lighting preset. The General and UI tabs provide shortcuts to the assets assigned to the current project.

## Public-project limitation

Runtime features are configured through project-owned assets. The current map-template and project-configuration Editor actions still depend on source maps from the host project; adapt those references before using the actions in another project. You can configure `UGKitApplicationConfig` manually without running either action.

## Русская версия

Русские руководства доступны в [отдельном оглавлении](README.ru.md).
