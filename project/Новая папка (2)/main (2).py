from dotenv import load_dotenv
load_dotenv()  # подгружет токен и чат айди.
import json
import os
import logging
from datetime import datetime
from enum import Enum
from typing import Optional, List, Dict, Set
from threading import Lock

from telegram import (
    Update,
    InlineKeyboardButton,
    InlineKeyboardMarkup,
)
from telegram.ext import (
    ApplicationBuilder,
    CommandHandler,
    MessageHandler,
    CallbackQueryHandler,
    ContextTypes,
    filters,
)

# -------------------------------------------------
#                 НАСТРОЙКИ
# -------------------------------------------------

# Получаем токен из переменной окружения
BOT_TOKEN = os.getenv("BOT_TOKEN")
if not BOT_TOKEN:
    raise ValueError("❌ BOT_TOKEN не установлен в переменных окружения!")

STORAGE_CHAT_ID = int(os.getenv("STORAGE_CHAT_ID", "-1003757765958"))

# Файлы
ARCHIVES_FILE = "archives.json"
CHAT_ID_FILE = "chat_ids.txt"
LOG_FILE = "archive_log.txt"

# Константы сообщений
NO_ACCESS_MESSAGE = "❌ У Вас нет доступа к боту выдачи MAX. Попросите IT добавить вас."
NO_ARCHIVES_MESSAGE = "📂 МАХ архивы закончились."
WELCOME_MESSAGE = "👋 Нажмите кнопку, чтобы получить следующий МАХ архив"
ERROR_SENDING_MESSAGE = "❌ Ошибка при отправке архива. Попробуйте еще раз."
ARCHIVE_SENT_MESSAGE = "✅ Архив отправлен!Если вы не видете аккаунт то пробуйте искать в поиске по ссылке web.max.ru"
ARCHIVE_SENT_NO_DELETE = "⚠️ Архив отправлен, но удалить оригинал из склада не удалось."
ASK_MORE_MESSAGE = "Хотите взять ещё архив?"

# -------------------------------------------------
#                ЛОГИРОВАНИЕ
# -------------------------------------------------

logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(name)s - %(levelname)s - %(message)s'
)
logger = logging.getLogger(__name__)


# -------------------------------------------------
#                   ENUM
# -------------------------------------------------

class CallbackActions(str, Enum):
    GET_FIRST = "get_first"
    AGAIN = "again"


# -------------------------------------------------
#     УТИЛИТЫ / ХРАНЕНИЕ / ЛОГИКА ОЧЕРЕДИ
# -------------------------------------------------

# Глобальная блокировка для предотвращения race condition
archive_lock = Lock()


def load_allowed_ids() -> Set[int]:
    """Загружает разрешённые chat_id из файла chat_ids.txt"""
    if not os.path.exists(CHAT_ID_FILE):
        logger.warning(f"Файл {CHAT_ID_FILE} не найден. Создайте его со списком разрешённых ID.")
        return set()

    try:
        with open(CHAT_ID_FILE, "r", encoding="utf-8") as f:
            lines = f.read().splitlines()
            allowed = set()

            for line in lines:
                line = line.strip()
                if line and line.isdigit():
                    allowed.add(int(line))
                elif line and not line.startswith("#"):
                    logger.warning(f"Некорректная строка в {CHAT_ID_FILE}: {line}")

            logger.info(f"Загружено {len(allowed)} разрешённых chat_id")
            return allowed
    except Exception as e:
        logger.error(f"Ошибка при загрузке {CHAT_ID_FILE}: {e}")
        return set()


def is_authorized(chat_id: int) -> bool:
    """Проверяет, авторизован ли пользователь"""
    allowed = load_allowed_ids()
    return chat_id in allowed


def load_archives() -> List[Dict]:
    """Загружает список архивов из JSON файла"""
    if not os.path.exists(ARCHIVES_FILE):
        return []

    try:
        with open(ARCHIVES_FILE, "r", encoding="utf-8") as f:
            data = json.load(f)
            archives = data.get("archives", [])
            logger.info(f"Загружено {len(archives)} архивов из базы")
            return archives
    except json.JSONDecodeError as e:
        logger.error(f"Ошибка парсинга JSON в {ARCHIVES_FILE}: {e}")
        return []
    except Exception as e:
        logger.error(f"Ошибка при загрузке {ARCHIVES_FILE}: {e}")
        return []


def save_archives(archives: List[Dict]) -> bool:
    """Сохраняет список архивов в JSON файл"""
    try:
        with open(ARCHIVES_FILE, "w", encoding="utf-8") as f:
            json.dump({"archives": archives}, f, ensure_ascii=False, indent=2)
        logger.info(f"Сохранено {len(archives)} архивов в базу")
        return True
    except Exception as e:
        logger.error(f"Ошибка при сохранении {ARCHIVES_FILE}: {e}")
        return False


