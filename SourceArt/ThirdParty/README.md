# Third-party art

## quaternius/ — Stylized Nature MegaKit by Quaternius
- Source: https://quaternius.com/packs/stylizednaturemegakit.html (downloaded via https://poly.pizza/bundle/Stylized-Nature-MegaKit-T34GZFA0fm)
- License: CC0 1.0 (public domain). Credit is not required; thanks, Quaternius.
- Used: 5 common trees (`Tree_*`), 5 pines (`Pine_*`), 5 twisted trees (`TwistedTree_*`, leaves recoloured).
- `tools/art/thirdparty_trees.py` turns them into lighter game meshes (512 px textures, no normal maps,
  automatic LODs on import).

## unity_vfx/ — "Flame03" by Unity Labs Paris (Thomas Iché)
- Source: https://unity.com/blog/engine-platform/free-vfx-image-sequences-flipbooks
- License: CC0 (stated on that page). Credit is not required; thanks, Unity Labs.
- Used: 40 of the 480 frames, put into one sheet. `tools/art/flame_texture.py` makes the fire breathers' looping flame from it.
