# Test arena for tools/t2map.py: a deck over the void and a raised platform across a gap, a jump pad each way.
NAME = 'arena1'
TITLE = 'T2B Arena Test'
LEVEL_ID = 777
GRID = 128          # cell size
VOID = -1536        # the deadly floor under everything
THICK = 96          # platform slab thickness, as drawn
TILE = 256          # texture repeat
DRAW_DISTANCE = 8000
FOG = (8192.0, 1024.0, 1024.0, 512.0)
AMBIENCE = '0.400000 0.400000 0.400000'

# Vertex lights: position, colour.
LIGHTS = [(0.0, 0.0, 1024.0, '1.000000 0.960000 0.880000'), (0.0, 1024.0, 1024.0, '0.800000 0.900000 1.000000')]

# Cells (x0, y0, x1, y1) in grid units, end exclusive; top height; material.
PLATFORMS = [
    (-4, -4, 4, 4, 0, 'stone'),
    (-2, 6, 2, 10, 256, 'stone'),
]

# Jump pads: cell, landing point, arc height above the straight line, flight time (x15 timer units).
PADS = [
    (0, 3, (0.0, 1024.0, 256.0), 256.0, 1),
    (0, 6, (0.0, -256.0, 0.0), 192.0, 1),
]

SPAWNS = [(-384, -384, 45), (384, -384, 135), (384, 384, 225), (-384, 384, 315)]

# Generator type (defs/actors/generatorPickups.txt), item spawned, position.
PICKUPS = [
    (50006, 'kActor_Item_WpnFireStorm', 0.0, 1088.0),
    (50014, 'kActor_Item_AmmoShells', -320.0, 0.0),
    (50014, 'kActor_Item_AmmoShells', 320.0, 0.0),
]

# Material name -> the game's own texture.
MATERIALS = {
    'stone': 'textures/walfuk1.png',
    'side': 'textures/rune06.png',
    'under': 'textures/rune06.png',
    'pad': 'textures/7-trib.png',
}
