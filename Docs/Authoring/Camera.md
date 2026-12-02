# Camera

`AGKitCameraDirector` выбирает активный источник камеры локального игрока, управляет стеком запросов и переходами ViewTarget. Camera Rig задаёт композицию кадра, а Director решает, когда этот ракурс становится активным. Для первого знакомства откройте поставляемые PlayerController и rig Blueprints.

## Последовательность базовой настройки

1. Укажите `AGKitCameraDirector` или `BP_GKitCameraDirector` в параметре **Player Camera Manager Class** PlayerController.
2. Выберите стартовый rig Blueprint: `BP_GKitCameraRig_TPS`, `BP_GKitCameraRig_FPS`, `BP_GKitCameraRig_Isometric` или `BP_GKitCameraRig_OrbitLoading`.
3. В настройках Director задайте **Fallback Gameplay Rig Class** для Pawn без подходящего источника камеры. Отдельно задайте **Default Cinematic Rig Class**, если фабрики камер, shots или временные ракурсы должны создавать rig.
4. В Camera Operator рига укажите ссылки на компоненты: Camera обязательна, Anchor, Aim Target, Spring Arm и Constraints Composer добавляются по необходимости.
5. Настройте Anchor и источник ориентации, затем подберите damping, длину Spring Arm и композицию под нужный стиль камеры.

Стандартный переход Director между ViewTarget длится `0.25` секунды и использует кубическую кривую. Он не меняет damping трекинга самого рига. Запасной игровой rig и стандартный кинематографический rig — разные настройки; одна не заменяет другую.

## Shots и Cinematic

Добавьте `UGKitCameraShotComponent` к Actor, чтобы авторить повторно используемый запрос камеры. Либо используйте Blueprint-функции Director для создания камеры, временного вида и перехода к нему; освободите выданный handle, когда запрос больше не нужен. Привязывайте запрос к владельцу, чтобы завершение взаимодействия или сцены освободило только принадлежащий ей вид.

Для управления через Sequencer добавьте `UGKitCinematicCueComponent` и назначьте Sequence, bindings, политику ввода и возможность пропуска. Cue управляет одной активной кинематографической сессией. Если пропуск должен менять состояние игры, настройте для него явный gameplay commit.

## Примеры

- Director: `Content/Blueprints/Camera/BP_GKitCameraDirector`.
- Риги: `BP_GKitCameraRig_TPS`, `BP_GKitCameraRig_FPS`, `BP_GKitCameraRig_Isometric` и `BP_GKitCameraRig_OrbitLoading` в `Content/Blueprints/Camera`.
- PlayerController: `Content/Blueprints/Player/BP_GKitPlayerController`.
- Runtime API: `AGKitCameraDirector`, `UGKitCameraOperatorComponent`, `UGKitCameraShotComponent` и `UGKitCinematicCueComponent`.
