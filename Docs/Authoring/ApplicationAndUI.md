# Application и UI

`UGKitApplicationSubsystem` управляет фазами приложения и переходами между картами в пределах GameInstance. Для выбора карт и классов представления он использует активный `UGKitApplicationConfig`, а UI Flow работает отдельно для каждого локального игрока. Храните карты, UI Root и маршруты в ассетах проекта, чтобы заменить стартовое оформление плагина.

## Последовательность базовой настройки

1. В Application Config назначьте **Frontend Map**, **Loading Map** и **Default Game Map**.
2. Назначьте **Frontend UI Root Class**, **Game UI Root Class**, **Transition Overlay Class** и **Loading Presentation Class**.
3. Назначьте проектный **Screen Registry** и, если он используется, **Default Input Profile**.
4. В каждом UI Root Blueprint соберите нужные виджеты и передайте Window и Modal стеки в `RegisterFlowStacks`. Зарегистрируйте HUD, overlays, хост уведомлений, interaction view и cinematic shutters, если они нужны этому Root.
5. Назначьте проектный конфиг параметру **Default Application Config** в **Project Settings → Game → GameKit Framework**.

Фазы жизненного цикла: `Boot`, `Frontend`, `Loading`, `Gameplay` и `Paused`. Используйте `StartNewGame`, `TravelToMap`, `ReturnToFrontend`, `PauseGame` и `ResumeGame` из `UGKitApplicationSubsystem`, чтобы не собирать параллельную логику переходов в меню.

## Маршруты Screen Registry

Каждый `FGKitScreenRoute` связывает Gameplay Tag с классом `UGKitWindowWidget`, стеком `Window` или `Modal`, политикой экземпляров и политикой ввода/взаимодействия с миром. В комплектном реестре есть маршруты `UI.Window.Frontend` и `UI.Window.Pause`. Чтобы UI Flow мог открыть виджет, маршрут должен присутствовать и в Gameplay Tags, и в Screen Registry.

Для нового маршрута оставьте стандартную политику: ввод `UIOnly`, взаимодействие с миром заблокировано, **Allow Multiple Instances** выключен. Разрешайте несколько экземпляров только для окон, которые действительно должны накапливаться в стеке. `GameAndUI` или разблокированное взаимодействие с миром выбирайте, когда экран намеренно сохраняет игровой ввод.

Добавьте новые теги в `Content/Data/Configuration/ScreenRegistryTags.ini` плагина или в собственный источник Gameplay Tags проекта, затем добавьте соответствующие записи в Screen Registry. После изменения `.ini` перезапустите Editor, чтобы `GameplayTagsManager` загрузил новый источник.

## Сборка UI Root

`UGKitUIRootWidget` — Blueprint-композиция интерфейса Frontend или Gameplay для локального игрока. В Root можно зарегистрировать стеки CommonUI Window и Modal, панели HUD и overlays, хост уведомлений, interaction view и виджет cinematic shutters. Добавляйте только нужные слои; для `RegisterFlowStacks` используйте `UCommonActivatableWidgetStack`.

## Примеры

- UI Root: `Content/UI/Widgets/WBP_GKitApplicationRoot` и `WBP_GKitGameRoot`.
- Экраны и представление: `WBP_GKitFrontend`, `WBP_GKitPauseMenu`, `WBP_GKitNotificationView` и `WBP_GKitInteractionView`.
- Реестр и теги: `Content/Data/UI/DA_GKitScreenRegistry_Default` и `Content/Data/Configuration/ScreenRegistryTags.ini`.
- Runtime API: `UGKitApplicationSubsystem`, `UGKitUIRootHostComponent`, `UGKitUIRootWidget`, `UGKitUIFlowSubsystem` и `UGKitScreenRegistry`.
