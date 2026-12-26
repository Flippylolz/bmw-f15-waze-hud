"""Keep offline Markdown links local to each flat Mac package."""
import posixpath
import re


def package_guide(root, path, body, by_path, require):
    # A local build may differ from public main. Label references to files
    # outside the ZIP with their path in the corresponding source archive.
    folder = path.parent.relative_to(root).as_posix()
    public_main = "https://github.com/Flippylolz/bmw-f15-waze-hud/blob/main/"

    def link(match):
        label = match[1]
        name, anchor, section = match[2].partition("#")
        target = posixpath.normpath(name[1:] if name.startswith("/") else posixpath.join(folder, name))
        if target in by_path:
            return f"[{label}]({by_path[target]}{anchor}{section})"
        require(not target.startswith(("/", "../")) and (root / target).is_file())
        return f"{label} (matching source `{target}{anchor}{section}`)"

    text = body.decode().replace("](" + public_main, "](/")
    return re.sub(r"\[([^\]\n]+)\]\((?!https?://|#)([^)]+)\)", link, text).encode()
