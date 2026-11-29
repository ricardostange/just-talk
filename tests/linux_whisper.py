from pathlib import Path
import os
import struct
import tempfile
import threading
import unittest
from unittest.mock import patch

import speech
import whisper_local as local

SILENCE = bytes(speech.BLOCK)
VOICE = struct.pack('<h', 1000) * (speech.BLOCK // 2)


class WhisperTests(unittest.TestCase):
    def test_pause_and_manual_flush(self):
        phrases = local.Phrases()
        self.assertEqual(phrases.feed(SILENCE), (False, b''))
        self.assertEqual(phrases.feed(VOICE), (False, b''))
        self.assertEqual(phrases.feed(VOICE), (True, b''))
        for _ in range(local.PAUSE_BLOCKS - 1):
            self.assertEqual(phrases.feed(SILENCE), (False, b''))
        self.assertEqual(phrases.feed(SILENCE), (False, SILENCE + 2 * VOICE + local.END_PADDING * SILENCE))
        for _ in range(local.PAUSE_BLOCKS * 2):
            self.assertEqual(phrases.feed(SILENCE), (False, b''))
        phrases.feed(VOICE)
        phrases.feed(VOICE)
        self.assertEqual(phrases.flush(), SILENCE + 2 * VOICE)
        self.assertEqual(phrases.flush(), b'')

    def test_long_phrase_bounded(self):
        phrases = local.Phrases()
        for _ in range(local.MAX_BLOCKS - 1):
            self.assertEqual(phrases.feed(VOICE)[1], b'')
        self.assertEqual(phrases.feed(VOICE), (True, local.MAX_BLOCKS * VOICE))

    def test_local_recognition_from_a_pipe_and_no_cloud_connection(self):
        root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        cli, model = root / 'cli with spaces', root / local.MODEL_NAME
        cli.write_text('''#!/usr/bin/env python3
import os, sys, wave
assert '-ng' in sys.argv
language = sys.argv[sys.argv.index('-l') + 1]
assert language in ('auto', 'pt')
with open(os.environ['LANG_LOG'], 'a') as log:
    log.write(language + '\\n')
assert sys.argv[sys.argv.index('-m') + 1].endswith('ggml-small-q8_0.bin')
with wave.open(sys.stdin.buffer, 'rb') as src:
    assert (src.getframerate(), src.getsampwidth(), src.getnchannels()) == (16000, 2, 1)
    assert src.getnframes() >= 3200
    src.readframes(src.getnframes())
print("auto-detected language: pt (p = 0.98)", file=sys.stderr)
print('  Olá!')
print('  Continuo ouvindo.  ')
''')
        cli.chmod(0o700)
        lang_log = root / 'languages.txt'
        self.enterContext(patch.dict(os.environ, {'LANG_LOG': str(lang_log)}))
        read, write = os.pipe()
        with os.fdopen(read, 'rb') as audio, os.fdopen(write, 'wb', buffering=0) as mic:
            real_popen = speech.subprocess.Popen
            fake = self.enterContext(patch.object(speech.subprocess, 'Popen'))

            class Recorder:
                stdout = audio

                def terminate(self):
                    mic.close()

                def wait(self, **_):
                    return 0

            fake.side_effect = lambda args, **kwargs: Recorder() if args[0] == 'parec' else real_popen(args, **kwargs)
            cloud = self.enterContext(patch.object(speech.websocket, 'create_connection'))
            session = local.LocalSession(str(cli), model)
            try:
                # 2.5 s of speech per phrase, enough to trust language detection.
                speech_blocks = 25 * VOICE
                mic.write(speech_blocks + local.PAUSE_BLOCKS * SILENCE)
                self.assertEqual(session.events.get(timeout=3), ('segment', 'Olá! Continuo ouvindo.'))
                self.assertFalse(session.stopping.is_set())
                # Local dictation has no inactivity cutoff; only an explicit stop ends it.
                mic.write(speech_blocks)
                session.stop()
                self.assertEqual(session.events.get(timeout=3), ('segment', 'Olá! Continuo ouvindo.'))
                self.assertEqual(session.events.get(timeout=3), ('done', ''))
                # Only the first phrase pays for language detection.
                self.assertEqual(lang_log.read_text().split(), ['auto', 'pt'])
                cloud.assert_not_called()
            finally:
                session.cancel()

    def test_forced_language_skips_detection(self):
        root = Path(self.enterContext(tempfile.TemporaryDirectory()))
        cli, model = root / 'cli', root / local.MODEL_NAME
        cli.write_text('''#!/usr/bin/env python3
import os, sys
with open(os.environ['LANG_LOG'], 'a') as log:
    log.write(sys.argv[sys.argv.index('-l') + 1] + '\\n')
sys.stdin.buffer.read()
print('  Frase em português.')
''')
        cli.chmod(0o700)
        lang_log = root / 'languages.txt'
        self.enterContext(patch.dict(os.environ, {'LANG_LOG': str(lang_log)}))
        # Build without starting the capture and worker threads this unit test does not need.
        session = local.LocalSession.__new__(local.LocalSession)
        session.cli, session.model = str(cli), model
        session.preferred = session.language = 'pt'
        session.canceled = threading.Event()
        session.language_log = tempfile.TemporaryFile()
        try:
            self.assertEqual(session.transcribe(25 * VOICE), 'Frase em português.')
            self.assertEqual(session.transcribe(25 * VOICE), 'Frase em português.')
        finally:
            session.language_log.close()
        self.assertEqual(lang_log.read_text().split(), ['pt', 'pt'])
        self.assertEqual(session.language, 'pt')

    def test_missing_assets(self):
        with tempfile.TemporaryDirectory() as data, patch.dict(os.environ, {'XDG_DATA_HOME': data}):
            with self.assertRaisesRegex(ValueError, 'Whisper model not found'):
                local.assets()


if __name__ == '__main__':
    unittest.main()
