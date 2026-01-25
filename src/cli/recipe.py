"""
FujiCore-CLI - Recipe Orchestrator

Manages film simulation recipes in JSON format.
Recipes define the complete processing pipeline including:
- Base film emulation
- 3D LUT path
- White balance adjustments
- Color channel modifications
- Grain settings
- Tone curve parameters

Based on community profiles from t3mujinpack, dtstyle.net, and Pixls.us
"""

import json
import os
from dataclasses import dataclass, field, asdict
from typing import Optional, Dict, List, Any
from pathlib import Path
import logging

logger = logging.getLogger(__name__)


@dataclass
class WhiteBalanceSettings:
    """White balance configuration"""
    kelvin: int = 5500
    red_shift: int = 0      # -9 to +9 (Fujifilm style)
    blue_shift: int = 0     # -9 to +9

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: Dict[str, Any]) -> "WhiteBalanceSettings":
        return cls(
            kelvin=data.get("kelvin", 5500),
            red_shift=data.get("red_shift", 0),
            blue_shift=data.get("blue_shift", 0)
        )


@dataclass
class GrainSettings:
    """Film grain configuration"""
    enabled: bool = False
    strength: str = "weak"      # weak, weak_large, strong, strong_large
    size: str = "small"         # small, large

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: Dict[str, Any]) -> "GrainSettings":
        return cls(
            enabled=data.get("enabled", False),
            strength=data.get("strength", "weak"),
            size=data.get("size", "small")
        )


@dataclass
class ToneCurveSettings:
    """Tone curve / contrast settings"""
    highlight_tone: int = 0     # -2 to +4
    shadow_tone: int = 0        # -2 to +4
    contrast: float = 1.0       # Base contrast multiplier

    def to_dict(self) -> Dict[str, Any]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: Dict[str, Any]) -> "ToneCurveSettings":
        return cls(
            highlight_tone=data.get("highlight_tone", 0),
            shadow_tone=data.get("shadow_tone", 0),
            contrast=data.get("contrast", 1.0)
        )


@dataclass
class ColorChannelSettings:
    """Per-channel color adjustments (Fujifilm style -9 to +9)"""
    red: int = 0
    orange: int = 0
    yellow: int = 0
    green: int = 0
    cyan: int = 0
    blue: int = 0
    purple: int = 0

    def to_dict(self) -> Dict[str, int]:
        return asdict(self)

    @classmethod
    def from_dict(cls, data: Dict[str, int]) -> "ColorChannelSettings":
        return cls(
            red=data.get("red", 0),
            orange=data.get("orange", 0),
            yellow=data.get("yellow", 0),
            green=data.get("green", 0),
            cyan=data.get("cyan", 0),
            blue=data.get("blue", 0),
            purple=data.get("purple", 0)
        )


@dataclass
class Recipe:
    """
    Complete film simulation recipe

    Defines all parameters needed to process a RAW file with
    a specific film look.
    """
    recipe_name: str
    base_emulation: str = "Provia"
    lut_path: Optional[str] = None

    # Color adjustments
    white_balance: WhiteBalanceSettings = field(default_factory=WhiteBalanceSettings)
    saturation: float = 1.0
    color_channels: ColorChannelSettings = field(default_factory=ColorChannelSettings)

    # Tone settings
    tone_curve: ToneCurveSettings = field(default_factory=ToneCurveSettings)

    # Grain
    grain: GrainSettings = field(default_factory=GrainSettings)

    # Metadata
    description: str = ""
    author: str = ""
    source: str = ""  # e.g., "t3mujinpack", "dtstyle.net", "custom"

    def to_dict(self) -> Dict[str, Any]:
        """Convert recipe to dictionary for JSON serialization"""
        return {
            "recipe_name": self.recipe_name,
            "base_emulation": self.base_emulation,
            "lut_path": self.lut_path,
            "color_adjustments": {
                "white_balance": self.white_balance.to_dict(),
                "saturation": self.saturation,
                "highlight_tone": self.tone_curve.highlight_tone,
                "shadow_tone": self.tone_curve.shadow_tone,
                "color_channels": self.color_channels.to_dict()
            },
            "grain": self.grain.to_dict(),
            "metadata": {
                "description": self.description,
                "author": self.author,
                "source": self.source
            }
        }

    def to_json(self, indent: int = 2) -> str:
        """Serialize recipe to JSON string"""
        return json.dumps(self.to_dict(), indent=indent)

    def save(self, path: str) -> None:
        """Save recipe to JSON file"""
        with open(path, 'w', encoding='utf-8') as f:
            f.write(self.to_json())
        logger.info(f"Recipe saved to {path}")

    @classmethod
    def from_dict(cls, data: Dict[str, Any]) -> "Recipe":
        """Create recipe from dictionary"""
        color_adj = data.get("color_adjustments", {})
        metadata = data.get("metadata", {})

        return cls(
            recipe_name=data.get("recipe_name", "Untitled"),
            base_emulation=data.get("base_emulation", "Provia"),
            lut_path=data.get("lut_path"),
            white_balance=WhiteBalanceSettings.from_dict(
                color_adj.get("white_balance", {})
            ),
            saturation=color_adj.get("saturation", 1.0),
            color_channels=ColorChannelSettings.from_dict(
                color_adj.get("color_channels", {})
            ),
            tone_curve=ToneCurveSettings(
                highlight_tone=color_adj.get("highlight_tone", 0),
                shadow_tone=color_adj.get("shadow_tone", 0),
                contrast=color_adj.get("contrast", 1.0)
            ),
            grain=GrainSettings.from_dict(data.get("grain", {})),
            description=metadata.get("description", ""),
            author=metadata.get("author", ""),
            source=metadata.get("source", "")
        )

    @classmethod
    def from_json(cls, json_str: str) -> "Recipe":
        """Create recipe from JSON string"""
        return cls.from_dict(json.loads(json_str))

    @classmethod
    def load(cls, path: str) -> "Recipe":
        """Load recipe from JSON file"""
        with open(path, 'r', encoding='utf-8') as f:
            return cls.from_json(f.read())


