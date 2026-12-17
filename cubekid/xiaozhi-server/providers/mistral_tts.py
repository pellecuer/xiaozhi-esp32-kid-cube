"""Mistral Voxtral TTS provider for xiaozhi-esp32-server (CubeKid).

Mounted into the container as core/providers/tts/mistral.py and selected with
`type: mistral`. Mistral's POST /v1/audio/speech takes `voice_id` and answers
JSON with base64 `audio_data`, so the upstream OpenAI TTS provider cannot be
reused as is.
"""

import base64

import requests

from config.logger import setup_logging
from core.providers.tts.base import TTSProviderBase
from core.utils.util import check_model_key

TAG = __name__
logger = setup_logging()


class TTSProvider(TTSProviderBase):
    def __init__(self, config, delete_audio_file):
        super().__init__(config, delete_audio_file)
        self.api_key = config.get("api_key")
        self.api_url = config.get("api_url", "https://api.mistral.ai/v1/audio/speech")
        self.model = config.get("model", "voxtral-mini-tts-latest")
        self.voice_id = config.get("voice_id")
        self.audio_file_type = config.get("format", "wav")
        self.output_file = config.get("output_dir", "tmp/")
        model_key_msg = check_model_key("TTS", self.api_key)
        if model_key_msg:
            logger.bind(tag=TAG).error(model_key_msg)

    @staticmethod
    def clean(text):
        """Mistral sometimes reads a final full stop aloud ("point") when a request is one short
        sentence. The pause at the end of the audio already marks it, so it is dropped."""
        text = text.strip()
        while text.endswith(".") and not text.endswith(".."):
            text = text[:-1].rstrip()
        return text

    async def text_to_speak(self, text, output_file):
        text = self.clean(text)
        headers = {
            "Authorization": f"Bearer {self.api_key}",
            "Content-Type": "application/json",
        }
        data = {
            "model": self.model,
            "input": text,
            "response_format": self.audio_file_type,
        }
        if self.voice_id:
            data["voice_id"] = self.voice_id
        response = requests.post(
            self.api_url, json=data, headers=headers, timeout=self.tts_timeout
        )
        if response.status_code != 200:
            raise Exception(
                f"Mistral TTS request failed: {response.status_code} - {response.text}"
            )
        audio = base64.b64decode(response.json()["audio_data"])
        if output_file:
            with open(output_file, "wb") as audio_file:
                audio_file.write(audio)
            return None
        return audio
