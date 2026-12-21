#!/usr/bin/env python3
import hashlib
import os
import pathlib
import re
import subprocess
import zipfile

Path = pathlib.Path
base = Path(__file__).resolve().parents[1]
root = base / "build/noble/sysroot"
sdk = Path(os.environ["SONY_SDK_DIR"]) / "linux_arm_v8"
out = base / "build/mobile"
assets = out / "assets"
java = out / "java/app/alphafocus"
assets.mkdir(exist_ok=True, parents=True)
java.mkdir(exist_ok=True, parents=True)

private = {name: sdk / name for name in (
    "libCr_Core.so", "libmonitor_protocol.so", "libmonitor_protocol_pf.so",
    "CrAdapter/libCr_PTP_IP.so", "CrAdapter/libCr_PTP_USB.so",
    "CrAdapter/libusb-1.0.so", "CrAdapter/libssh2.so")}
program = base / "build/arm/af_assist"
public = {"opt/af/af_assist": program, "etc/os-release": root / "usr/lib/os-release",
          "usr/share/doc/ncnn/LICENSE": base / "third_party/ncnn-20261020/LICENSE.txt"}
public["usr/share/doc/models/NOTICE"] = base / "models/NOTICE.md"
for line in (base / "setup/models.sha256").read_text().splitlines():
    digest, name = line.split()
    model = base / "models" / name
    if not model.is_file() or hashlib.sha256(model.read_bytes()).hexdigest() != digest:
        raise ValueError(f"{name}: missing or incorrect model; run bash setup/convert-models.sh")
    public["opt/af/models/" + name] = model
pending = [program, *private.values()]
seen = {p.name for p in pending}
while pending:
    binary = pending.pop()
    elf = subprocess.check_output(["readelf", "-hdW", binary], text=True, env=dict(os.environ, LC_ALL="C"))
    if "AArch64" not in elf or (binary == program and "RUNPATH" in elf):
        raise ValueError(binary)
    for name in re.findall(r"\(NEEDED\).*?\[(.*?)\]", elf):
        if name not in seen:
            path = root / "usr/lib/aarch64-linux-gnu" / name
            if not path.resolve().is_relative_to(root):
                raise ValueError(path)
            public["lib/" + name] = path
            pending.append(path)
            seen.add(name)

for line in (base / "setup/noble-arm64.lock").read_text().splitlines():
    pkg = line.split("/")[-1].split("_")[0]
    notice = "usr/share/doc/" + pkg + "/copyright"
    if (root / notice).is_file():
        public[notice] = root / notice


def record(name, data):
    return f'        new Entry("{name}", {len(data)}, "{hashlib.sha256(data).hexdigest()}"),\n'


runtime_entries = ""
with zipfile.ZipFile(assets / "ubuntu.zip", "w", zipfile.ZIP_DEFLATED) as archive:
    for name, path in sorted(public.items()):
        if not path.resolve().is_relative_to(base) or "/sdk/" in str(path.resolve()):
            raise ValueError(path)
        data = path.read_bytes()
        archive.writestr(zipfile.ZipInfo(name), data, compress_type=zipfile.ZIP_DEFLATED)
        runtime_entries += record(name, data)
sdk_entries = "".join(record(name, path.read_bytes()) for name, path in private.items())
version = hashlib.sha256((runtime_entries + sdk_entries).encode()).hexdigest()[:24]
(java / "Payload.java").write_text(f"""package app.alphafocus;

final class Payload {{
    static final String VERSION = "{version}";
    static final Entry[] RUNTIME = {{
{runtime_entries}    }};
    static final Entry[] SDK = {{
{sdk_entries}    }};
}}
""")
print(f"Ubuntu {version}: {len(public)} files, {len(private)} private hashes only")