class RecipeManager:
    """
    Manages a collection of recipes

    Handles loading recipes from directory, searching by name,
    and providing access to built-in recipes.
    """

    # Built-in recipes based on community research
    BUILTIN_RECIPES = {
        "classic_cuban_negative": Recipe(
            recipe_name="Classic_Cuban_Negative",
            base_emulation="Classic_Chrome",
            lut_path="assets/luts/fuji_classic_neg.cube",
            white_balance=WhiteBalanceSettings(kelvin=7000, red_shift=3, blue_shift=-4),
            saturation=1.2,
            tone_curve=ToneCurveSettings(highlight_tone=-1, shadow_tone=2),
            grain=GrainSettings(enabled=True, strength="strong", size="large"),
            description="Warm nostalgic look inspired by Classic Negative film simulation",
            source="community"
        ),
        "kodak_gold_200": Recipe(
            recipe_name="Kodak_Gold_200",
            base_emulation="Provia",
            lut_path="assets/luts/kodak_gold_200.cube",
            white_balance=WhiteBalanceSettings(kelvin=5800, red_shift=2, blue_shift=-2),
            saturation=1.15,
            tone_curve=ToneCurveSettings(highlight_tone=0, shadow_tone=1),
            grain=GrainSettings(enabled=True, strength="weak", size="small"),
            description="Classic consumer film with warm tones and moderate saturation",
            source="t3mujinpack"
        ),
        "kodak_royal_gold": Recipe(
            recipe_name="Kodak_Royal_Gold",
            base_emulation="Velvia",
            lut_path="assets/luts/kodak_royal_gold.cube",
            white_balance=WhiteBalanceSettings(kelvin=5500, red_shift=1, blue_shift=-1),
            saturation=1.25,
            tone_curve=ToneCurveSettings(highlight_tone=-1, shadow_tone=1),
            grain=GrainSettings(enabled=True, strength="weak_large", size="large"),
            description="High saturation consumer film with punchy colors",
            source="t3mujinpack"
        ),
        "fuji_pro_400h": Recipe(
            recipe_name="Fuji_Pro_400H",
            base_emulation="Astia",
            lut_path="assets/luts/fuji_pro_400h.cube",
            white_balance=WhiteBalanceSettings(kelvin=5400, red_shift=0, blue_shift=1),
            saturation=0.95,
            tone_curve=ToneCurveSettings(highlight_tone=-1, shadow_tone=0),
            grain=GrainSettings(enabled=True, strength="weak", size="small"),
            description="Professional portrait film with soft, pastel colors",
            source="t3mujinpack"
        ),
        "kodak_portra_400": Recipe(
            recipe_name="Kodak_Portra_400",
            base_emulation="Pro_Neg_Std",
            lut_path="assets/luts/kodak_portra_400.cube",
            white_balance=WhiteBalanceSettings(kelvin=5600, red_shift=1, blue_shift=0),
            saturation=0.92,
            tone_curve=ToneCurveSettings(highlight_tone=-1, shadow_tone=1),
            grain=GrainSettings(enabled=True, strength="weak", size="small"),
            description="Professional portrait film with natural skin tones",
            source="t3mujinpack"
        ),
        "classic_chrome_enhanced": Recipe(
            recipe_name="Classic_Chrome_Enhanced",
            base_emulation="Classic_Chrome",
            white_balance=WhiteBalanceSettings(kelvin=5500, red_shift=1, blue_shift=-1),
            saturation=0.88,
            tone_curve=ToneCurveSettings(highlight_tone=-1, shadow_tone=2, contrast=1.1),
            grain=GrainSettings(enabled=False),
            description="Enhanced Classic Chrome with lifted shadows",
            source="Fujifilm-Auto-Settings"
        ),
        "eterna_cinema": Recipe(
            recipe_name="Eterna_Cinema",
            base_emulation="Eterna",
            white_balance=WhiteBalanceSettings(kelvin=5200, red_shift=0, blue_shift=2),
            saturation=0.75,
            tone_curve=ToneCurveSettings(highlight_tone=-2, shadow_tone=3, contrast=0.85),
            grain=GrainSettings(enabled=False),
            description="Cinematic look with muted colors and flat contrast for grading",
            source="community"
        ),
        "acros_street": Recipe(
            recipe_name="Acros_Street",
            base_emulation="Acros",
            white_balance=WhiteBalanceSettings(kelvin=5500),
            saturation=0.0,  # Black and white
            tone_curve=ToneCurveSettings(highlight_tone=0, shadow_tone=1, contrast=1.15),
            grain=GrainSettings(enabled=True, strength="weak", size="small"),
            description="High contrast black and white for street photography",
            source="community"
        )
    }

    def __init__(self, recipes_dir: Optional[str] = None):
        """
        Initialize recipe manager

        Args:
            recipes_dir: Optional path to directory containing recipe JSON files
        """
        self.recipes: Dict[str, Recipe] = {}

        # Load built-in recipes
        self.recipes.update(self.BUILTIN_RECIPES)

        # Load custom recipes from directory
        if recipes_dir and os.path.isdir(recipes_dir):
            self.load_recipes_from_directory(recipes_dir)

    def load_recipes_from_directory(self, directory: str) -> int:
        """
        Load all recipe JSON files from a directory

        Args:
            directory: Path to recipes directory

        Returns:
            Number of recipes loaded
        """
        loaded = 0
        path = Path(directory)

        for json_file in path.glob("*.json"):
            try:
                recipe = Recipe.load(str(json_file))
                key = recipe.recipe_name.lower().replace(" ", "_")
                self.recipes[key] = recipe
                loaded += 1
                logger.debug(f"Loaded recipe: {recipe.recipe_name}")
            except Exception as e:
                logger.warning(f"Failed to load recipe {json_file}: {e}")

        logger.info(f"Loaded {loaded} recipes from {directory}")
        return loaded

    def get_recipe(self, name: str) -> Optional[Recipe]:
        """
        Get recipe by name (case-insensitive)

        Args:
            name: Recipe name or key

        Returns:
            Recipe if found, None otherwise
        """
        key = name.lower().replace(" ", "_").replace("-", "_")
        return self.recipes.get(key)

    def list_recipes(self) -> List[str]:
        """Get list of all available recipe names"""
        return sorted(self.recipes.keys())

    def search_recipes(self, query: str) -> List[Recipe]:
        """
        Search recipes by name or description

        Args:
            query: Search query (case-insensitive)

        Returns:
            List of matching recipes
        """
        query_lower = query.lower()
        results = []

        for recipe in self.recipes.values():
            if (query_lower in recipe.recipe_name.lower() or
                query_lower in recipe.description.lower() or
                query_lower in recipe.base_emulation.lower()):
                results.append(recipe)

        return results

    def add_recipe(self, recipe: Recipe) -> None:
        """Add a recipe to the manager"""
        key = recipe.recipe_name.lower().replace(" ", "_")
        self.recipes[key] = recipe

    def remove_recipe(self, name: str) -> bool:
        """Remove a recipe by name"""
        key = name.lower().replace(" ", "_")
        if key in self.recipes:
            del self.recipes[key]
            return True
        return False