def add_archive(file_id: str, file_unique_id: str, file_name: str, message_id: int, chat_id: int) -> tuple:
    """
    Добавляет новый архив в базу.
    Возвращает кортеж (archive_id, is_duplicate).
    Дубликаты определяются по: chat_id+message_id, file_unique_id.
    """
    with archive_lock:
        archives = load_archives()

        # Защита от дубликатов по трём критериям
        for a in archives:
            if a["chat_id"] == chat_id and a["message_id"] == message_id:
                logger.info(f"Дубликат (message_id) не добавлен: {file_name}")
                return (a["id"], True)
            if a.get("file_unique_id") == file_unique_id:
                logger.info(f"Дубликат (file_unique_id) не добавлен: {file_name}")
                return (a["id"], True)
            if a.get("file_name") == file_name:
                logger.info(f"Дубликат (file_name) не добавлен: {file_name}")
                return (a["id"], True)

        next_id = 1
        if archives:
            next_id = max(a["id"] for a in archives) + 1

        new_archive = {
            "id": next_id,
            "file_id": file_id,
            "file_unique_id": file_unique_id,
            "file_name": file_name,
            "message_id": message_id,
            "chat_id": chat_id,
            "added_at": datetime.now().isoformat()
        }

        archives.append(new_archive)
        save_archives(archives)

        logger.info(f"Добавлен архив #{next_id}: {file_name}")
        return (next_id, False)


def get_first_archive() -> Optional[Dict]:
    """
    Возвращает самый ранний архив (минимальный ID) и сразу удаляет его из базы.
    Атомарная операция для предотвращения дублирования выдачи.
    """
    with archive_lock:
        archives = load_archives()
        if not archives:
            return None

        # Находим архив с минимальным ID
        min_archive = min(archives, key=lambda a: a["id"])

        # Удаляем его из списка
        archives = [a for a in archives if a["id"] != min_archive["id"]]
        save_archives(archives)

        logger.info(f"Выдан архив #{min_archive['id']}: {min_archive['file_name']}")
        return min_archive


def get_archives_count() -> int:
    """Возвращает количество архивов в очереди"""
    archives = load_archives()
    return len(archives)


# -------------------------------------------------
#                ЛОГИРОВАНИЕ ВЫДАЧ
# -------------------------------------------------

def log_download(file_name: str, user) -> bool:
    """
    Логирует выдачу архива в формате:
    НОМЕР | ДАТА | АРХИВ | ПОЛЬЗОВАТЕЛЬ
    """
    try:
        # Определяем номер выдачи
        issue_number = 1
        if os.path.exists(LOG_FILE):
            with open(LOG_FILE, "r", encoding="utf-8") as f:
                issue_number = sum(1 for line in f if line.strip()) + 1

        timestamp = datetime.now().strftime("%Y-%m-%d %H:%M:%S")

        # Формируем имя пользователя
        name_parts = [user.first_name, user.last_name]
        full_name = " ".join(p for p in name_parts if p)

        if full_name:
            display_name = full_name
        elif user.username:
            display_name = f"@{user.username}"
        else:
            display_name = f"id:{user.id}"

        line = f"{issue_number} | {timestamp} | {file_name} | {display_name}\n"

        with open(LOG_FILE, "a", encoding="utf-8") as f:
            f.write(line)

        logger.info(f"Залогирована выдача #{issue_number}: {file_name} → {display_name}")
        return True
    except Exception as e:
        logger.error(f"Ошибка при логировании выдачи: {e}")
        return False


# -------------------------------------------------
#                   ХЕНДЛЕРЫ
# -------------------------------------------------

async def start_handler(update: Update, context: ContextTypes.DEFAULT_TYPE):
    """Обработчик команды /start"""
    user_id = update.effective_chat.id

    if not is_authorized(user_id):
        await update.message.reply_text(NO_ACCESS_MESSAGE)
        logger.warning(f"Неавторизованная попытка доступа: {user_id}")
        return

    keyboard = [[InlineKeyboardButton("📦 Получить архив", callback_data=CallbackActions.GET_FIRST)]]
    await update.message.reply_text(
        WELCOME_MESSAGE,
        reply_markup=InlineKeyboardMarkup(keyboard)
    )
    logger.info(f"Пользователь {user_id} запустил бота")


