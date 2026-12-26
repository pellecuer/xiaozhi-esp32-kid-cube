"""Finds the Telegram chat id for the "Appeler papa" cards.

1. Write any message to your bot in Telegram (or add the bot to the family group and write there).
   For the family messages, the bot must read the whole group: in @BotFather, /setprivacy, choose
   the bot, then "Disable"; then take the bot out of the group and add it again.
2. Stop the service first (it reads the bot's messages too):  docker compose stop cubekid-service
   Then run, from cubekid/service:  python3 telegram_chat.py
   It reads CUBEKID_TELEGRAM_TOKEN from cubekid/.env and lists the chats the bot has seen.
3. Copy the lines you need into cubekid/.env: CUBEKID_TELEGRAM_CHAT=... is the family group,
   CUBEKID_TELEGRAM_TO=... your private chat with the bot (what the child sends is then seen by you only),
   CUBEKID_TELEGRAM_TO_MAMAN=... the mother's private chat with the bot (the "maman" cards).

The token is never printed.
"""

import json
import pathlib
import sys
import urllib.request

env = pathlib.Path(__file__).resolve().parent.parent / ".env"
token = ""
if env.exists():
    for line in env.read_text().splitlines():
        if line.startswith("CUBEKID_TELEGRAM_TOKEN="):
            token = line.split("=", 1)[1].strip().strip('"')
if not token:
    sys.exit("CUBEKID_TELEGRAM_TOKEN manque dans cubekid/.env")
try:
    with urllib.request.urlopen(f"https://api.telegram.org/bot{token}/getUpdates", timeout=10) as answer:
        updates = json.load(answer).get("result", [])
except OSError as error:
    sys.exit(f"Telegram ne répond pas ({type(error).__name__}) : vérifie le jeton.")
chats = {}
for update in updates:
    for key in ("message", "my_chat_member", "channel_post"):
        chat = update.get(key, {}).get("chat")
        if chat:
            chats[chat["id"]] = (chat.get("type"), chat.get("title") or chat.get("first_name") or "")
if not chats:
    sys.exit("Aucun message reçu : écris d'abord un message à ton bot, puis relance.")
for chat_id, (kind, name) in chats.items():
    key = "CUBEKID_TELEGRAM_TO" if kind == "private" else "CUBEKID_TELEGRAM_CHAT"
    where = "discussion privée, papa : _TO, maman : _TO_MAMAN" if kind == "private" else "groupe"
    print(f"{key}={chat_id}    ({where} : {name})")
