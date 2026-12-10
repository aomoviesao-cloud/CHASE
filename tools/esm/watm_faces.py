"""Create deterministic roster bodies with WATM gear from local game files."""

import argparse
from pathlib import Path
import struct
import zlib

from interior_anchors import subs


PATCH = "DPLC-WATM-Faces.esp"
# Match SoldierAppearanceRows and preserve the two existing local prototype IDs.
FACE_FORMS = (0x1BF0AE, 0x1BF0AB, *range(0x1BF0AF, 0x1BF0B4), *range(0x24A032, 0x24A038),
              *range(0x1BF0AC, 0x1BF0AE), *range(0x24A02F, 0x24A032))
FEMALE_FORMS = {*range(0x1BF0AB, 0x1BF0AE), *range(0x24A02F, 0x24A032)}
FACE_RECORDS = tuple((form, 0x800 + i, form in FEMALE_FORMS) for i, form in enumerate(FACE_FORMS))
INVENTORY_TEMPLATE = 0x01000857  # WATM EncMinutemen10, whose gear is defined directly
USE_INVENTORY = 1 << 8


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
            data = f"DPLC_WATM_Face_{fid:08X}\0".encode("ascii")
        elif tag == b"FULL":
            data = b"Minuteman\0"  # original FULL is a localized string ID
        elif tag == b"ACBS":
            data = bytearray(data)
            flags = struct.unpack_from("<I", data)[0]
            if bool(flags & 1) != female or struct.unpack_from("<H", data, 14)[0] != 0:
                raise ValueError(f"Unexpected ACBS on vanilla face {fid:08X}")
            struct.pack_into("<H", data, 14, USE_INVENTORY)
        elif tag == b"RNAM":
            # Per-category template array. Own traits, morphs and head parts stay intact.
            chunks.append(subrecord(b"TPLT", struct.pack("<I", INVENTORY_TEMPLATE)))
            templates = [0] * 13
            templates[8] = INVENTORY_TEMPLATE
            chunks.append(subrecord(b"TPTA", struct.pack("<13I", *templates)))
        chunks.append(subrecord(tag, data))
    return record(b"NPC_", 0x02000000 | local_id, version, b"".join(chunks))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("game_data", type=Path)
    parser.add_argument("output_dir", type=Path)
    args = parser.parse_args()
    vanilla = args.game_data / "Fallout4.esm"
    watm = args.game_data / "W.A.T.Minutemen.esp"
    selected = {fid for fid, _, _ in FACE_RECORDS}
    faces = {entry[1]: entry for entry in read_records(vanilla, {b"NPC_"}) if entry[1] in selected}
    if faces.keys() != selected:
        raise ValueError("Expected male and female Minutemen face records")
    templates = {fid: dict(fields) for _, fid, _, fields in read_records(watm, {b"TES4", b"NPC_"})}
    head = templates[0]
    if head.get(b"MAST") != b"Fallout4.esm\0":
        raise ValueError("Unsupported WATM master layout")
    gear = templates.get(INVENTORY_TEMPLATE)
    if not gear or gear.get(b"EDID") != b"EncMinutemen10\0" or not all(k in gear for k in (b"DOFT", b"CNTO")):
        raise ValueError("Expected WATM EncMinutemen10 gear template")
    if struct.unpack_from("<H", gear[b"ACBS"], 14)[0] & USE_INVENTORY:
        raise ValueError("WATM gear template delegates its inventory")

    records = b"".join(new_soldier(faces[fid], local_id, female) for fid, local_id, female in FACE_RECORDS)
    header = subrecord(b"HEDR", struct.pack("<fII", 1.0, len(FACE_RECORDS) + 1, 0x800 + len(FACE_RECORDS)))
    for master in (vanilla, watm):
        header += subrecord(b"MAST", master.name.encode("ascii") + b"\0")
        header += subrecord(b"DATA", bytes(8))
    group = struct.pack("<4sI4siHHHH", b"GRUP", len(records) + 24, b"NPC_", 0, 0, 0, 0, 0)
    plugin = args.output_dir / PATCH
    if plugin.resolve().parent == args.game_data.resolve():
        raise ValueError("Use an output directory outside the game's Data directory")
    plugin.write_bytes(record(b"TES4", 0, 131, header) + group + records)
    final = list(read_records(plugin, {b"TES4", b"NPC_"}))
    if len(final) != len(FACE_RECORDS) + 1:
        raise ValueError("Expected a WATM body for every roster face")
    for (_, fid, _, fields), (source, expected, female) in zip(final[1:], FACE_RECORDS):
        traits = dict(fields)
        if fid != 0x02000000 | expected or bool(traits[b"ACBS"][0] & 1) != female:
            raise ValueError("Unexpected NPC FormID or sex")
        source_appearance = [(k, v) for k, v in faces[source][3] if k in
                             {b"RNAM", b"PNAM", b"FTST", b"HCLF", b"QNAM", b"FMRI", b"FMRS",
                              b"MSDK", b"MSDV", b"TETI", b"TEND", b"MWGT", b"MRSV"}]
        if [(k, v) for k, v in fields if k in {tag for tag, _ in source_appearance}] != source_appearance:
            raise ValueError("Face fields changed")
        print(f"{fid & 0xFFFFFF:06X}: {'female' if female else 'male'}, WATM inventory template")


if __name__ == "__main__":
    main()
