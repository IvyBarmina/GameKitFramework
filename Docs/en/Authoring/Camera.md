# Camera

`AGKitCameraDirector` selects the active camera source for one local player and owns the view-request stack and ViewTarget transitions. A camera rig describes how a view is composed; the Director decides when that view becomes active. The supplied PlayerController and rig Blueprints are good starting points to inspect.

## Default setup sequence

1. Set the PlayerController's **Player Camera Manager Class** to `AGKitCameraDirector` or `BP_GKitCameraDirector`.
2. Choose a starter rig Blueprint: `BP_GKitCameraRig_TPS`, `BP_GKitCameraRig_FPS`, `BP_GKitCameraRig_Isometric`, or `BP_GKitCameraRig_OrbitLoading`.
3. In the Director defaults, set **Fallback Gameplay Rig Class** for Pawns without a usable camera source. Set **Default Cinematic Rig Class** separately if camera factories, shots, or temporary views need to spawn a rig.
4. In the rig's Camera Operator, set component references. Camera is required; Anchor, Aim Target, Spring Arm, and Constraints Composer are optional and depend on the shot.
5. Set the Anchor and orientation source, then tune damping, Spring Arm length, and composition for the desired camera style.

The Director's default ViewTarget blend is `0.25` seconds with a cubic curve. This transition is independent of the rig's tracking damping. The gameplay fallback rig and cinematic rig are separate settings; one does not replace the other.

## Shots and cinematics

Add `UGKitCameraShotComponent` to an Actor to author a reusable shot request. Alternatively, use the Director's Blueprint functions to create a camera, request a temporary view, blend to it, and release the returned handle. Use owner-scoped handles so ending an interaction or cinematic releases only the view that it requested.

For Sequencer-driven views, add `UGKitCinematicCueComponent` and configure its sequence, bindings, input policy, and optional skip behavior. A cue controls one active cinematic session. If skipping should change gameplay state, author an explicit gameplay commit for that case.

## Examples

- Director: `Content/Blueprints/Camera/BP_GKitCameraDirector`.
- Rigs: `BP_GKitCameraRig_TPS`, `BP_GKitCameraRig_FPS`, `BP_GKitCameraRig_Isometric`, and `BP_GKitCameraRig_OrbitLoading` in `Content/Blueprints/Camera`.
- Player setup: `Content/Blueprints/Player/BP_GKitPlayerController`.
- Runtime API: `AGKitCameraDirector`, `UGKitCameraOperatorComponent`, `UGKitCameraShotComponent`, and `UGKitCinematicCueComponent`.
