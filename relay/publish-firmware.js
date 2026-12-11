// Publish a built firmware to the relay so the Indicate can install it over Wi-Fi.
//
//   node publish-firmware.js --init           create your signing key (once) and write the public half into the sketch
//   node publish-firmware.js [path\to.bin]    sign the built .bin (version from config.h) and upload it to your relay
//
// The private key stays in firmware/OTA-SIGNING-KEY-do-not-share.pem (git-ignored). The board only installs
// files signed with it. Lose it and the next update has to go on over USB with a new public key.
const fs = require("fs"), path = require("path"), crypto = require("crypto");
const fwDir = path.join(__dirname, "..", "firmware");
const keyFile = path.join(fwDir, "OTA-SIGNING-KEY-do-not-share.pem");
const header = path.join(fwDir, "zirwos_indicate", "ota_key.h");

function writeHeader(privatePem) {
  const pub = crypto.createPublicKey(privatePem).export({ type: "spki", format: "pem" }).trim().split("\n");
  fs.writeFileSync(header, "// Public half of the firmware signing key (written by relay/publish-firmware.js --init).\n#pragma once\n" +
    "static const char OTA_PUBLIC_KEY[] =\n" + pub.map(l => `  "${l.trim()}\\n"`).join("\n") + ";\n");
}

(async () => {
  if (process.argv.includes("--init")) {
    if (!fs.existsSync(keyFile)) {
      const { privateKey } = crypto.generateKeyPairSync("ec", { namedCurve: "prime256v1" });
      fs.writeFileSync(keyFile, privateKey.export({ type: "pkcs8", format: "pem" }), { flag: "wx" });
      console.log("created", path.basename(keyFile));
    }
    writeHeader(fs.readFileSync(keyFile, "utf8"));
    console.log("wrote ota_key.h");
    return;
  }
  const secrets = JSON.parse(fs.readFileSync(path.join(__dirname, "SECRETS-do-not-share.json"), "utf8").replace(/^﻿/, ""));
  const version = /#define\s+FW_VERSION\s+"([\d.]+)"/.exec(fs.readFileSync(path.join(fwDir, "zirwos_indicate", "config.h"), "utf8"))[1];
  const binArg = process.argv.slice(2).find(a => !a.startsWith("--"));
  const binPath = binArg || path.join(fwDir, "build", "zirwos_indicate.ino.bin");
  if (!fs.existsSync(binPath)) throw new Error("no firmware file at " + binPath + ": compile first, or give the path to the .bin");
  const bin = fs.readFileSync(binPath);
  if (!bin.includes(Buffer.from(version))) throw new Error("the built file does not contain version " + version + ": compile first");
  const sha = crypto.createHash("sha256").update(bin).digest("hex");
  const sig = crypto.sign("sha256", Buffer.from(`zirwos-fw|${version}|${sha}`), fs.readFileSync(keyFile, "utf8")).toString("hex");
  const url = `${secrets.relay_url}/v1/d/${secrets.device_id}/fw?v=${version}&sha=${sha}&sig=${sig}`;
  const r = await fetch(url, { method: "POST", headers: { "x-zirwos-key": secrets.ingest_key, "content-type": "application/octet-stream" }, body: bin });
  const j = await r.json().catch(() => ({}));
  if (!r.ok) throw new Error(j.error || "HTTP " + r.status);
  console.log(`published ${version} (${bin.length} bytes). Press "Install update" in the web app or on the board.`);
})().catch(e => { console.error(e.message); process.exit(1); });
