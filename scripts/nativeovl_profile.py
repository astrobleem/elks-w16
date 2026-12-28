"""Select fixed full/SMALL cold entry declarations for build tools.

The C declarations use a single constrained profile conditional. The
converter continues to validate the selected entries, payload and fixups
exactly as before; no guest/runtime overlay rules are altered.
"""
def read_entries(path, profile="full"):
    if profile not in ("full", "small"):
        raise ValueError("unknown W16 profile: " + profile)
    out, full_only = [], False
    for line in path.read_text().splitlines(keepends=True):
        directive = line.strip()
        if directive == "#if !W16_SMALL" and not full_only:
            full_only = True
            continue
        elif directive == "#endif" and full_only:
            full_only = False
            continue
        elif directive.startswith("#"):
            raise ValueError("unsupported cold-entry profile directive: " + directive)
        if not full_only or profile == "full":
            out.append(line)
    if full_only:
        raise ValueError("unterminated cold-entry profile conditional")
    return "".join(out)
