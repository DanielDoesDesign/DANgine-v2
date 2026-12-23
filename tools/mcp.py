"""Call a DANgine MCP tool from the command line (Python stdlib only).

    python tools/mcp.py engine_status
    python tools/mcp.py console_exec '{"command": "cam_info"}'
    python tools/mcp.py capture_frame '{"scale": 2}' --image out.png

Prints text content; with --image, writes the first image content to that file.
Waits up to 10 s for the engine to come up. Port: env DANGINE_MCP_PORT (default 7777).
"""
import base64
import json
import os
import sys
import time
import urllib.error
import urllib.request

URL = f"http://127.0.0.1:{os.environ.get('DANGINE_MCP_PORT', '7777')}/mcp"


def call(tool, args):
    body = json.dumps({"jsonrpc": "2.0", "id": 1, "method": "tools/call",
                       "params": {"name": tool, "arguments": args}}).encode()
    deadline = time.time() + 10
    while True:
        try:
            req = urllib.request.Request(URL, body, {"Content-Type": "application/json"})
            with urllib.request.urlopen(req, timeout=15) as resp:
                return json.load(resp)
        except urllib.error.URLError:
            if time.time() > deadline:
                raise
            time.sleep(0.3)


def main():
    argv = sys.argv[1:]
    image = None
    if "--image" in argv:
        i = argv.index("--image")
        image = argv[i + 1]
        del argv[i:i + 2]
    if not argv:
        sys.exit(__doc__)
    reply = call(argv[0], json.loads(argv[1]) if len(argv) > 1 else {})
    if "error" in reply:
        sys.exit(f"error: {reply['error']}")
    result = reply["result"]
    for item in result.get("content", []):
        if item["type"] == "text":
            print(item["text"])
        elif item["type"] == "image" and image:
            with open(image, "wb") as f:
                f.write(base64.b64decode(item["data"]))
            print(f"image -> {image}")
    sys.exit(1 if result.get("isError") else 0)


if __name__ == "__main__":
    main()
