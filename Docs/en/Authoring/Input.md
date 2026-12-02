# Input

`UGKitInputProfile` groups Enhanced Input Mapping Contexts, Input Actions, CommonUI input data, and camera-look settings. `UGKitInputRouterComponent` applies the profile for a local player and reconciles its contexts with the current application phase and UI policy. Make a project-owned profile when changing the starter bindings.

## Default setup sequence

1. Assign a `UGKitInputProfile` to **Default Input Profile** in the Application Config. If that field is empty, set the fallback in **Project Settings → Game → GameKit Framework**.
2. Assign the Gameplay, UI, Loading, Inspect, and Cinematic Mapping Contexts used by the project.
3. Assign the corresponding Input Actions: Move, Look, Camera Zoom, Primary/Secondary, Cursor Primary/Secondary, Confirm/Back, Inspect Rotate/Zoom, and Cinematic Skip.
4. Add `UGKitInputRouterComponent` to the local PlayerController and check routing in Gameplay, a UI screen, Inspect mode, and a Cinematic.
5. If CommonUI controller glyphs or prompts are used, also assign the profile's `CommonInputDataClass` in the project's CommonInput settings.

Default Mapping Context priorities are Gameplay `0`, UI `10`, Loading `20`, Inspect `15`, and Cinematic `30`. Treat these as starting values and adjust them if project contexts overlap. The router manages only the contexts it adds and leaves contexts activated by other systems untouched.

## Look settings

The class defaults are `0.12` degrees per raw mouse count and `180` degrees per second at full gamepad deflection. Mouse and gamepad X/Y inversion are disabled by default. `UGKitInputUserSettings` stores player overrides, which take precedence over the profile defaults.

## Authoring notes

Create Input Actions and key bindings in Enhanced Input assets, then reference those assets from the profile. GKit routes configured actions; it does not create project Input Actions or bindings. Keep gameplay Camera Zoom separate from Inspect Zoom because they use different contexts and input routes.

## Examples

- Profile: `Content/Input/Profiles/DA_GKitInputProfile_Default`.
- Contexts: `Content/Input/Contexts/IMC_GKitGameplay`, `IMC_GKitUI`, `IMC_GKitLoading`, `IMC_GKitInspect`, and `IMC_GKitCinematic`.
- Actions: `Content/Input/Actions` contains example Movement, UI, Interaction, Inspect, and Cinematic actions.
- CommonUI data: `Content/Input/CommonUI/CUI_GKitGenericInputData` and `DT_GKitGenericInputActions`.