async def callback_handler(update: Update, context: ContextTypes.DEFAULT_TYPE):
    """Обработчик нажатий на inline кнопки"""
    query = update.callback_query
    user_id = query.from_user.id

    # Важно: отвечаем на callback query, чтобы убрать "загрузку"
    await query.answer()

    if not is_authorized(user_id):
        await query.message.reply_text(NO_ACCESS_MESSAGE)
        logger.warning(f"Неавторизованная попытка получить архив: {user_id}")
        return

    if query.data in (CallbackActions.GET_FIRST, CallbackActions.AGAIN):
        # Цикл для пропуска удалённых архивов
        sent_via_file_id = False
        while True:
            # Получаем следующий архив (атомарная операция)
            archive = get_first_archive()

            if not archive:
                await query.message.reply_text(NO_ARCHIVES_MESSAGE)
                logger.info(f"Пользователь {user_id} запросил архив, но очередь пуста")
                return

            # Способ 1: copy_message (копирует сообщение из склада)
            try:
                await context.bot.copy_message(
                    chat_id=user_id,
                    from_chat_id=archive["chat_id"],
                    message_id=archive["message_id"],
                )
                logger.info(f"Архив {archive['file_name']} скопирован пользователю {user_id}")
                break
            except Exception as e:
                logger.warning(
                    f"copy_message не удался для архива #{archive['id']}: {e}. "
                    f"Пробую отправить через file_id..."
                )

            # Способ 2: send_document по file_id (работает даже если сообщение удалено)
            try:
                await context.bot.send_document(
                    chat_id=user_id,
                    document=archive["file_id"],
                    filename=archive["file_name"],
                )
                logger.info(f"Архив {archive['file_name']} отправлен через file_id пользователю {user_id}")
                sent_via_file_id = True
                break
            except Exception as e:
                logger.warning(
                    f"Не удалось выдать архив #{archive['id']} ни одним способом. "
                    f"Пропускаю. Ошибка: {e}"
                )
                continue

        # Логируем выдачу
        log_download(archive["file_name"], query.from_user)

        # Пытаемся удалить исходное сообщение из склада (если отправляли через file_id — оригинал уже мог быть удалён)
        if not sent_via_file_id:
            try:
                await context.bot.delete_message(
                    chat_id=archive["chat_id"],
                    message_id=archive["message_id"]
                )
                status_text = ARCHIVE_SENT_MESSAGE
                logger.info(f"Удалено исходное сообщение архива {archive['file_name']} из склада")
            except Exception as e:
                logger.warning(f"Не удалось удалить сообщение из склада: {e}")
                status_text = ARCHIVE_SENT_NO_DELETE
        else:
            status_text = ARCHIVE_SENT_MESSAGE

        # Отправляем одно сообщение со статусом и кнопкой
        keyboard = [[InlineKeyboardButton("📦 Взять ещё", callback_data=CallbackActions.AGAIN)]]
        markup = InlineKeyboardMarkup(keyboard)

        await context.bot.send_message(
            chat_id=user_id,
            text=f"{status_text}\n\n{ASK_MORE_MESSAGE}",
            reply_markup=markup
        )


async def storage_message_handler(update: Update, context: ContextTypes.DEFAULT_TYPE):
    """
    Обработчик сообщений в складском чате.
    Автоматически добавляет RAR архивы в очередь (тихий режим).
    """
    message = update.message
    if not message or not message.document:
        return

    if message.chat.id != STORAGE_CHAT_ID:
        return

    doc = message.document
    file_name = doc.file_name or "unknown.rar"

    # Проверяем расширение файла
    if not file_name.lower().endswith(".rar"):
        return

    # Добавляем в базу
    try:
        archive_id, is_duplicate = add_archive(
            file_id=doc.file_id,
            file_unique_id=doc.file_unique_id,
            file_name=file_name,
            message_id=message.message_id,
            chat_id=message.chat.id
        )
        if is_duplicate:
            logger.info(f"Дубликат архива не добавлен и удалён: {file_name}")
            try:
                await message.delete()
            except Exception as del_e:
                logger.warning(f"Не удалось удалить дубликат из чата: {del_e}")
        else:
            logger.info(f"Новый архив добавлен в склад: {file_name} (ID: {archive_id})")
    except Exception as e:
        logger.error(f"Ошибка при добавлении архива {file_name}: {e}")


async def count_handler(update: Update, context: ContextTypes.DEFAULT_TYPE):
    """
    Команда /count — показывает количество архивов в очереди.
    Работает только в складском чате.
    """
    chat_id = update.effective_chat.id

    if chat_id != STORAGE_CHAT_ID:
        return

    total = get_archives_count()

    await update.message.reply_text(
        f"📦 В очереди сейчас: {total} архив(ов)."
    )
    logger.info(f"Запрошен счетчик архивов: {total}")


async def error_handler(update: Update, context: ContextTypes.DEFAULT_TYPE):
    """Глобальный обработчик ошибок"""
    logger.error(f"Произошла ошибка: {context.error}", exc_info=context.error)


# -------------------------------------------------
#                       MAIN
# -------------------------------------------------

def main():
    """Основная функция запуска бота"""
    logger.info("Запуск бота...")

    # Проверяем наличие необходимых файлов
    if not os.path.exists(CHAT_ID_FILE):
        logger.warning(f"Файл {CHAT_ID_FILE} не найден! Создайте его со списком разрешённых ID.")

    # Создаём приложение
    app = ApplicationBuilder().token(BOT_TOKEN).build()

    # Регистрируем обработчики
    app.add_handler(CommandHandler("start", start_handler))
    app.add_handler(CommandHandler("count", count_handler))
    app.add_handler(CallbackQueryHandler(callback_handler))

    # Обработчик документов в складском чате
    app.add_handler(
        MessageHandler(
            filters.Chat(STORAGE_CHAT_ID) & filters.Document.ALL,
            storage_message_handler
        )
    )

    # Глобальный обработчик ошибок
    app.add_error_handler(error_handler)

    logger.info("Бот успешно запущен и готов к работе!")

    # Запускаем polling
    app.run_polling(allowed_updates=Update.ALL_TYPES)


if __name__ == "__main__":
    main()