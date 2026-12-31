"""Tests for the stdlib MCP server and live IPC / headless routing."""

from http.server import BaseHTTPRequestHandler, HTTPServer
import json
from pathlib import Path
import sys
import tempfile
import threading
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))

from tools.editor.mcp_server import EditorBridge, handle_mcp_message


class MockEditorIpc:
    def __init__(self):
        self.calls = []
        outer = self

        class Handler(BaseHTTPRequestHandler):
            def log_message(self, format, *args):
                return

            def do_GET(self):
                if self.path == "/health":
                    body = json.dumps({"ok": True, "service": "rdnx-editor"}).encode("utf-8")
                    self.send_response(200)
                    self.send_header("Content-Type", "application/json")
                    self.send_header("Content-Length", str(len(body)))
                    self.end_headers()
                    self.wfile.write(body)
                else:
                    self.send_response(404)
                    self.end_headers()

            def do_POST(self):
                length = int(self.headers.get("Content-Length", "0"))
                req = json.loads(self.rfile.read(length).decode("utf-8"))
                outer.calls.append((req["method"], req.get("params", {})))
                if req["method"] in ("editor.capture_preview", "editor.render_spectrogram"):
                    result = {
                        "ok": True,
                        "view": "playfield",
                        "width": 320,
                        "height": 180,
                        "frames": 1,
                        "base64Png": "iVBORw0KGgo=",
                    }
                else:
                    result = {"ok": True, "method": req["method"], "revision": 2}
                body = json.dumps({"jsonrpc": "2.0", "id": req.get("id"), "result": result}).encode("utf-8")
                self.send_response(200)
                self.send_header("Content-Type", "application/json")
                self.send_header("Content-Length", str(len(body)))
                self.end_headers()
                self.wfile.write(body)

        self.server = HTTPServer(("127.0.0.1", 0), Handler)
        self.port = self.server.server_address[1]
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()

    @property
    def url(self) -> str:
        return f"http://127.0.0.1:{self.port}"

    def close(self):
        self.server.shutdown()
        self.server.server_close()


