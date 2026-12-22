#!/usr/bin/env python3
import concurrent.futures
import hashlib
import pathlib
import subprocess

base = pathlib.Path(__file__).resolve().parents[1]
cache = base / "build/noble"
root = cache / "sysroot"
cache.mkdir(parents=True, exist_ok=True)


def fetch(line):
    digest, path = line.split()
    deb = cache / path.split("/")[-1]
    if not deb.exists():
        subprocess.run(["curl", "-fsSL", "--retry", "3", "--max-time", "180",
                        "https://ports.ubuntu.com/ubuntu-ports/" + path, "-o", deb], check=True)
    if hashlib.sha256(deb.read_bytes()).hexdigest() != digest:
        raise ValueError(f"SHA256 mismatch: {deb}")
    return deb


with concurrent.futures.ThreadPoolExecutor(5) as pool:
    for package in pool.map(fetch, (base / "setup/noble-arm64.lock").read_text().splitlines()):
        subprocess.run(["dpkg-deb", "-x", package, root], check=True)
for name in ("lib", "lib64"):
    if not (root / name).is_symlink() and not (root / name).exists():
        (root / name).symlink_to("usr/lib")
