"""Black-box tests with a private runtime directory and a silent HTTP stream."""
import http.server
import io
import json
import os
from pathlib import Path
import socket
import subprocess
import sys
import tempfile
import threading
import time
import unittest
import wave

APP = sys.argv.pop(1)
audio = io.BytesIO()
with wave.open(audio, "wb") as wav:
    wav.setparams((1, 2, 44100, 0, "NONE", ""))
    wav.writeframes(bytes(44100 * 2 * 30))


class Station(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        if not self.headers.get("User-Agent", "").startswith("TrayWave/"):
            self.server.connections += 1
        self.send_response(200)
        self.send_header("Content-Type", "audio/wav")
        self.send_header("Content-Length", str(len(audio.getbuffer())))
        self.end_headers()
        try:
            self.wfile.write(audio.getvalue())
        except OSError:
            pass


class Player(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        root = Path(tmp.name)
        self.env = dict(os.environ, HOME=tmp.name, XDG_CONFIG_HOME=tmp.name,
                        XDG_RUNTIME_DIR=tmp.name, QT_QPA_PLATFORM="offscreen",
                        DBUS_SESSION_BUS_ADDRESS="unix:path=" + tmp.name + "/no-bus",
                        QT_FORCE_STDERR_LOGGING="1", QT_MEDIA_BACKEND="ffmpeg")
        self.sock = root / "traywave.sock"
        self.config = root / "traywave/config.json"
        self.config.parent.mkdir()
        self.log = root / "player.log"
        self.server = http.server.ThreadingHTTPServer(("127.0.0.1", 0), Station)
        self.server.connections = 0
        self.addCleanup(self.server.server_close)
        threading.Thread(target=self.server.serve_forever, args=(0.05,), daemon=True).start()
        self.addCleanup(self.server.shutdown)
        url = f"http://127.0.0.1:{self.server.server_port}/radio"
        self.config.write_text(json.dumps(dict(was_playing=True, muted=True, volume=50,
                                              last_station=dict(name="Test", url=url))))

    def state(self):
        return json.loads(self.config.read_text())

    def wait_for(self, condition):
        end = time.monotonic() + 6
        while time.monotonic() < end:
            if condition():
                return
            time.sleep(0.05)
        self.fail(self.log.read_text() if self.log.exists() else "Timed out")

    def start(self, *args):
        with self.log.open("w") as log:
            proc = subprocess.Popen([APP, *args], env=self.env, stderr=log)
        self.addCleanup(proc.wait, timeout=3)
        self.addCleanup(proc.kill)
        self.wait_for(self.sock.exists)
        return proc

    def command(self, arg, expected=0):
        result = subprocess.run([APP, arg], env=self.env, timeout=5)
        self.assertEqual(result.returncode, expected)

    def test_stop_cancels_resume(self):
        proc = self.start("--stop")
        self.wait_for(lambda: not self.state()["was_playing"])
        time.sleep(2)
        self.assertFalse(self.state()["was_playing"])
        self.assertEqual(self.server.connections, 0)
        self.command("--volume-up")
        self.wait_for(lambda: self.state()["volume"] == 55)
        self.command("--quit")
        self.assertEqual(proc.wait(timeout=4), 0)

    def test_resume_and_replay(self):
        proc = self.start()
        self.wait_for(lambda: self.server.connections >= 1)
        self.assertTrue(self.state()["muted"])
        self.command("--stop")
        self.assertFalse(self.state()["was_playing"])
        count = self.server.connections
        self.command("--play")
        self.wait_for(lambda: self.server.connections > count)
        self.assertFalse(self.state()["muted"])
        self.command("--quit")
        self.assertEqual(proc.wait(timeout=4), 0)
        self.assertTrue(self.state()["was_playing"])
        self.assertNotIn("Failed to seek", self.log.read_text())

    def test_missing_ack(self):
        with socket.socket(socket.AF_UNIX) as listener:
            listener.bind(str(self.sock))
            listener.listen()
            self.command("--volume-up", expected=1)

    def test_simultaneous_launch(self):
        processes = []
        for _ in range(4):
            proc = subprocess.Popen([APP, "--stop"], env=self.env)
            self.addCleanup(proc.wait, timeout=3)
            self.addCleanup(proc.kill)
            processes.append(proc)
        self.wait_for(lambda: sum(p.poll() is None for p in processes) == 1)
        self.command("--quit")
        for proc in processes:
            self.assertEqual(proc.wait(timeout=4), 0)

    def test_invalid_ack(self):
        with socket.socket(socket.AF_UNIX) as listener:
            listener.bind(str(self.sock))
            listener.listen()
            listener.settimeout(4)
            with subprocess.Popen([APP, "--volume-up"], env=self.env) as proc:
                client, _ = listener.accept()
                with client:
                    client.settimeout(3)
                    self.assertEqual(client.recv(10, socket.MSG_WAITALL), b"volume-up\n")
                    client.sendall(b"error\n")
                self.assertEqual(proc.wait(timeout=3), 1)

    def test_partial_command(self):
        proc = self.start("--stop")
        with socket.socket(socket.AF_UNIX) as client:
            client.connect(str(self.sock))
            client.settimeout(0.3)
            client.sendall(b"vol")
            with self.assertRaises(socket.timeout):
                client.recv(3)
            client.settimeout(3)
            client.sendall(b"ume-up\n")
            self.assertEqual(client.recv(3, socket.MSG_WAITALL), b"ok\n")
        self.command("--quit")
        self.assertEqual(proc.wait(timeout=4), 0)
        self.assertEqual(self.state()["volume"], 55)


if __name__ == "__main__":
    unittest.main(verbosity=2)
