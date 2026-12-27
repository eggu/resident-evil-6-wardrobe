"""Named splits of RE6 color maps that hold several garments, and readable names for whole maps.

The garments were told apart on renders of the models colored by material and on the maps with each mesh group's
UV triangles drawn over them (tools/re6_parts.py review). A split lists its members in order; every LOD0 triangle that
draws on the map goes to the first member whose select(key, height) takes it, key = (model, material, mesh id) and
height the triangle's mean model height (feet at 0, head near 150); one made by on_map gets the triangle's middle on the map
instead of both. 'group' puts the members under a group row (the
texture's old whole-map name, so 0.2.0 colors keep working); a member given as (name, select, group) sits in that
group instead (the skin parts go in "skin", which the panel shows only for the game's own costume).
A member whose select is SKIN_SPOT takes the skin painted on a garment instead of triangles: the bare foot seen
through a shoe's opening (re6_parts.skin_spot finds it by color).
"""


def material(*ms):
    return lambda k, y: k[1] in ms


def model(*names):
    return lambda k, y: k[0] in names


def mesh_id(*ids):
    return lambda k, y: k[2] in ids


def below(h):
    return lambda k, y: y < h


def on_map(*boxes):
    """Those with their middle in one of these boxes of the map: (left, top, right, bottom), 0 to 1."""
    def select(u, v):
        return any(a <= u < c and b <= v < d for a, b, c, d in boxes)
    select.by_place = True
    return select


def rest(k, y):
    return True


SKIN = 'skin'
SKIN_SPOT = 'skin spot'
SHOE_OPENING = {'members': [('arms', SKIN_SPOT, SKIN), ('accessories', rest)]}  # "arms": the map of her legs and feet too
EYE_PATCH = {'members': [('eye patch', on_map((0.335, 0.93, 1, 1), (0.42, 0.09, 0.75, 0.249))), ('hat', rest)]}
CURATED = {
    # Helena, USA: the body map holds her skin (arms, chest, hands), the pouches on her hips with her shoes, and her trousers
    ('Helena', 'Usa', 'pl0100_00body_BM'): {'group': 'body', 'members': [
        ('pouches and shoes', material(1)), ('trousers', material(3)), ('body skin', rest, SKIN)]},
    ('Helena', 'Debola', 'pl0100_00body_BM'): {'group': 'body', 'members': [
        ('pouches and shoes', material(1)), ('trousers', material(3)), ('body skin', rest, SKIN)]},
    ('Helena', 'Usa', 'pl0100_25_acs_BM'): {'group': 'accessories', 'members': [
        ('necklace', material(0)), ('arm bands', rest)]},
    ('Helena', 'Debola', 'pl0100_25_acs_BM'): {'group': 'accessories', 'members': [
        ('necklace', material(0)), ('arm bands', rest)]},
    # Helena, China: the jacket map also holds her belts; the gear map her harness and (hand models) gloves
    ('Helena', 'Asia', 'pl0110_20_jacket_BM'): {'group': 'jacket', 'members': [('jacket body', material(4)), ('belts', rest)]},
    ('Helena', 'Asia', 'pl0110_22_prop_BM'): {'group': 'gear', 'members': [
        ('gloves', model('pl0111', 'pl0112')), ('harness', material(1)), ('holsters and pouches', rest)]},
    # Sherry, Europe and Snow: the jacket map holds the belt and the sleeve bands too
    ('Sherry', 'Europe', 'pl0500_20_jacket_BM'): {'group': 'jacket', 'members': [('belt and cuffs', material(7)), ('jacket body', rest)]},
    # Sherry, China: the holster map holds her belt, gun and holster
    ('Sherry', 'Asia', 'pl0520_30Holster_BM'): {'group': 'holster', 'members': [
        ('gun', mesh_id(5)), ('holster and straps', mesh_id(6)), ('belt and pouch', rest)]},
    # Sherry, Extra 1 and 2: shoes and socks, harness and holster
    ('Sherry', 'Omake00', 'pl0590_00shoes_BM'): {'group': 'shoes', 'members': [('socks', material(5)), ('shoe', rest)]},
    ('Sherry', 'Omake01', 'pl0570_00shoes_BM'): {'group': 'shoes', 'members': [('socks', material(5)), ('shoe', rest)]},
    # Sherry, Extra 1 and 2, and Helena's: what they have on the head is on the map of their holster and belts
    ('Sherry', 'Omake00', 'pl0590_00Holster_BM'): {'members': [('headband', model('pl0593')), ('holster', rest)]},
    ('Sherry', 'Omake01', 'pl0590_00Holster_BM'): {'members': [('headband', model('pl0573')), ('holster', rest)]},
    ('Helena', 'Omake00', 'pl0190_24_prop_BM'): {'members': [('cap', model('pl0193')), ('gear', rest)]},
    ('Helena', 'Omake01', 'pl0170_24_prop_BM'): {'members': [('cap', model('pl0173')), ('gear', rest)]},
    # Leon, Extra 1 and 2: the eye patch and the two ends of its band are on the hat's map, with the hat's material
    ('Leon', 'Omake00', 'pl0070_00hat_BM'): EYE_PATCH, ('Leon', 'Omake00', 'pl0090_00hat_BM'): EYE_PATCH, ('Leon', 'Omake01', 'pl0070_00hat_BM'): EYE_PATCH,
    # Ada, China: the shirt map holds her neckline's skin; the trousers map her boots
    ('Ada', 'A', 'pl0600_04shirt_BM'): {'group': 'shirt', 'members': [('neckline', material(3), SKIN), ('blouse', rest)]},
    ('Ada', 'A', 'pl0600_05pants_BM'): {'group': 'pants', 'members': [('boots', material(5)), ('trousers', rest)]},
    # Ada, Extra 1 and 2: the opening over her instep is painted on the shoe, with no foot under it
    ('Ada', 'Omake00', 'pl0690_17_komono_BM'): SHOE_OPENING,
    ('Ada', 'Omake01', 'pl0690_17_komono_BM'): SHOE_OPENING,
    # Leon, China: the glove models draw the skin in the gloves' opening from the leather map
    ('Leon', 'Asia', 'pl0010_22_leather_BM'): {'members': [
        ('hands', lambda k, y: k[:2] in (('pl0011', 2), ('pl0012', 0)), SKIN), ('leather', rest)]},
    # Piers, China and mutated, Chris, China: the forearms on the shirt's and the body's map
    ('Piers', 'Asia', 'pl0300_01shirts_BM'): {'members': [('arms', material(6), SKIN), ('shirts', rest)]},
    ('Piers', 'Canon', 'pl0330_01shirts_BM'): {'members': [('arms', material(2), SKIN), ('shirts', rest)]},
    ('Chris', 'Asia', 'pl0200_01Body_BM'): {'members': [('arms', material(2), SKIN), ('body', rest)]},
}

