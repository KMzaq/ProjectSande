"""Read-only check of the configured game map and game mode, run by UE's Python commandlet."""
import configparser
from pathlib import Path

import unreal


project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
settings = configparser.ConfigParser(interpolation=None, strict=False)
settings.read(project / "Config/DefaultEngine.ini", encoding="utf-8-sig")
maps = settings["/Script/EngineSettings.GameMapsSettings"]
level = maps["GameDefaultMap"].split(".")[0]
mode = maps["GlobalDefaultGameMode"]

registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.wait_for_completion()
if not any(asset.asset_class_path.asset_name == "World" for asset in registry.get_assets_by_package_name(level)):
    raise RuntimeError(f"GameDefaultMap is not a registered World: {level}")
if not unreal.load_class(None, mode):
    raise RuntimeError(f"Could not load GlobalDefaultGameMode: {mode}")
unreal.log(f"SANDE_SMOKE_OK map={level} mode={mode}")
