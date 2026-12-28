"""Select fixed full/SMALL/lean cold entry declarations for build tools.

The C declarations use constrained profile conditionals. The converter
continues to validate the selected entries, payload and fixups exactly as
before; no guest/runtime overlay rules are altered.
"""
def read_entries(path, profile="full"):
    if profile not in ("full", "small", "lean"):
        raise ValueError("unknown W16 profile: " + profile)
    out, condition = [], None
    enabled = {"#if !W16_SMALL": profile != "small",
               "#if W16_LEAN": profile == "lean"}
    for line in path.read_text().splitlines(keepends=True):
        directive = line.strip()
        if directive in enabled and condition is None:
            condition = directive
            continue
        elif directive == "#endif" and condition is not None:
            condition = None
            continue
        elif directive.startswith("#"):
            raise ValueError("unsupported cold-entry profile directive: " + directive)
        if condition is None or enabled[condition]:
            out.append(line)
    if condition is not None:
        raise ValueError("unterminated cold-entry profile conditional")
    return "".join(out)
