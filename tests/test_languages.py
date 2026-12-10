"""The watch's language setting (English, Mandarin, Malay, Tamil) on the voice side.

    python -m pytest tests/test_languages.py -v

No network: the prompt test swaps out text-to-speech.
"""

import importlib
import sys
from pathlib import Path

import numpy as np
import pytest

from basestation.voice import speak
from basestation.voice.keywords import classify_keywords
from basestation.voice.settings import voice_config

ROOT = Path(__file__).resolve().parents[1]


@pytest.mark.parametrize("text,expected", [
    ("saya okey", "ok"), ("tak apa, saya sihat", "ok"), ("ya, boleh", "ok"),
    ("tolong saya", "help"), ("sakit kaki", "help"), ("tak boleh bangun", "help"), ("tidak", "help"),
    ("நான் நலமாக இருக்கிறேன்", "ok"), ("பரவாயில்லை", "ok"), ("சரி", "ok"),
    ("உதவி செய்யுங்கள்", "help"), ("கால் வலிக்கிறது", "help"), ("எழுந்திருக்க முடியவில்லை", "help"), ("இல்லை", "help"),
])
def test_keyword_backup_malay_tamil(text, expected):
    assert classify_keywords(text) == expected


def test_every_line_in_every_language():
    cfg = voice_config()
    for name, line in cfg["lines"].items():
        assert set(line) >= {"en", "zh", "ms", "ta"}, name
    for lang in ("en", "zh", "ms", "ta"):
        assert cfg["stt_initial_prompts"][lang]
        assert speak._voice_for(lang)
    assert speak._voice_for("ta") != speak._voice_for("en")


@pytest.fixture
def server(monkeypatch):
    sys.path.insert(0, str(ROOT / "Melv-Codes" / "ESP32-SpeakerWiFiVer"))
    ws = importlib.import_module("wifi_server")
    ws._pcm_cache.clear()
    said = []

    def fake_prepare(text, lang="en"):
        said.append(lang)
        return True

    monkeypatch.setattr(ws.speak, "prepare", fake_prepare)
    monkeypatch.setattr(ws.speak, "_cache_path", lambda text, voice: ROOT / "pytest.ini")   # exists
    monkeypatch.setattr(ws.sf, "read", lambda path, dtype: (np.zeros(1600, dtype="float32"), 16000))
    yield ws, said
    ws._pcm_cache.clear()


def test_request_lang():
    sys.path.insert(0, str(ROOT / "Melv-Codes" / "ESP32-SpeakerWiFiVer"))
    ws = importlib.import_module("wifi_server")
    assert ws.request_lang({"lang": ["ta"]}) == "ta"
    assert ws.request_lang({"lang": ["MS"]}) == "ms"
    assert ws.request_lang({"lang": ["fr"]}) == ""
    assert ws.request_lang({}) == ""


def test_prompt_only_in_the_watch_language(server):
    ws, said = server
    one = ws.get_prompt_pcm("question", "ms")
    assert said == ["ms"]
    said.clear()
    both = ws.get_prompt_pcm("question", "")
    assert said == ["en", "zh"]                      # no language given: English then Mandarin, as before
    assert len(one) < len(both)