class McpServerTests(unittest.TestCase):
    def test_mcp_handshake_and_live_ipc_routing(self):
        mock = MockEditorIpc()
        try:
            bridge = EditorBridge(ipc_url=mock.url)
            init = handle_mcp_message(bridge, {"jsonrpc": "2.0", "id": 1, "method": "initialize"})
            self.assertEqual(init["result"]["serverInfo"]["name"], "rynamix-chart-editor")

            tools = handle_mcp_message(bridge, {"jsonrpc": "2.0", "id": 2, "method": "tools/list"})
            names = {tool["name"] for tool in tools["result"]["tools"]}
            self.assertTrue(
                {
                    "chart_state",
                    "chart_open",
                    "chart_apply_ops",
                    "chart_render_preview",
                    "chart_undo",
                    "audio_estimate_tempo",
                    "audio_analyze_sections",
                    "audio_extract_onsets",
                    "audio_render_spectrogram",
                    "audio_separate_stems",
                }.issubset(names)
            )

            open_resp = handle_mcp_message(
                bridge,
                {
                    "jsonrpc": "2.0",
                    "id": 20,
                    "method": "tools/call",
                    "params": {
                        "name": "chart_open",
                        "arguments": {
                            "newChart": True,
                            "audio": "song.ogg",
                            "cover": "cover.png",
                            "author": "Composer",
                            "genre": "Trance",
                        },
                    },
                },
            )
            self.assertFalse(open_resp["result"]["isError"])
            self.assertEqual(mock.calls[-1][0], "editor.open")
            self.assertEqual(mock.calls[-1][1]["cover"], "cover.png")
            self.assertEqual(mock.calls[-1][1]["audio"], "song.ogg")

            apply_resp = handle_mcp_message(
                bridge,
                {
                    "jsonrpc": "2.0",
                    "id": 3,
                    "method": "tools/call",
                    "params": {
                        "name": "chart_apply_ops",
                        "arguments": {"ops": [{"op": "add_note", "time": 1.0}]},
                    },
                },
            )
            self.assertFalse(apply_resp["result"]["isError"])
            self.assertEqual(mock.calls[-1][0], "editor.apply_ops")

            preview_resp = handle_mcp_message(
                bridge,
                {
                    "jsonrpc": "2.0",
                    "id": 4,
                    "method": "tools/call",
                    "params": {"name": "chart_render_preview", "arguments": {"view": "playfield"}},
                },
            )
            content = preview_resp["result"]["content"]
            self.assertEqual(len(content), 2)
            self.assertEqual(content[1]["type"], "image")
            self.assertEqual(content[1]["mimeType"], "image/png")

            tempo_resp = handle_mcp_message(
                bridge,
                {
                    "jsonrpc": "2.0",
                    "id": 21,
                    "method": "tools/call",
                    "params": {"name": "audio_estimate_tempo", "arguments": {"minBpm": 80, "maxBpm": 200}},
                },
            )
            self.assertFalse(tempo_resp["result"]["isError"])
            self.assertEqual(mock.calls[-1][0], "editor.analyze_tempo")

            onset_resp = handle_mcp_message(
                bridge,
                {
                    "jsonrpc": "2.0",
                    "id": 22,
                    "method": "tools/call",
                    "params": {
                        "name": "audio_extract_onsets",
                        "arguments": {"fromBar": 0, "toBar": 8, "band": "low"},
                    },
                },
            )
            self.assertFalse(onset_resp["result"]["isError"])
            self.assertEqual(mock.calls[-1][0], "editor.extract_onsets")

            spec_resp = handle_mcp_message(
                bridge,
                {
                    "jsonrpc": "2.0",
                    "id": 23,
                    "method": "tools/call",
                    "params": {"name": "audio_render_spectrogram", "arguments": {"fromBar": 0, "toBar": 4}},
                },
            )
            self.assertFalse(spec_resp["result"]["isError"])
            self.assertEqual(mock.calls[-1][0], "editor.render_spectrogram")
            self.assertEqual(spec_resp["result"]["content"][1]["type"], "image")
        finally:
            mock.close()

    def test_stem_separation_mock_and_cache(self):
        with tempfile.TemporaryDirectory() as tmp:
            tmp_path = Path(tmp)
            fake_audio = tmp_path / "song.wav"
            fake_audio.write_bytes(b"RIFF0000WAVEfmt ")

            # Tiny fake demucs script that creates the 4 standard WAV stems.
            fake_demucs = tmp_path / "fake_demucs.py"
            fake_demucs.write_text(
                "import sys\n"
                "from pathlib import Path\n"
                "args = sys.argv[1:]\n"
                "model = args[args.index('-n') + 1]\n"
                "out = Path(args[args.index('-o') + 1])\n"
                "audio = Path(args[-1])\n"
                "d = out / model / audio.stem\n"
                "d.mkdir(parents=True, exist_ok=True)\n"
                "for stem in ('drums', 'bass', 'vocals', 'other'):\n"
                "    (d / f'{stem}.wav').write_bytes(b'RIFF')\n",
                encoding="utf-8",
            )

            bridge = EditorBridge(
                ipc_url="http://127.0.0.1:1",
                stems_cache_dir=tmp_path / "cache",
                demucs_cmd=[sys.executable, str(fake_demucs)],
            )
            r1 = handle_mcp_message(
                bridge,
                {
                    "jsonrpc": "2.0",
                    "id": 30,
                    "method": "tools/call",
                    "params": {"name": "audio_separate_stems", "arguments": {"audio": str(fake_audio)}},
                },
            )
            self.assertFalse(r1["result"]["isError"])
            p1 = json.loads(r1["result"]["content"][0]["text"])
            self.assertFalse(p1["cached"])
            self.assertEqual(set(p1["stems"].keys()), {"drums", "bass", "vocals", "other"})

            # Second call hits cache without re-running Demucs.
            r2 = handle_mcp_message(
                bridge,
                {
                    "jsonrpc": "2.0",
                    "id": 31,
                    "method": "tools/call",
                    "params": {"name": "audio_separate_stems", "arguments": {"audio": str(fake_audio)}},
                },
            )
            self.assertFalse(r2["result"]["isError"])
            p2 = json.loads(r2["result"]["content"][0]["text"])
            self.assertTrue(p2["cached"])
            self.assertEqual(p1["stems"], p2["stems"])

            # Missing Demucs produces a clear fallback hint.
            bridge_no_demucs = EditorBridge(ipc_url="http://127.0.0.1:1", stems_cache_dir=tmp_path / "cache2")
            bridge_no_demucs._find_demucs_cmd = lambda: None
            r3 = handle_mcp_message(
                bridge_no_demucs,
                {
                    "jsonrpc": "2.0",
                    "id": 32,
                    "method": "tools/call",
                    "params": {"name": "audio_separate_stems", "arguments": {"audio": str(fake_audio)}},
                },
            )
            self.assertTrue(r3["result"]["isError"])
            self.assertIn("audio_extract_onsets", r3["result"]["content"][0]["text"])

    def test_live_only_tool_reports_clear_error_when_offline(self):
        bridge = EditorBridge(ipc_url="http://127.0.0.1:1")
        resp = handle_mcp_message(
            bridge,
            {
                "jsonrpc": "2.0",
                "id": 5,
                "method": "tools/call",
                "params": {"name": "chart_seek", "arguments": {"bar": 4.0}},
            },
        )
        self.assertTrue(resp["result"]["isError"])
        self.assertIn("--ipc", resp["result"]["content"][0]["text"])

        open_err = handle_mcp_message(
            bridge,
            {
                "jsonrpc": "2.0",
                "id": 6,
                "method": "tools/call",
                "params": {"name": "chart_open", "arguments": {"audio": "song.ogg"}},
            },
        )
        self.assertTrue(open_err["result"]["isError"])
        self.assertIn("--ipc", open_err["result"]["content"][0]["text"])


if __name__ == "__main__":
    unittest.main()
