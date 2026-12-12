"""Add deterministic roster bodies to DPLC.esp using the local Fallout4.esm."""

import argparse
from pathlib import Path
import struct
import zlib

from interior_anchors import subs


# Match SoldierAppearanceRows in plugin/src/papyrus_war.cpp.
FIRST_LOCAL_FORM = 0xE000
FACE_FORMS = (0x1BF0AE, 0x1BF0AB, *range(0x1BF0AF, 0x1BF0B4), *range(0x24A032, 0x24A038),
              *range(0x1BF0AC, 0x1BF0AE), *range(0x24A02F, 0x24A032))
FEMALE_FORMS = {*range(0x1BF0AB, 0x1BF0AE), *range(0x24A02F, 0x24A032)}
FACE_RECORDS = tuple((form, FIRST_LOCAL_FORM + i, form in FEMALE_FORMS) for i, form in enumerate(FACE_FORMS))
# WATM overrides EncMinutemen01Template under its Fallout4.esm ID: the bodies take their level
# from it.
STATS_TEMPLATE = 0x001BF0B7
# Each body has an outfit record of its own (RosterOutfitOf in papyrus_war.cpp): the DLL writes the
# soldier's clothes into it before he is placed, so the game dresses him in them by itself. As
# shipped it lists the game's Minutemen hats and clothes, which WATM overrides under the same IDs.
OUTFIT_OFFSET = 0x20
OUTFIT_ITEMS = (0x0012A220, 0x001BF0CD)
# What he carries, as on WATM's EncMinutemen01Template: pockets, stimpack, caps, scrounger,
# grenades and the Minutemen weapons. All are the game's own leveled lists, so WATM's weapons come
# through its override of LL_Minutemen_Weapons_Random.
WEAPONS = 0x001BF0BA
CARRIED = (0x0002332A, 0x0004E351, 0x000585A6, 0x001081B9, 0x0011003C, WEAPONS)
USE_TRAITS = 1 << 0
USE_STATS = 1 << 1
USE_INVENTORY = 1 << 8
ESSENTIAL = 0x2
PROTECTED = 0x800


def read_records(path, signatures):
    data = path.read_bytes()

    def read_group(start, end):
        pos = start
        while pos < end:
            sig, size, flags, fid, _, version, _ = struct.unpack_from("<4sIIIIHH", data, pos)
            if sig == b"GRUP":
                group_label = data[pos + 8:pos + 12]
                group_type = struct.unpack_from("<I", data, pos + 12)[0]
                if group_type or group_label in signatures:
                    yield from read_group(pos + 24, pos + size)
                pos += size
                continue
            if sig in signatures:
                body = data[pos + 24:pos + size + 24]
                if flags & 0x40000:
                    body = zlib.decompress(body[4:])
                yield sig, fid, version, list(subs(body))
            pos += 24 + size

    return read_group(0, len(data))


def subrecord(tag, data):
    return struct.pack("<4sH", tag, len(data)) + data


def record(tag, fid, version, data):
    return struct.pack("<4sIIIIHH", tag, len(data), 0, fid, 0, version, 0) + data


def new_soldier(source, local_id, female):
    _, fid, version, fields = source
    chunks = []
    placed = set()
    for tag, data in fields:
        if tag in (b"CNTO", b"COED", b"SOFT"):
            continue
        if tag == b"COCT":
            data = struct.pack("<I", len(CARRIED))
            placed.add(tag)
        elif tag == b"DOFT":
            data = struct.pack("<I", 0x01000000 | (local_id + OUTFIT_OFFSET))
            placed.add(tag)
        if tag in (b"TPLT", b"TPTA", b"VMAD"):
            raise ValueError(f"Unexpected template or scripts on vanilla face {fid:08X}")
        if tag == b"EDID":
            data = face_editor_id(fid)
        elif tag == b"FULL":
            data = b"Minuteman\0"  # original FULL is a localized string ID
        elif tag == b"ACBS":
            data = bytearray(data)
            flags = struct.unpack_from("<I", data)[0]
            if bool(flags & 1) != female or struct.unpack_from("<H", data, 14)[0] != 0:
                raise ValueError(f"Unexpected ACBS on vanilla face {fid:08X}")
            # Stats (the level) from the Minutemen template: the clothes and the weapons are
            # picked by level, and the face NPCs stay at level 2 (only clothes, never armour).
            struct.pack_into("<H", data, 14, USE_TRAITS | USE_STATS)
            # The game's face NPCs are protected; a soldier's body has to die when he is shot.
            struct.pack_into("<I", data, 0, flags & ~(ESSENTIAL | PROTECTED))
        elif tag == b"RNAM":
            # The exact face template carries the original NPC's face geometry.
            chunks.append(subrecord(b"TPLT", struct.pack("<I", fid)))
            templates = [0] * 13
            templates[0] = fid
            templates[1] = STATS_TEMPLATE
            chunks.append(subrecord(b"TPTA", struct.pack("<13I", *templates)))
        chunks.append(subrecord(tag, data))
        if tag == b"COCT":
            chunks.extend(subrecord(b"CNTO", struct.pack("<Ii", form, 1)) for form in CARRIED)
    if placed != {b"COCT", b"DOFT"}:
        raise ValueError(f"No inventory or outfit on vanilla face {fid:08X}")
    return record(b"NPC_", 0x01000000 | local_id, version, b"".join(chunks))


