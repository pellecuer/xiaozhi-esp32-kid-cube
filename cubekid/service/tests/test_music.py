import io
import random
import wave

import pytest

from cubekid_service import music


def test_notes_are_parsed():
    assert music.parse("C5 A4:2 G5:0.5") == [(72, 1.0), (69, 2.0), (79, 0.5)]
    with pytest.raises(ValueError):
        music.parse("H5")


@pytest.mark.parametrize("tune_id", list(music.TUNES))
def test_each_lullaby_is_a_short_quiet_wav(tune_id):
    with wave.open(io.BytesIO(music.builtin_wav(tune_id))) as wav:
        seconds = wav.getnframes() / wav.getframerate()
        assert wav.getnchannels() == 1 and wav.getframerate() == music.SAMPLE_RATE
    assert 30 < seconds < 75  # long enough to calm down, short enough to end in silence


def test_two_evenings_in_a_row_play_different_tunes():
    rng = random.Random(0)
    played = [music.pick([], rng) for _ in range(10)]
    assert all(a != b for a, b in zip(played, played[1:]))
    assert set(played) <= set(music.TUNES)
