// VoltMeter recovery uses Espressif's standard auto-reset/flashing code.
// No erase-all operation is offered. Normal writes never touch the NVS partition.
export async function installFirmware({ ESPLoader, Transport, port, image, metadata, md5, progress = () => {} }) {
  if (!(image instanceof Uint8Array) || image[0] !== 0xe9 || metadata.chip !== "ESP32-C3") throw new Error("Invalid firmware image.");
  const end = Math.ceil(image.length / 4096) * 4096;
  if (end > metadata.NVS_offset || metadata.NVS_offset !== 0x390000) throw new Error("The firmware would overwrite saved device settings.");
  const sha = [...new Uint8Array(await crypto.subtle.digest("SHA-256", image))].map(x => x.toString(16).padStart(2, "0")).join("");
  if (sha !== metadata.sha256) throw new Error("Firmware checksum verification failed.");
  const transport = new Transport(port, true);
  const loader = new ESPLoader({ transport, baudrate: 115200, debugLogging: false });
  try {
    const chip = String(await loader.main());
    if (!chip.startsWith("ESP32-C3")) throw new Error("The selected serial port is not an ESP32-C3.");
    await loader.writeFlash({
      fileArray: [{ data: image, address: 0 }], flashMode: "dio", flashFreq: "80m", flashSize: "4MB",
      eraseAll: false, compress: true,
      calculateMD5Hash: bytes => md5(typeof bytes === "string" ? Uint8Array.from(bytes, c => c.charCodeAt(0)) : bytes),
      reportProgress: (_file, written, total) => progress(Math.round(written * 100 / total))
    });
    await loader.after("hard_reset");
  } finally {
    try { await transport.disconnect(); } catch (_) { /* Already unplugged or closed. */ }
  }
}