def parse_dtstyle(dtstyle_path: str) -> Optional[Recipe]:
    """
    Parse a Darktable .dtstyle file and extract recipe parameters

    Note: This is a simplified parser. Full .dtstyle parsing requires
    understanding Darktable's internal module format.

    Args:
        dtstyle_path: Path to .dtstyle XML file

    Returns:
        Recipe extracted from .dtstyle, or None if parsing fails
    """
    try:
        import xml.etree.ElementTree as ET

        tree = ET.parse(dtstyle_path)
        root = tree.getroot()

        name = root.get("name", Path(dtstyle_path).stem)
        description = root.get("description", "")

        # Create base recipe
        recipe = Recipe(
            recipe_name=name,
            description=description,
            source="dtstyle.net"
        )

        # Parse style plugins (simplified)
        for plugin in root.findall(".//plugin"):
            plugin_name = plugin.get("name", "")

            # Extract relevant parameters based on plugin type
            if "colorbalance" in plugin_name.lower():
                # Color balance module
                pass
            elif "tonecurve" in plugin_name.lower():
                # Tone curve module
                pass
            elif "filmicrgb" in plugin_name.lower():
                # Filmic RGB (similar to sigmoid tone mapping)
                pass

        return recipe

    except Exception as e:
        logger.error(f"Failed to parse .dtstyle file: {e}")
        return None
