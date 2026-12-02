# Interaction

В GKit взаимодействие разделено между Actor, который ищет цель, и Actor, который на неё отвечает. Добавьте `UGKitInteractorComponent` к Pawn или другому Actor, выполняющему поиск, а `UGKitInteractableComponent` — к каждому настраиваемому объекту. Interactor находит цели и выдаёт данные для UI; Interactable задаёт имя, доступные действия и события.

## Последовательность базовой настройки

1. Добавьте `UGKitInteractorComponent` к Pawn игрока и оставьте **Interaction Enabled** включённым. Назначьте `UGKitInteractorProfile`, если трассировка и поиск рядом должны переиспользоваться; иначе настройте inline Context компонента.
2. Выберите источник Trace. `Player View` использует viewpoint локального PlayerController и учитывает переходы камеры; `Cursor` подходит для управления указателем; `Scene Component` использует явно выбранный компонент.
3. Для первого прохода оставьте стандартные дистанцию Trace (`5000`), канал `Visibility` и интервал обновления (`0.08` секунды). Временно включите debug drawing, чтобы проверить направление трассы и коллизии.
4. Добавьте `UGKitInteractableComponent` к Blueprint объекта. Задайте Display Name и Proximity, затем включите Primary или Secondary и укажите подпись действия и при необходимости Gameplay Tag.
5. Подключите `OnPrimaryRequested` или `OnSecondaryRequested` к игровой логике объекта. События Focus отвечают за представление и сами по себе не включают действия.

Компонент Interactable по умолчанию использует Proximity `180`, включает Focus, выключает Hint и Remote, а оба слота действий оставляет выключенными. Чтобы слот показывался и выполнялся, включите его и оставьте доступным. Значение Proximity `0` выключает обычное взаимодействие с объектом.

## Поиск рядом и Remote-действия

Необязательный слой Proximity Direct выполняет широкую проверку в радиусе `500`; фактическими ограничениями остаются Proximity объекта и Required Range действия. Proximity Hint выключен по умолчанию, его начальный радиус — `700`. Remote-действия по указателю требуют `bRemote` и включённого слота Remote Primary или Remote Secondary.

## Примеры

- Профили Interactor: `Content/Data/DA_GKit_Interact_FPS` и `DA_GKit_Interact_All`; откройте их и выберите профиль с настройками, ближайшими к типу игры.
- Blueprint цели: `Content/Blueprints/Interaction/BP_GKitInteractableBase`.
- Примеры игрока: `Content/Blueprints/Player/BP_GKitCharacter_fps` и `BP_GKitCharacter`.
- Виджеты: `Content/UI/Widgets/WBP_GKitInteractionView` и `WBP_GKitInteractHint`.
