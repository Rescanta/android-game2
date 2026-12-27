"""Unreal Editor Python (headless, tools/bake-light.sh --materials): the room materials' torch-lit versions ("_Baked"), without
rebuilding all other content."""
import os
import sys

import unreal

unreal.lake_import_only = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import build_content as bc

try:
	bc.baked_materials()
	unreal.log("[import_baked_light] DONE")
finally:
	unreal.SystemLibrary.quit_editor()
