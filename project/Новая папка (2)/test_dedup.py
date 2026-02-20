import json, os, sys

# Подменяем env чтобы main не упал при импорте
os.environ.setdefault("BOT_TOKEN", "fake:token")

# Чистим тестовый файл
ARCHIVES_FILE = "archives.json"
if os.path.exists(ARCHIVES_FILE):
    os.remove(ARCHIVES_FILE)

# Импортируем функцию
sys.path.insert(0, ".")
from importlib import import_module
mod = import_module("main (2)")

# Тест 1: первый архив — добавляется
id1, dup1 = mod.add_archive("file_AAA", "uniq_AAA", "test.rar", 100, -123)
assert not dup1, "Должен быть НЕ дубликат"

# Тест 2: тот же message_id — дубликат
id2, dup2 = mod.add_archive("file_BBB", "uniq_BBB", "other.rar", 100, -123)
assert dup2, "Должен быть дубликат по message_id"

# Тест 3: то же имя файла, но другой file_unique_id — НЕ дубликат
id3, dup3 = mod.add_archive("file_CCC", "uniq_CCC", "test.rar", 200, -123)
assert not dup3, "Одинаковое имя файла НЕ является дубликатом (разный file_unique_id)"

# Тест 4: тот же file_unique_id — дубликат (тот же бинарный файл загружен повторно)
id4, dup4 = mod.add_archive("file_XXX", "uniq_AAA", "renamed.rar", 300, -123)
assert dup4, "Должен быть дубликат по file_unique_id"

# Тест 5: полностью новый файл — добавляется
id5, dup5 = mod.add_archive("file_DDD", "uniq_DDD", "new.rar", 400, -123)
assert not dup5, "Должен быть НЕ дубликат"
assert id5 == 3, f"ID должен быть 3, получили {id5}"

# Проверяем что в очереди ровно 3 архива
with open(ARCHIVES_FILE) as f:
    data = json.load(f)
assert len(data["archives"]) == 3, f"Должно быть 3 архива, есть {len(data['archives'])}"

print("Все 5 тестов пройдены!")
os.remove(ARCHIVES_FILE)
