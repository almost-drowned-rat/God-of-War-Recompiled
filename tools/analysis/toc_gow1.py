"""God of War (2005) GODOFWAR.TOC reader (agent P, 2026-12-13, for P2; read-only).

Format (decoded from SCES_531.33's disc, checked against the image):
  no header, no count word; 24-byte records up to the first record whose name starts with 0 (51,900-byte file:
  2162 records = 51,888 bytes, then 12 zero bytes):
    char name[12]   8.3 name, 0-padded (a 12-character name has no terminator)
    u32  part       0 = PART1.PAK (layer 0), 1 = PART2.PAK (layer 1)
    u32  size       bytes
    u32  sector     2048-byte sector inside that part's PAK
  Unlike GoW II's (u32 count, 36-byte name[24]/size/part/sector records).
  Part 0's last file ends exactly at PART1.PAK's last sector (1,900,563); no overlaps inside a part.
  Many names appear several times (242 of 1406 names; R_SAVEPT.WAD 7x): the same file copied to several places on
  the disc (seek locality) - same size, the game picks one.
  Checked: every .PSS in part 0 starts with an MPEG pack header (00 00 01 BA) at PART1 + sector; WADs start "WAD_".

usage: toc_gow1.py <GODOFWAR.TOC or disc .iso> [out.csv]
  An .iso: the TOC is found by its ISO9660 root entry (layer 0). The csv: name,part,size,sector.
"""
import collections
import struct
import sys


def iso_file(data_path, want):
    """(lba, size) of a root-directory file of an ISO9660 image (layer 0's volume)."""
    with open(data_path, "rb") as f:
        f.seek(16 * 2048)
        pvd = f.read(2048)
        root_lba, root_size = struct.unpack_from("<I", pvd, 156 + 2)[0], struct.unpack_from("<I", pvd, 156 + 10)[0]
        f.seek(root_lba * 2048)
        d = f.read(root_size)
    i = 0
    while i < len(d):
        n = d[i]
        if n == 0:
            i = (i // 2048 + 1) * 2048
            continue
        lba, size, nl = struct.unpack_from("<I", d, i + 2)[0], struct.unpack_from("<I", d, i + 10)[0], d[i + 32]
        name = d[i + 33:i + 33 + nl].decode("latin1").split(";")[0]
        if name.upper() == want:
            return lba, size
        i += n
    raise SystemExit("%s not in the image's root" % want)


def read_toc(path):
    if path.lower().endswith(".iso"):
        lba, size = iso_file(path, "GODOFWAR.TOC")
        with open(path, "rb") as f:
            f.seek(lba * 2048)
            return f.read(size)
    with open(path, "rb") as f:
        return f.read()


def parse(d):
    out = []
    for i in range(0, len(d) - 23, 24):
        name, part, size, sector = struct.unpack_from("<12sIII", d, i)
        if name[0] == 0:
            break
        out.append((name.split(b"\0")[0].decode("latin1"), part, size, sector))
    return out


def main():
    entries = parse(read_toc(sys.argv[1]))
    print("records", len(entries))
    print("parts", dict(collections.Counter(e[1] for e in entries)))
    for p in sorted(set(e[1] for e in entries)):
        print(" part", p, "last sector used", max(e[3] + (e[2] + 2047) // 2048 for e in entries if e[1] == p))
    names = collections.Counter(e[0] for e in entries)
    print("names", len(names), "stored more than once", sum(1 for c in names.values() if c > 1))
    print("kinds", collections.Counter(e[0].rsplit(".", 1)[-1] for e in entries).most_common())
    if len(sys.argv) > 2:
        with open(sys.argv[2], "w") as o:
            for e in entries:
                o.write("%s,%d,%d,%d\n" % e)


if __name__ == "__main__":
    main()
