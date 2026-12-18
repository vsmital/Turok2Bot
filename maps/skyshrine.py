# Sky Shrine: an original arena for tools/t2map.py. A plaza over the void, four corner towers reached by
# jump pads, two long bridges joining the towers in pairs; falling off anywhere is death.
NAME = 'skyshrine'
TITLE = 'T2B Sky Shrine'
LEVEL_ID = 778
GRID = 128
VOID = -2048
THICK = 160
TILE = 256
DRAW_DISTANCE = 10000
FOG = (12288.0, 1024.0, 1024.0, 512.0)
AMBIENCE = '0.350000 0.350000 0.380000'

LIGHTS = [
    (0.0, 0.0, 1024.0, '1.000000 0.950000 0.850000'),
    (1280.0, 1280.0, 1408.0, '0.850000 0.900000 1.000000'),
    (-1280.0, 1280.0, 1408.0, '0.850000 0.900000 1.000000'),
    (1280.0, -1280.0, 1408.0, '0.850000 0.900000 1.000000'),
    (-1280.0, -1280.0, 1408.0, '0.850000 0.900000 1.000000'),
]

T = 384  # tower and bridge height
PLATFORMS = [
    (-5, -5, 5, 5, 0, 'plaza'),
    (8, 8, 12, 12, T, 'tower'),
    (-12, 8, -8, 12, T, 'tower'),
    (8, -12, 12, -8, T, 'tower'),
    (-12, -12, -8, -8, T, 'tower'),
    (-8, 10, 8, 12, T, 'bridge'),
    (-8, -12, 8, -10, T, 'bridge'),
]

# Plaza corners send to the towers; each tower's inner corner sends back to the plaza centre.
PADS = [
    (4, 4, (1280.0, 1280.0, T), 384.0, 1),
    (-5, 4, (-1280.0, 1280.0, T), 384.0, 1),
    (4, -5, (1280.0, -1280.0, T), 384.0, 1),
    (-5, -5, (-1280.0, -1280.0, T), 384.0, 1),
    (8, 8, (192.0, 192.0, 0.0), 192.0, 1),
    (-9, 8, (-192.0, 192.0, 0.0), 192.0, 1),
    (8, -9, (192.0, -192.0, 0.0), 192.0, 1),
    (-9, -9, (-192.0, -192.0, 0.0), 192.0, 1),
]

SPAWNS = [
    (-384, 0, 0), (384, 0, 180), (0, -384, 90), (0, 384, 270),
    (1344, 1344, 225), (-1344, 1344, 315), (1344, -1344, 135), (-1344, -1344, 45),
    (0, 1344, 0), (0, -1344, 180),
]

PICKUPS = [
    (50006, 'kActor_Item_WpnFireStorm', 1408.0, 1408.0),
    (50009, 'kActor_Item_WpnMissileLauncher', -1408.0, -1408.0),
    (50005, 'kActor_Item_WpnPlasmaRifle', -1408.0, 1408.0),
    (50004, 'kActor_Item_WpnScatter', 1408.0, -1408.0),
    (50003, 'kActor_Item_WpnShotgun', 0.0, 0.0),
    (50014, 'kActor_Item_AmmoShells', -448.0, 448.0),
    (50014, 'kActor_Item_AmmoShells', 448.0, -448.0),
    (50016, 'kActor_Item_AmmoPlasma', -1408.0, 1152.0),
    (50019, 'kActor_Item_AmmoMissiles', -1152.0, -1408.0),
    (50023, 'kActor_Item_Health10', 0.0, 1344.0),
    (50023, 'kActor_Item_Health10', 0.0, -1344.0),
    (50024, 'kActor_Item_HealthFull', 448.0, 448.0),
]

MATERIALS = {
    'plaza': 'textures/walfuk1.png',
    'tower': 'textures/florp1.png',
    'bridge': 'textures/tribase1.png',
    'side': 'textures/rune06.png',
    'under': 'textures/rune06.png',
    'pad': 'textures/7-trib.png',
}