def new_outfit(source, local_id, version):
    return record(b"OTFT", 0x01000000 | local_id, version,
                  subrecord(b"EDID", outfit_editor_id(source))
                  + subrecord(b"INAM", struct.pack(f"<{len(OUTFIT_ITEMS)}I", *OUTFIT_ITEMS)))


def face_editor_id(source):
    return f"DPLC_RosterFace_{source:08X}\0".encode("ascii")


def outfit_editor_id(source):
    return f"DPLC_RosterOutfit_{source:08X}\0".encode("ascii")


def add_faces(plugin, faces):
    data = plugin.read_bytes()
    header_end = 24 + struct.unpack_from("<I", data, 4)[0]
    header = list(subs(data[24:header_end]))
    if (data[:4] != b"TES4" or struct.unpack_from("<I", data, 8)[0] & 0x280
            or [payload for tag, payload in header if tag == b"MAST"] != [b"Fallout4.esm\0"]
            or header[0][0] != b"HEDR" or len(header[0][1]) != 12):
        raise ValueError("Expected the unlocalized DPLC.esp with Fallout4.esm as its sole master")

    existing = {fid: dict(fields).get(b"EDID") for _, fid, _, fields in read_records(plugin, {b"NPC_", b"OTFT"})}
    wanted = {0x01000000 | local: face_editor_id(source) for source, local, _ in FACE_RECORDS}
    wanted.update({0x01000000 | (local + OUTFIT_OFFSET): outfit_editor_id(source) for source, local, _ in FACE_RECORDS})
    for form, editor_id in wanted.items():
        if form in existing and existing[form] != editor_id:
            raise ValueError(f"Roster FormID is already in use: {form:08X}")

    top = bytearray(data[:header_end])
    count, next_id = struct.unpack_from("<II", top, 34)
    struct.pack_into("<II", top, 34, count + len(wanted.keys() - existing.keys()),
                     max(next_id, FIRST_LOCAL_FORM + OUTFIT_OFFSET + len(FACE_RECORDS)))
    added = {
        b"NPC_": b"".join(new_soldier(faces[fid], local, female) for fid, local, female in FACE_RECORDS),
        b"OTFT": b"".join(new_outfit(fid, local + OUTFIT_OFFSET, faces[fid][2]) for fid, local, _ in FACE_RECORDS),
    }
    pos = header_end
    found = set()
    while pos < len(data):
        sig, size, label = struct.unpack_from("<4sI4s", data, pos)
        end = pos + size
        if sig != b"GRUP" or size < 24 or end > len(data):
            raise ValueError("Invalid top-level group")
        if label in added:
            if label in found:
                raise ValueError(f"Multiple {label.decode()} groups")
            found.add(label)
            base = bytearray()
            child = pos + 24
            while child < end:
                kind, length, _, fid = struct.unpack_from("<4sIII", data, child)
                child_end = child + 24 + length
                if kind != label or child_end > end:
                    raise ValueError(f"Unexpected {label.decode()} group contents")
                if fid not in wanted:
                    base.extend(data[child:child_end])
                child = child_end
            group_header = bytearray(data[pos:pos + 24])
            struct.pack_into("<I", group_header, 4, 24 + len(base) + len(added[label]))
            top.extend(group_header + base + added[label])
        else:
            top.extend(data[pos:end])
        pos = end
    if found != added.keys():
        raise ValueError("Expected an NPC and an outfit group in DPLC.esp")
    return top


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game_data", type=Path)
    parser.add_argument("input_esp", type=Path)
    parser.add_argument("output_esp", type=Path)
    args = parser.parse_args()
    vanilla = args.game_data / "Fallout4.esm"
    selected = {fid for fid, _, _ in FACE_RECORDS}
    templates = {entry[1]: entry for entry in read_records(vanilla, {b"NPC_"})
                 if entry[1] in selected or entry[1] == STATS_TEMPLATE}
    gear = templates.pop(STATS_TEMPLATE)[3]
    carried = {struct.unpack_from("<I", data)[0] for tag, data in gear if tag == b"CNTO"}
    if dict(gear).get(b"EDID") != b"EncMinutemen01Template\0" or WEAPONS not in carried:
        raise ValueError("Unexpected Minutemen template")
    if struct.unpack_from("<H", dict(gear)[b"ACBS"], 14)[0] & USE_INVENTORY:
        raise ValueError("Minutemen template delegates its inventory")
    if templates.keys() != selected:
        raise ValueError("Expected male and female Minutemen face records")
    output = args.output_esp.resolve()
    if output == args.input_esp.resolve() or args.game_data.resolve() in output.parents:
        raise ValueError("Write a new file outside the game's Data directory")
    output.write_bytes(add_faces(args.input_esp, templates))
    print(f"{output.name}: {len(FACE_RECORDS)} fixed roster faces in DPLC.esp")


if __name__ == "__main__":
    main()
