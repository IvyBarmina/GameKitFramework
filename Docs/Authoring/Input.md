# Input

`UGKitInputProfile` собирает Enhanced Input Mapping Contexts, Input Actions, CommonUI input data и настройки поворота камеры. `UGKitInputRouterComponent` применяет профиль локального игрока и согласует активные контексты с фазой приложения и политикой UI. Для изменения стартовых привязок создайте проектную копию профиля.

## Последовательность базовой настройки

1. Назначьте `UGKitInputProfile` параметру **Default Input Profile** в Application Config. Если поле пустое, задайте резервный профиль в **Project Settings → Game → GameKit Framework**.
2. Укажите используемые Gameplay, UI, Loading, Inspect и Cinematic Mapping Contexts.
3. Назначьте соответствующие Input Actions: Move, Look, Camera Zoom, Primary/Secondary, Cursor Primary/Secondary, Confirm/Back, Inspect Rotate/Zoom и Cinematic Skip.
4. Добавьте `UGKitInputRouterComponent` к локальному PlayerController и проверьте маршрутизацию в Gameplay, UI, режиме Inspect и во время Cinematic.
5. Если CommonUI использует глифы или подсказки для контроллера, дополнительно укажите `CommonInputDataClass` профиля в настройках CommonInput проекта.

Стартовые приоритеты Mapping Context: Gameplay `0`, UI `10`, Loading `20`, Inspect `15`, Cinematic `30`. Это начальные значения, а не обязательное соглашение; измените их, если контексты проекта пересекаются. Router удаляет только те контексты, которыми сам управляет, и не меняет ранее активированные другими системами контексты.

## Чувствительность поворота

Значения класса по умолчанию: `0.12` градуса на необработанный отсчёт мыши и `180` градусов в секунду при полном отклонении стика. Инверсия X/Y для мыши и геймпада выключена. `UGKitInputUserSettings` сохраняет пользовательские переопределения, которые имеют приоритет над настройками профиля.

## Правила авторинга

Создайте Input Actions и привязки клавиш в ассетах Enhanced Input, затем назначьте эти готовые ассеты профилю. GKit маршрутизирует настроенные действия, но не создаёт Input Actions и бинды проекта автоматически. Оставьте игровой Camera Zoom отдельно от Inspect Zoom: у них разные контексты и маршруты ввода.

## Примеры

- Профиль: `Content/Input/Profiles/DA_GKitInputProfile_Default`.
- Контексты: `Content/Input/Contexts/IMC_GKitGameplay`, `IMC_GKitUI`, `IMC_GKitLoading`, `IMC_GKitInspect` и `IMC_GKitCinematic`.
- Действия: в `Content/Input/Actions` есть примеры для Movement, UI, Interaction, Inspect и Cinematic.
- CommonUI: `Content/Input/CommonUI/CUI_GKitGenericInputData` и `DT_GKitGenericInputActions`.
