# Prefab и редактор
Актуальная архитектура и проверка: [COMPONENTS_ACCEPTANCE.md](../COMPONENTS_ACCEPTANCE.md).
Каждый объект с непустым behaviour.script получает реальный экземпляр
LuaBehaviour : ScriptBehaviour. Поля JSON вводятся в него до init.
Редактор меняет поля этих экземпляров и сохраняет их в prefab.
Game Mode и анимация каждого кристалла — отдельные поведения.
