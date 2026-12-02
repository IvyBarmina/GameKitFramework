# Настройка проекта

Это руководство подключает к новому Unreal-проекту системы и примеры GameKitFramework. Настройка выполняется через ассеты: одно лишь включение плагина не создаёт карты, не меняет Project Settings и не применяет параметры освещения или рендеринга.

## 1. Подключите плагин

Добавьте GameKitFramework в проект и включите его в Unreal Editor. Убедитесь, что также включены CommonUI, Enhanced Input и Niagara UI Renderer: это зависимости плагина.

## 2. Создайте Application Config проекта

Создайте проектный Data Asset класса `UGKitApplicationConfig` или продублируйте в контент проекта шаблон `DA_GKitAppConfig`. Укажите карты Frontend, Loading и Default Gameplay, затем назначьте UI Root, transition overlay, loading presentation, Screen Registry и необязательный `UGKitInputProfile`.

В **Project Settings → Game → GameKit Framework** назначьте проектный ассет параметру **Default Application Config**. **Default Input Profile** в Project Settings служит резервным профилем, если в активном Application Config профиль не задан. Оставьте плагинный Data Asset как пример и меняйте его проектную копию.

## 3. Настройте PlayerController и GameMode

Добавьте `UGKitUIRootHostComponent` и `UGKitInputRouterComponent` к Blueprint локального PlayerController. Для камеры GKit назначьте **Player Camera Manager Class** классом `AGKitCameraDirector` или плагинным Blueprint `BP_GKitCameraDirector`.

GameMode каждой карты должен зарегистрировать свою роль `EGKitWorldRole` через `UGKitApplicationSubsystem`: `Frontend`, `Gameplay` или `Loading`. В поставляемых GameMode Blueprint показан такой способ настройки; при создании собственных GameMode выберите роль, соответствующую карте.

## 4. Проверьте настройку в Editor

Откройте **Tools → GKit Dev Tools → General**. Кнопки панели помогают открыть активный Application Config, настроенные карты, Input Profile и Mapping Contexts, а также Project Settings; панель не назначает эти параметры автоматически.

Перед первым запуском проверьте, что все ссылки ведут на существующие ассеты, GameMode регистрирует правильную роль, а на PlayerController есть нужные компоненты. Затем проверьте переходы Frontend, Loading, Gameplay, Pause и Return to Frontend в запущенной игре.

## Ограничение действий Editor

Действия **Prepare GKit Map Templates** и **Initialize Project Application Config** используют исходные карты, связанные с проектом-хостом. Это пока не универсальные установщики: перед использованием в другом проекте адаптируйте ссылки на исходные карты. Для ручной настройки Application Config из этого руководства они не нужны.

## Примеры

- Карты: `Content/Templates/Maps/L_GKitFrontend`, `L_GKitLoading` и `L_GKitGameplay`.
- GameMode: `Content/Blueprints/GameMode/BP_GKitFrontendGameMode`, `BP_GKitLoadingGameMode` и `BP_GKitGameMode`.
- Player setup и камера: `Content/Blueprints/Player/BP_GKitPlayerController` и `Content/Blueprints/Camera/BP_GKitCameraDirector`.
- Конфигурация и реестр экранов: `Content/Data/Configuration/DA_GKitAppConfig` и `Content/Data/UI/DA_GKitScreenRegistry_Default`.
