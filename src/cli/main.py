#!/usr/bin/env python3
"""
FujiCore-CLI - Command Line Interface

High-performance RAW processor for Fujifilm X-Trans III sensor cameras.
Injects modern film simulations (Classic Negative, etc.) into X-T20 RAW files.

Usage:
    fujicore --src ~/photos/raw --recipe cuban_neg --grain high --out ~/exports

Examples:
    # Process single file
    fujicore process image.RAF --recipe kodak_gold_200

    # Batch process directory
    fujicore process ~/photos --recipe classic_cuban_negative --out ~/exports

    # List available recipes
    fujicore recipes list

    # Show recipe details
    fujicore recipes show classic_cuban_negative

    # Export recipe to JSON
    fujicore recipes export classic_cuban_negative -o my_recipe.json
"""

import argparse
import sys
import os
import logging
from pathlib import Path
from typing import Optional, List

from . import __version__
from .recipe import Recipe, RecipeManager
from .processor import RAWProcessor, ProcessingOptions, ProcessingResult
from .metadata import MetadataManager, format_metadata_summary


# Configure logging
def setup_logging(verbose: bool = False, quiet: bool = False):
    """Configure logging based on verbosity settings"""
    if quiet:
        level = logging.ERROR
    elif verbose:
        level = logging.DEBUG
    else:
        level = logging.INFO

    logging.basicConfig(
        level=level,
        format="%(message)s" if level == logging.INFO else "%(levelname)s: %(message)s"
    )


logger = logging.getLogger(__name__)


def create_parser() -> argparse.ArgumentParser:
    """Create argument parser"""
    parser = argparse.ArgumentParser(
        prog="fujicore",
        description="FujiCore-CLI - High-performance RAW processor for Fujifilm cameras",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        epilog="""
Examples:
  fujicore --src photo.RAF --recipe kodak_gold_200 --out processed.tiff
  fujicore --src ~/photos --recipe classic_cuban_negative --grain strong --out ~/exports
  fujicore recipes list
  fujicore recipes show kodak_portra_400
        """
    )

    parser.add_argument(
        "--version", "-V",
        action="version",
        version=f"FujiCore-CLI {__version__}"
    )

    parser.add_argument(
        "-v", "--verbose",
        action="store_true",
        help="Enable verbose output"
    )

    parser.add_argument(
        "-q", "--quiet",
        action="store_true",
        help="Suppress non-error output"
    )

    # Main processing arguments (shorthand mode)
    parser.add_argument(
        "--src",
        metavar="PATH",
        help="Source RAW file or directory"
    )

    parser.add_argument(
        "--recipe", "-r",
        metavar="NAME",
        help="Recipe name to apply"
    )

    parser.add_argument(
        "--out", "-o",
        metavar="PATH",
        help="Output file or directory"
    )

    parser.add_argument(
        "--grain",
        choices=["off", "weak", "weak_large", "strong", "strong_large"],
        default=None,
        help="Override grain setting"
    )

    parser.add_argument(
        "--format", "-f",
        choices=["tiff", "jpeg"],
        default="tiff",
        help="Output format (default: tiff)"
    )

    parser.add_argument(
        "--bits",
        type=int,
        choices=[8, 16],
        default=16,
        help="Bits per sample for TIFF (default: 16)"
    )

    parser.add_argument(
        "--quality",
        type=int,
        default=95,
        metavar="1-100",
        help="JPEG quality (default: 95)"
    )

    parser.add_argument(
        "--parallel", "-j",
        type=int,
        default=None,
        metavar="N",
        help="Number of parallel workers (default: CPU count)"
    )

    parser.add_argument(
        "--overwrite",
        action="store_true",
        help="Overwrite existing output files"
    )

    parser.add_argument(
        "--no-metadata",
        action="store_true",
        help="Don't preserve original metadata"
    )

    parser.add_argument(
        "--recipes-dir",
        metavar="PATH",
        help="Directory containing custom recipe JSON files"
    )

    # Subcommands
    subparsers = parser.add_subparsers(dest="command", help="Commands")

    # Process command
    process_parser = subparsers.add_parser(
        "process",
        help="Process RAW files"
    )
    process_parser.add_argument(
        "input",
        nargs="+",
        help="Input RAW file(s) or directory"
    )
    process_parser.add_argument(
        "--recipe", "-r",
        required=True,
        help="Recipe name to apply"
    )
    process_parser.add_argument(
        "--out", "-o",
        help="Output file or directory"
    )

    # Recipes command
    recipes_parser = subparsers.add_parser(
        "recipes",
        help="Manage recipes"
    )
    recipes_sub = recipes_parser.add_subparsers(dest="recipes_command")

    # recipes list
    recipes_sub.add_parser("list", help="List available recipes")

    # recipes show
    show_parser = recipes_sub.add_parser("show", help="Show recipe details")
    show_parser.add_argument("name", help="Recipe name")

    # recipes export
    export_parser = recipes_sub.add_parser("export", help="Export recipe to JSON")
    export_parser.add_argument("name", help="Recipe name")
    export_parser.add_argument("-o", "--output", required=True, help="Output file path")

    # Info command
    info_parser = subparsers.add_parser(
        "info",
        help="Show information about a RAW file"
    )
    info_parser.add_argument("file", help="RAW file path")

    return parser


