# Interaction

GKit interaction separates the Actor that queries for a target from the Actor that responds. Add `UGKitInteractorComponent` to a Pawn or other querying Actor, and add `UGKitInteractableComponent` to each object that can respond. The Interactor finds targets and publishes presentation data; the Interactable defines its name, available actions, and event callbacks.

## Default setup sequence

1. Add `UGKitInteractorComponent` to the player Pawn and leave **Interaction Enabled** on. Assign a `UGKitInteractorProfile` to share trace and proximity settings; otherwise edit the component's inline Context.
2. Choose a trace source. `Player View` uses the local PlayerController viewpoint, including camera blends; `Cursor` suits pointer-driven interaction; `Scene Component` uses an explicitly selected component.
3. For a first pass, keep the default trace distance (`5000`), `Visibility` channel, and refresh interval (`0.08` seconds). Temporarily enable debug drawing to check the ray and collision setup.
4. Add `UGKitInteractableComponent` to an object Blueprint. Set its Display Name and Proximity, then enable Primary or Secondary and enter an action label and optional Gameplay Tag.
5. Bind `OnPrimaryRequested` or `OnSecondaryRequested` in the object Blueprint to its game-specific behavior. Focus events are for presentation and do not enable an action.

The Interactable component defaults to Proximity `180`, Focus enabled, Hint and Remote disabled, and both action slots disabled. A slot must be enabled and available before it can appear or execute. Set Proximity to `0` to disable ordinary interaction with the object.

## Nearby and remote actions

The optional Proximity Direct layer performs a broad-phase search with a default radius of `500`; the object's Proximity and each action's Required Range remain authoritative. Proximity Hint is disabled by default and has a `700`-unit radius when enabled. Cursor-targeted remote actions require `bRemote` and an enabled Remote Primary or Remote Secondary slot.

## Examples

- Interactor profiles: `Content/Data/DA_GKit_Interact_FPS` and `DA_GKit_Interact_All`; inspect their values and choose the one closest to the project's interaction style.
- Interactable Blueprint: `Content/Blueprints/Interaction/BP_GKitInteractableBase`.
- Player examples: `Content/Blueprints/Player/BP_GKitCharacter_fps` and `BP_GKitCharacter`.
- UI examples: `Content/UI/Widgets/WBP_GKitInteractionView` and `WBP_GKitInteractHint`.
