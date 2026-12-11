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
# WATM overrides EncMinutemen01Template and its outfit under their Fallout4.esm IDs.
INVENTORY_TEMPLATE = 0x001BF0B7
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
    for tag, data in fields:
        if tag in (b"COCT", b"CNTO", b"COED", b"DOFT", b"SOFT"):
            continue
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
            # Stats (the level) from the same template as the gear: its leveled outfit picks
            # armour by level, and the face NPCs stay at level 2 (only clothes, never armour).
            struct.pack_into("<H", data, 14, USE_TRAITS | USE_STATS | USE_INVENTORY)
            # The game's face NPCs are protected; a soldier's body has to die when he is shot.
            struct.pack_into("<I", data, 0, flags & ~(ESSENTIAL | PROTECTED))
        elif tag == b"RNAM":
            # The exact face template carries the original NPC's face geometry;
            # the independent inventory slot resolves the loaded outfit and gear.
            chunks.append(subrecord(b"TPLT", struct.pack("<I", fid)))
            templates = [0] * 13
            templates[0] = fid
            templates[1] = INVENTORY_TEMPLATE
            templates[8] = INVENTORY_TEMPLATE
            chunks.append(subrecord(b"TPTA", struct.pack("<13I", *templates)))
        chunks.append(subrecord(tag, data))
    return record(b"NPC_", 0x01000000 | local_id, version, b"".join(chunks))


def face_editor_id(source):
    return f"DPLC_RosterFace_{source:08X}\0".encode("ascii")


def add_faces(plugin, faces):
    data = plugin.read_bytes()
    header_end = 24 + struct.unpack_from("<I", data, 4)[0]
    header = list(subs(data[24:header_end]))
    if (data[:4] != b"TES4" or struct.unpack_from("<I", data, 8)[0] & 0x280
            or [payload for tag, payload in header if tag == b"MAST"] != [b"Fallout4.esm\0"]
            or header[0][0] != b"HEDR" or len(header[0][1]) != 12):
        raise ValueError("Expected the unlocalized DPLC.esp with Fallout4.esm as its sole master")

    existing = {fid: dict(fields).get(b"EDID") for _, fid, _, fields in read_records(plugin, {b"NPC_"})}
    wanted = {0x01000000 | local: face_editor_id(source) for source, local, _ in FACE_RECORDS}
    for form, editor_id in wanted.items():
        if form in existing and existing[form] != editor_id:
            raise ValueError(f"Roster FormID is already in use: {form:08X}")

    top = bytearray(data[:header_end])
    count, next_id = struct.unpack_from("<II", top, 34)
    struct.pack_into("<II", top, 34, count + len(wanted.keys() - existing.keys()),
                     max(next_id, FIRST_LOCAL_FORM + len(FACE_RECORDS)))
    npcs = b"".join(new_soldier(faces[fid], local, female) for fid, local, female in FACE_RECORDS)
    pos = header_end
    found = False
    while pos < len(data):
        sig, size, label = struct.unpack_from("<4sI4s", data, pos)
        end = pos + size
        if sig != b"GRUP" or size < 24 or end > len(data):
            raise ValueError("Invalid top-level group")
        if label == b"NPC_":
            if found:
                raise ValueError("Multiple NPC groups")
            found = True
            base = bytearray()
            child = pos + 24
            while child < end:
                kind, length, _, fid = struct.unpack_from("<4sIII", data, child)
                child_end = child + 24 + length
                if kind != b"NPC_" or child_end > end:
                    raise ValueError("Unexpected NPC group contents")
                if fid not in wanted:
                    base.extend(data[child:child_end])
                child = child_end
            group_header = bytearray(data[pos:pos + 24])
            struct.pack_into("<I", group_header, 4, 24 + len(base) + len(npcs))
            top.extend(group_header + base + npcs)
        else:
            top.extend(data[pos:end])
        pos = end
    if not found:
        raise ValueError("Expected an NPC group in DPLC.esp")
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
                 if entry[1] in selected or entry[1] == INVENTORY_TEMPLATE}
    gear = dict(templates.pop(INVENTORY_TEMPLATE)[3])
    if gear.get(b"EDID") != b"EncMinutemen01Template\0" or not all(k in gear for k in (b"DOFT", b"CNTO")):
        raise ValueError("Unexpected Minutemen inventory template")
    if struct.unpack_from("<H", gear[b"ACBS"], 14)[0] & USE_INVENTORY:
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