def print_progress(filename: str, stage: str, progress: float):
    """Print processing progress"""
    bar_width = 30
    filled = int(bar_width * progress)
    bar = "█" * filled + "░" * (bar_width - filled)
    print(f"\r{filename}: [{bar}] {stage}", end="", flush=True)
    if progress >= 1.0:
        print()


def cmd_process(args, recipe_manager: RecipeManager) -> int:
    """Handle process command"""
    # Get recipe
    recipe_name = args.recipe
    recipe = recipe_manager.get_recipe(recipe_name)

    if recipe is None:
        logger.error(f"Recipe not found: {recipe_name}")
        logger.info(f"Available recipes: {', '.join(recipe_manager.list_recipes())}")
        return 1

    # Override grain if specified
    if hasattr(args, 'grain') and args.grain:
        if args.grain == "off":
            recipe.grain.enabled = False
        else:
            recipe.grain.enabled = True
            recipe.grain.strength = args.grain

    # Create processor
    processor = RAWProcessor(recipe)

    if not args.quiet:
        processor.set_progress_callback(print_progress)

    # Processing options
    options = ProcessingOptions(
        output_format=getattr(args, 'format', 'tiff'),
        output_bits=getattr(args, 'bits', 16),
        jpeg_quality=getattr(args, 'quality', 95),
        preserve_metadata=not getattr(args, 'no_metadata', False),
        overwrite=getattr(args, 'overwrite', False)
    )

    # Collect input files
    input_files = []
    inputs = args.input if hasattr(args, 'input') else [args.src]

    for input_path in inputs:
        path = Path(input_path)
        if path.is_file():
            input_files.append(str(path))
        elif path.is_dir():
            input_files.extend(processor.find_raw_files(str(path)))
        else:
            logger.error(f"Input not found: {input_path}")
            return 1

    if not input_files:
        logger.error("No RAW files found")
        return 1

    logger.info(f"Processing {len(input_files)} file(s) with recipe '{recipe.recipe_name}'")

    # Determine output
    output_path = getattr(args, 'out', None)
    output_dir = None

    if output_path:
        output_path_obj = Path(output_path)
        if len(input_files) > 1 or output_path_obj.is_dir():
            output_dir = str(output_path_obj)
            os.makedirs(output_dir, exist_ok=True)

    # Process files
    results: List[ProcessingResult] = []

    if len(input_files) == 1:
        # Single file
        result = processor.process_file(
            input_files[0],
            output_path,
            options
        )
        results.append(result)
    else:
        # Batch processing
        workers = getattr(args, 'parallel', None)
        results = processor.process_batch(
            input_files,
            output_dir,
            options,
            max_workers=workers
        )

    # Report results
    success_count = sum(1 for r in results if r.success)
    fail_count = len(results) - success_count

    if not args.quiet:
        print()
        logger.info(f"Processed: {success_count} succeeded, {fail_count} failed")

        for result in results:
            if result.success:
                logger.debug(f"  OK: {result.input_path} -> {result.output_path}")
            else:
                logger.error(f"  FAIL: {result.input_path}: {result.error_message}")

    # Preserve metadata if requested
    if options.preserve_metadata:
        metadata_mgr = MetadataManager()
        if metadata_mgr.available:
            for result in results:
                if result.success:
                    metadata_mgr.copy_metadata(result.input_path, result.output_path)
                    metadata_mgr.write_processing_info(
                        result.output_path,
                        recipe.recipe_name
                    )

    return 0 if fail_count == 0 else 1