# Hand and arm maps that are garments: out of the skin group. The part keeps its name (its saved colors), but for the
# mutated Piers, whose other hand is bare and has it.
GARMENTS = {
    ('Chris', 'Asia', 'hand'): 'hands', ('Piers', 'Asia', 'hand'): 'hands', ('Ada', 'A', 'hand'): 'hands',  # gloves
    ('Piers', 'Canon', 'pl0330_06Hand_BM'): 'gloves',
    ('Piers', 'Omake00', 'arm'): 'arms', ('Piers', 'Omake01', 'arm'): 'arms',  # the racing suit's sleeves
}

# Whole maps: part key -> (group, name). Keys not listed are named after the map ("dress under").
GROUPS = {
    'face': (SKIN, 'face'), 'skin': (SKIN, 'body skin'), 'hand': (SKIN, 'hands'), 'arm': (SKIN, 'arms'), 'leg': (SKIN, 'legs'),
    'acs': (None, 'accessories'), 'prop': (None, 'gear'), 'komono': (None, 'accessories'), 'globe': (None, 'gloves'),
    'shats': (None, 'shirt'), 'eqipment': (None, 'equipment'), 'botom': (None, 'bottom'), 'hige': (None, 'beard'),
    'sode': (None, 'sleeves'), 'sord': (None, 'sword'), 'hairtest': (None, 'hair'), 'eyes': (None, 'eyes'),
    'glass': ('sunglasses', 'glass'), 'glassblend': ('sunglasses', 'glassblend'), 'eyecov': (None, 'eye shine'), 'bodytols': (None, 'bodysuit'), 'oldbody': (None, 'old bodysuit'),
}
