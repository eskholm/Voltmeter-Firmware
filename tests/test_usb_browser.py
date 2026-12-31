"""Open the generated file in offline Chrome. No actual serial port is selected."""
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from threading import Thread
from tempfile import TemporaryDirectory
import json

from playwright.sync_api import sync_playwright


release = Path(".build/release").resolve()
version = json.loads((release / "manifest.json").read_text())["version"]
installer = release / "firmware" / version / f"VoltMeter-{version}-USB.html"

with sync_playwright() as pw, TemporaryDirectory() as folder:
    browser = pw.chromium.launch(channel="chrome")
    context = browser.new_context()
    page = context.new_page()
    errors, network = [], []
    page.on("pageerror", lambda exc: errors.append(str(exc)[:200]))
    # Chrome can transfer a download outside Playwright's page routes.
    # Serve the release on loopback and shut it down before opening the file.
    handler = partial(SimpleHTTPRequestHandler, directory=str(release))
    with ThreadingHTTPServer(("127.0.0.1", 0), handler) as server:
        worker = Thread(target=server.serve_forever, daemon=True)
        worker.start()
        try:
            page.goto(f"http://127.0.0.1:{server.server_port}/")
            with page.expect_download() as download:
                page.get_by_role("link", name="Download USB installer").click()
            assert download.value.suggested_filename == installer.name
            saved = Path(folder) / installer.name
            download.value.save_as(saved)
            assert saved.read_bytes() == installer.read_bytes()
        finally:
            server.shutdown()
            worker.join()
    context.set_offline(True)
    page.on("request", lambda r: network.append(r.url) if r.url.startswith("http") else None)
    page.goto(saved.as_uri())
    button = page.locator("#install")
    page.locator('#status[data-state="ok"]').wait_for(timeout=10000)
    assert button.is_enabled()
    # Only mock the cancellation path. A test must never open hardware.
    page.add_init_script("""
        window.requests = [];
        Object.defineProperty(navigator, 'serial', {value: {async requestPort(options) {
            window.requests.push(options);
            throw new DOMException('cancelled', 'NotFoundError');
        }}});
    """)
    page.reload()
    button.click()
    assert page.evaluate("window.requests") == [
        {"filters": [{"usbVendorId": 0x303A, "usbProductId": 0x1001}]}]
    assert "Nothing was written" in page.locator("#status").inner_text() and button.is_enabled()
    html = saved.read_text()
    pos = html.index('application/octet-stream">') + 1024
    saved.write_text(html[:pos] + ("B" if html[pos] == "A" else "A") + html[pos + 1:])
    page.reload()
    page.locator('#status[data-state="error"]').wait_for(timeout=10000)
    assert button.is_disabled() and not page.evaluate("window.requests")
    assert not errors and not network, (errors, network)
    browser.close()
    print("PASS offline Chrome download, Web Serial readiness, cancellation and corrupt image rejection")