def cmd_recipes_list(recipe_manager: RecipeManager) -> int:
    """List available recipes"""
    recipes = recipe_manager.list_recipes()

    print("Available recipes:")
    print()

    for name in recipes:
        recipe = recipe_manager.get_recipe(name)
        if recipe:
            desc = recipe.description[:50] + "..." if len(recipe.description) > 50 else recipe.description
            print(f"  {name:30} {desc}")

    print()
    print(f"Total: {len(recipes)} recipes")
    return 0


def cmd_recipes_show(recipe_manager: RecipeManager, name: str) -> int:
    """Show recipe details"""
    recipe = recipe_manager.get_recipe(name)

    if recipe is None:
        logger.error(f"Recipe not found: {name}")
        return 1

    print(f"Recipe: {recipe.recipe_name}")
    print(f"Base Emulation: {recipe.base_emulation}")
    print()

    if recipe.description:
        print(f"Description: {recipe.description}")
        print()

    print("Settings:")
    print(f"  White Balance: {recipe.white_balance.kelvin}K")
    print(f"    Red shift: {recipe.white_balance.red_shift:+d}")
    print(f"    Blue shift: {recipe.white_balance.blue_shift:+d}")
    print(f"  Saturation: {recipe.saturation:.2f}")
    print(f"  Highlight Tone: {recipe.tone_curve.highlight_tone:+d}")
    print(f"  Shadow Tone: {recipe.tone_curve.shadow_tone:+d}")
    print()

    print("Grain:")
    if recipe.grain.enabled:
        print(f"  Strength: {recipe.grain.strength}")
        print(f"  Size: {recipe.grain.size}")
    else:
        print("  Disabled")

    if recipe.lut_path:
        print()
        print(f"LUT: {recipe.lut_path}")

    if recipe.source:
        print()
        print(f"Source: {recipe.source}")

    return 0


def cmd_recipes_export(recipe_manager: RecipeManager, name: str, output: str) -> int:
    """Export recipe to JSON"""
    recipe = recipe_manager.get_recipe(name)

    if recipe is None:
        logger.error(f"Recipe not found: {name}")
        return 1

    recipe.save(output)
    logger.info(f"Recipe exported to {output}")
    return 0


def cmd_info(file_path: str) -> int:
    """Show information about a RAW file"""
    if not os.path.exists(file_path):
        logger.error(f"File not found: {file_path}")
        return 1

    metadata_mgr = MetadataManager()

    if not metadata_mgr.available:
        logger.error("exiftool not available")
        return 1

    # Get shooting data
    metadata = metadata_mgr.extract_shooting_data(file_path)

    if metadata:
        print(format_metadata_summary(metadata))
        print()

        # Check if X-Trans
        if metadata_mgr.is_fujifilm_xtrans(file_path):
            print("Sensor: X-Trans (supported)")
        else:
            print("Sensor: Bayer/Other")

    else:
        logger.error("Could not extract metadata")
        return 1

    return 0


def main():
    """Main entry point"""
    parser = create_parser()
    args = parser.parse_args()

    # Setup logging
    setup_logging(
        verbose=getattr(args, 'verbose', False),
        quiet=getattr(args, 'quiet', False)
    )

    # Initialize recipe manager
    recipes_dir = getattr(args, 'recipes_dir', None)
    recipe_manager = RecipeManager(recipes_dir)

    # Handle shorthand mode (--src --recipe --out)
    if args.src and args.recipe:
        # Convert to process command format
        args.input = [args.src]
        args.command = "process"
        return cmd_process(args, recipe_manager)

    # Handle subcommands
    if args.command == "process":
        return cmd_process(args, recipe_manager)

    elif args.command == "recipes":
        if args.recipes_command == "list":
            return cmd_recipes_list(recipe_manager)
        elif args.recipes_command == "show":
            return cmd_recipes_show(recipe_manager, args.name)
        elif args.recipes_command == "export":
            return cmd_recipes_export(recipe_manager, args.name, args.output)
        else:
            parser.print_help()
            return 1

    elif args.command == "info":
        return cmd_info(args.file)

    else:
        parser.print_help()
        return 0


if __name__ == "__main__":
    sys.exit(main())
