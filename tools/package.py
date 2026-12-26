"""Stage or verify a World Makeover release. Python 3.10+, standard library only."""
from pathlib import Path
import argparse
import hashlib
import io
import re
import struct
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DLL = "nativePC/plugins/WorldMakeover.dll"
AL = "AsteraLoader/plugins/world_makeover_frame/"
RELAY = AL+"world_makeover_frame.dll"
BASE = "nativePC/plugins/WorldMakeover/"
LICENSES = ("LICENSE.SafetyHook", "LICENSE.Zydis", "LICENSE.Zycore",
            "WorldDiff-LICENSE.txt", "WorldShapeKeys-LICENSE.txt", "WorldPluginHub-LICENSE.txt")


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def put(path, data, check):
    if path.is_file() and path.read_bytes() == data:
        return
    require(not check, f"Missing or different file: {path}")
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_bytes(data)


def release_info():
    header = (ROOT / "src/Version.h").read_text(encoding="utf-8-sig")
    version = ".".join(re.search(r"^#define WMP_" + k + r" (\d+)$", header, re.M)[1]
                       for k in ("MAJOR", "MINOR", "PATCH"))
    notes = (ROOT / "CHANGELOG.md").read_text(encoding="utf-8-sig")
    current = re.search(r"^## (\d+\.\d+\.\d+) · (\d{4})-(\d{2})-(\d{2})$", notes, re.M)
    require(current and current[1] == version, "Version.h / CHANGELOG.md version mismatch")
    return version, tuple(map(int, current.groups()[1:])) + (0, 0, 0)


def check_binary(data, version):
    require(data[:2] == b"MZ", "Expected a PE image")
    pe = struct.unpack_from("<I", data, 60)[0]
    require(data[pe:pe+6] == b"PE\0\0\x64\x86" and
            struct.unpack_from("<H", data, pe+22)[0] & 0x2000 and
            struct.unpack_from("<H", data, pe+24)[0] == 0x20b, "Expected an x64 DLL")
    for text in ["外观管理器", version, "WorldMakeover.dll"]:
        require((text + "\0").encode("utf-16-le") in data, "Missing version resource: " + text)
    require(("World Makeover " + version + " pid=").encode() in data and
            b"world.makeover\0" in data, "Unexpected runtime name or version")
    for encoding in ("utf-8", "utf-16-le"):
        require(str(ROOT).encode(encoding) not in data, "Embedded local build path")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--stage", type=Path, default=ROOT / "发布")
    parser.add_argument("--out", type=Path, default=ROOT / "build/release")
    parser.add_argument("--check", action="store_true", help="Read-only comparison")
    args = parser.parse_args()
    require(args.stage.is_absolute() and args.out.is_absolute(), "Use absolute paths")
    version, date = release_info()
    original = {BASE+"LICENSE.txt": ROOT / "LICENSE",
                BASE+"THIRD_PARTY_NOTICES.md": ROOT / "THIRD_PARTY_NOTICES.md",
                BASE+"更新日志.md": ROOT / "CHANGELOG.md"}
    for f in LICENSES:
        original[BASE+"licenses/"+f] = ROOT / "licenses" / f
    original[AL+"LICENSE.AsteraLoader.txt"] = ROOT / "third_party/al/LICENSE"
    names = {DLL, RELAY, *original}
    actual = {p.relative_to(args.stage).as_posix() for folder in ("nativePC", "AsteraLoader")
              for p in (args.stage / folder).rglob("*") if p.is_file()}
    require(names == actual, f"Unexpected or missing files: {sorted(names ^ actual)}")
    body = {}
    for name in sorted(names, key=lambda x: (x != DLL, x)):
        source = args.stage / name
        require(source.resolve().is_relative_to(args.stage.resolve()) and not source.is_symlink(),
                f"Not a regular staged file: {name}")
        body[name] = source.read_bytes()
        if name in original:
            require(body[name] == original[name].read_bytes(), "Out of date: " + name)
    check_binary(body[DLL], version)
    require(body[RELAY].startswith(b"MZ") and all(s in body[RELAY] for s in
            (b"al_plugin_init\0", b"al_plugin_info\0", b"WorldMakeoverBindFrameV1\0",
             b"al.frame\0", version.encode()+b"\0")), "Missing or incompatible Astera adapter")
    manifest = "".join(f"{digest(data)}  {name}\n" for name, data in body.items()).encode()
    put(args.stage / "SHA256.txt", manifest, args.check)
    archive = io.BytesIO()
    with zipfile.ZipFile(archive, "w") as z:
        for name, data in body.items():
            entry = zipfile.ZipInfo(name, date)
            entry.create_system = 0
            entry.external_attr = 0x20
            z.writestr(entry, data, compress_type=zipfile.ZIP_DEFLATED, compresslevel=9)
    filename = f"WorldMakeover-v{version}.zip"
    package = args.out / filename
    if not args.check:
        put(package, archive.getvalue(), False)
    with zipfile.ZipFile(package) as z:
        require(z.namelist() == list(body) and z.testzip() is None, "ZIP inventory or CRC mismatch")
        for name, data in body.items():
            require(z.read(name) == data, "Archive mismatch: " + name)
    # A different zlib version can change compression without changing any entry.
    checksum = f"{digest(package.read_bytes())}  {filename}\n"
    put(args.out / f"SHA256SUMS-v{version}.txt", checksum.encode("ascii"), args.check)
    print(f"Verified {len(body)} entries, version {version}")
    print(checksum, end="")


if __name__ == "__main__":
    main()
