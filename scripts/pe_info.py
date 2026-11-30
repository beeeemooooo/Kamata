"""A small reader of 64-bit Windows executables (PE32+): sections, the import and delay-import tables, the version resource, embedded images.
Standard library only; every table it follows is bounds-checked and raises ValueError for a file that is not what it says (scripts/check_release_binary.py, scripts/package_release.py).
"""
import struct

IMPORT_DIR, RESOURCE_DIR, DELAY_IMPORT_DIR = 1, 2, 13
RT_VERSION = 16


class Pe:
    def __init__(self, data):
        self.data = data
        try:
            if data[:2] != b"MZ":
                raise ValueError("not a PE file")
            self.pe = struct.unpack_from("<I", data, 0x3C)[0]
            if data[self.pe:self.pe + 4] != b"PE\0\0":
                raise ValueError("no PE signature")
            nsec, = struct.unpack_from("<H", data, self.pe + 6)
            optsize, = struct.unpack_from("<H", data, self.pe + 20)
            self.opt = self.pe + 24
            magic, = struct.unpack_from("<H", data, self.opt)
            if magic != 0x20B:
                raise ValueError("not a PE32+ (64-bit) image")
            self.dirs_count, = struct.unpack_from("<I", data, self.opt + 108)
            self.dirs = self.opt + 112
            self.sections = []
            for i in range(nsec):
                _, vsize, va, rsize, raw = struct.unpack_from("<8sIIII", data, self.opt + optsize + 40 * i)
                self.sections.append((va, max(vsize, rsize), raw))
        except struct.error as why:
            raise ValueError("truncated headers: %s" % why)

    def offset(self, rva):
        """The file offset of an RVA; ValueError when it lies in no section (a damaged or hostile table)."""
        for va, size, raw in self.sections:
            if va <= rva < va + size:
                at = rva - va + raw
                if at >= len(self.data):
                    break
                return at
        raise ValueError("RVA 0x%x lies outside every section" % rva)

    def directory(self, index):
        """(rva, size) of a data directory; (0, 0) when the image has fewer than index+1 of them."""
        if index >= self.dirs_count:
            return 0, 0
        return struct.unpack_from("<II", self.data, self.dirs + 8 * index)

    def _cstring(self, at):
        end = self.data.find(b"\0", at)
        if end < 0:
            raise ValueError("unterminated name")
        return self.data[at:end].decode("ascii", "replace"), at

    def imports(self):
        """[(dll name lower case, offset of the name in the file, 'import' or 'delay')] for both tables."""
        out = []
        for index, kind, step in ((IMPORT_DIR, "import", 20), (DELAY_IMPORT_DIR, "delay", 32)):
            rva, _ = self.directory(index)
            if not rva:
                continue
            pos = self.offset(rva)
            for _ in range(4096):
                words = struct.unpack_from("<5I", self.data, pos)
                if not any(words):
                    break
                name_rva = words[3] if kind == "import" else words[1]
                name, at = self._cstring(self.offset(name_rva))
                out.append((name.lower(), at, kind))
                pos += step
            else:
                raise ValueError("an import table of over 4096 entries")
        return out

    def _resource_entry(self, base, at, want):
        """The entry of a resource directory node with id `want` (None: the first one): its offset field, in the node starting at `at`."""
        named, ids = struct.unpack_from("<HH", self.data, at + 12)
        for i in range(named + ids):
            ident, target = struct.unpack_from("<II", self.data, at + 16 + 8 * i)
            if want is None or ident == want:
                return target
        return None

    def fixed_version(self):
        """(major, minor, patch, build) of the VS_FIXEDFILEINFO file version, or None when there is no version resource."""
        rva, _ = self.directory(RESOURCE_DIR)
        if not rva:
            return None
        base = self.offset(rva)
        node = base
        for want in (RT_VERSION, None, None):          # type, then name, then language
            target = self._resource_entry(base, node, want)
            if target is None:
                return None
            node = base + (target & 0x7FFFFFFF) if target & 0x80000000 else None
            if node is None:
                data_entry = base + target
                break
        else:
            return None
        blob_rva, size = struct.unpack_from("<II", self.data, data_entry)
        blob = self.offset(blob_rva)
        at = self.data.find(struct.pack("<I", 0xFEEF04BD), blob, blob + min(size, 256))
        if at < 0:
            return None
        ms, ls = struct.unpack_from("<II", self.data, at + 8)
        return ms >> 16, ms & 0xFFFF, ls >> 16, ls & 0xFFFF


def embedded_images(data):
    """File offsets of every PE image in `data` (a DOS header whose e_lfanew points at PE\\0\\0); the file's own is at 0."""
    found, i = [], data.find(b"MZ")
    while i >= 0:
        if i + 0x40 <= len(data):
            lfanew, = struct.unpack_from("<I", data, i + 0x3C)
            if 0x40 <= lfanew < 0x1000 and data[i + lfanew:i + lfanew + 4] == b"PE\0\0":
                found.append(i)
        i = data.find(b"MZ", i + 1)
    return found
