"""Check maintained Markdown links and anchors, using only the stdlib.

Supports the repository's inline Markdown links and ATX headings, not all CommonMark.
Does not fetch URLs, read imported legacy source, or infer semantic correctness.
"""

from collections import Counter
from pathlib import Path
import re
import sys
from urllib.parse import unquote, urlsplit


LINK = re.compile(r"\[[^\]\n]*\]\(([^)\n]+)\)")


def prose(text: str) -> str:
    """Remove fenced examples, which may contain deliberately non-working links."""
    result = []
    fence = None
    for line in text.splitlines():
        marker = re.match(r"^\s*(`{3,}|~{3,})(.*)$", line)
        if marker:
            token, suffix = marker.groups()
            if fence is None:
                fence = token
            elif token[0] == fence[0] and len(token) >= len(fence) and not suffix.strip():
                fence = None
            continue
        if fence is None:
            result.append(line)
    return "\n".join(result)


def anchors(text: str) -> set[str]:
    counts = Counter()
    result = set()
    for heading in re.findall(r"^#{1,6}\s+(.+?)\s*#*\s*$", prose(text), re.MULTILINE):
        slug = re.sub(r"[^\w\-\s]", "", heading.lower()).replace(" ", "-")
        result.add(f"{slug}-{counts[slug]}" if counts[slug] else slug)
        counts[slug] += 1
    return result


def check_links(path: Path, root: Path) -> list[str]:
    errors = []
    for match in LINK.finditer(prose(path.read_text(encoding="utf-8"))):
        raw = match.group(1).strip()
        if raw.startswith("<"):
            if ">" not in raw:
                errors.append(f"{path.relative_to(root)}: malformed link: {raw}")
                continue
            destination = raw[1:raw.index(">")]
        else:
            destination = raw.split()[0] if raw else ""
        url = urlsplit(destination)
        if url.scheme or url.netloc:
            continue
        target = (path.parent / unquote(url.path)).resolve() if url.path else path.resolve()
        if not target.is_relative_to(root.resolve()):
            errors.append(f"{path.relative_to(root)}: link escapes repository: {destination}")
        elif not target.exists():
            errors.append(f"{path.relative_to(root)}: missing target: {destination}")
        elif url.fragment and target.suffix.lower() == ".md":
            if unquote(url.fragment) not in anchors(target.read_text(encoding="utf-8")):
                errors.append(f"{path.relative_to(root)}: missing heading: {destination}")
    return errors


def documents(root: Path) -> list[Path]:
    paths = [root / name for name in (
        "README.md", "AGENTS.md", "docs/README.md", "docs/use-cases/README.md",
        "examples/README.md", "benchmarks/README.md"
    )]
    for directory in ("docs", ".agents/skills", ".github", "examples", "benchmarks"):
        paths.extend((root / directory).rglob("*.md"))
    paths.extend(root / name for name in (
        "legacy/README.md", "legacy/panda/README.md", "legacy/drip-engine/README.md"
    ))
    return sorted(set(paths))


def main() -> int:
    root = Path(__file__).resolve().parents[4]
    paths = documents(root)
    errors = []
    for path in paths:
        if path.is_file():
            errors.extend(check_links(path, root))
        else:
            errors.append(f"Missing documentation entry point: {path.relative_to(root)}")
    for error in errors:
        print(error, file=sys.stderr)
    if errors:
        return 1
    print(f"Checked {len(paths)} Markdown files; no broken local links or anchors.")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
