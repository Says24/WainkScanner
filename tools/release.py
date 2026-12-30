"""Build the public WAiNK Scanner ZIP from an isolated copy in a local Dev workspace."""
from pathlib import Path
import re
import shutil
import sys
import tempfile
import zipfile

MOD = Path(__file__).resolve().parents[1]
ROOT = MOD.parents[1]
if not (ROOT / "dev.py").is_file():
    raise SystemExit("Use the local Dev workspace with dev.py and the VISE kit installed.")
sys.path.insert(0, str(ROOT))
import dev

TARGETS = ("ws_scan_test", "ws_hotel_test", "ws_weapon_probe_test")
MODULES = ("baseline", "config", "constants", "fleet_cache", "hotel", "i18n",
           "incar", "overlay", "stats_math", "storage_tab", "vehicle_db")
SCRIPTS = ["scripts/waink_scanner.luau", *(f"scripts/lib/ws_{m}.luau" for m in MODULES)]
PLUGIN = "plugins/WainkScanner.asi"
DOCS = ("LICENSE", "CHANGELOG.md", "README.md", "README.ru.md")


def stage(src):
    for folder in ("native", "tests"):
        for p in (MOD / folder).iterdir():
            if p.suffix in (".hpp", ".cpp", ".luau") or p.name == "CMakeLists.txt":
                (src / folder).mkdir(exist_ok=True)
                shutil.copyfile(p, src / folder / p.name)
    for name in SCRIPTS:
        dest = src / name
        dest.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(MOD / name, dest)
    constants = src / "scripts/lib/ws_constants.luau"
    text = constants.read_text(encoding="utf-8")
    match = re.search(r'^C\.VERSION = "(\d+\.\d+\.\d+)-dev"$', text, re.M)
    if not match or text.count("C.VERSION = ") != 1:
        raise ValueError("Expected one X.Y.Z-dev version in ws_constants.luau")
    version = match[1]
    constants.write_text(text.replace(match[0], f'C.VERSION = "{version}"'), encoding="utf-8", newline="\n")
    for p in (src / "scripts").rglob("*.luau"):
        for module in re.findall(r'require\("(\w+)"\)', p.read_text(encoding="utf-8")):
            if not (src / f"scripts/lib/{module}.luau").is_file():
                raise ValueError(f"{p.name}: missing dependency {module}")
    return version


def native(src, build):
    if not dev.find_game_exe().is_file():
        raise FileNotFoundError("The local client is required for the release RVA check.")
    if not (src / "native/ws_rvas.hpp").is_file():
        raise FileNotFoundError("Missing native/ws_rvas.hpp")
    dev.verify_rvas(src / "native")
    cmake = dev.cmake()
    dev.run(cmake, "-S", src / "native", "-B", build, "-A", "x64",
            f"-DVISE_DIR={dev.KIT / 'lib/cmake/VISE'}")
    dev.run(cmake, "--build", build, "--config", "Release", "--target", "WainkScanner", *TARGETS)
    module = build / "Release/WainkScanner.asi"
    dev.run(dev.KIT / "bin/vise-sdk-host.exe", module)
    for target in TARGETS:
        dev.run(build / "Release" / (target + ".exe"))
    # Use local reference files only for the optional layout tests, never for packaging.
    data = ROOT / "scratch/recon/waink/ui_raw"
    for ui in ("hash_c85d3373d1cd20f3", "storage_management_menu/screens/storage_management_menu_host",
               "stat_info_panel/controls/info_label_banner", "shops/screens/shops_main"):
        ref = data / ui
        if ref.is_file():
            dev.run(build / "Release/ws_hotel_test.exe", ref, build / "layout-test.bin")
            print("Verified layout", ref.name)
        else:
            print("SKIP missing optional layout", ref.name)
    return module


def documentation(version):
    for name in DOCS:
        text = (MOD / name).read_text(encoding="utf-8")
        if name.startswith("README"):
            if f"WainkScanner-v{version}.zip" not in text:
                raise ValueError(f"Stale version in {name}")
            # Keep the repository gallery and developer notes out of the offline guide.
            text = re.sub(r"<!-- repo-only -->.*?<!-- /repo-only -->\s*", "", text, flags=re.S)
            if "docs/images/" in text:
                raise ValueError(f"Missing offline image in {name}")
        if name == "CHANGELOG.md" and re.findall(r"^## \[([\d.]+)\]", text, re.M)[:1] != [version]:
            raise ValueError("Update the public changelog before packaging")
        yield f"docs/WainkScanner/{name}", text.encode("utf-8")


def main():
    dist = ROOT / "dist"
    dist.mkdir(exist_ok=True)
    (ROOT / "build").mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(prefix="ws-", dir=ROOT / "build") as tmp:
        src = Path(tmp)
        version = stage(src)
        files = dev.luau(src)
        if set(files) != set(SCRIPTS):
            raise ValueError("Unexpected Luau manifest")
        files[PLUGIN] = native(src, src / "out")
        content = {name: p.read_bytes() for name, p in files.items()}
        content.update(documentation(version))
        if version.encode() not in content[PLUGIN] or (version + "-dev").encode() in content[PLUGIN]:
            raise ValueError("Native version mismatch")
        if any(tag in content[PLUGIN] for tag in (b"[WS-BAGS]", b"[WS-HOTEL]", b"[WS weapons]",
                                                   b"[WS-SC]", b"ws:hotel:car", b"ws:hotel:done",
                                                   b"ws:hotel:status", b"ws:core:incar_target")):
            raise ValueError("Development-only native diagnostics in public binary")
        archive = src / f"WainkScanner-v{version}.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
            for name in sorted(content):
                z.writestr(name, content[name])
        with zipfile.ZipFile(archive) as z:
            if z.testzip() or z.namelist() != sorted(content) or any(
                    z.read(name) != data for name, data in content.items()):
                raise ValueError("ZIP verification failed")
        sha = dev.digest(archive)
        check = src / f"{archive.stem}-SHA256.txt"
        check.write_text(f"{sha}  {archive.name}\n", encoding="ascii")
        archive.replace(dist / archive.name)
        check.replace(dist / check.name)
        print(f"{archive.name}  {len(content)} files  SHA-256 {sha}")


if __name__ == "__main__":
    main()
