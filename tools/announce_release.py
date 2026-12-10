"""Build and send the cross-platform announcement for a Stage Builder release.

Builds, for one GitHub release (a v<version> tag):
  card.png       1200x630 image: the ssbm.win Flow State card with the release name on it
  discord.json   Discord webhook payload (an embed that shows card.png)
  youtube.txt    text for a YouTube community post (attach card.png)
  twitch.txt     one-line chat announcement (Twitch chat has no images)
  kick.txt       one-line chat message (Kick chat has no images)
  preview.md     everything above in one page, for review

Nothing is posted unless --send names a platform. Secrets come from the environment only:
  Discord  STAGEBUILDER_DISCORD_WEBHOOK
  Twitch   TWITCH_CLIENT_ID, TWITCH_CLIENT_SECRET, TWITCH_REFRESH_TOKEN, TWITCH_BROADCASTER_ID
           (a user token with the moderator:manage:announcements scope, from the broadcaster's account)

Usage:
  python tools/announce_release.py --tag v0.7.12 --out out/            # build only
  python tools/announce_release.py --tag v0.7.12 --out out/ --send discord,twitch
  python tools/announce_release.py --release-json rel.json --out out/  # offline, from a saved release
"""
import argparse
import json
import os
import re
import sys
import urllib.error
import urllib.parse
import urllib.request
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
CARD_BASE = ROOT / ".github" / "announce" / "ssbm-win-og.png"
SITE = "https://ssbm.win"
UA = "stagebuilder-release-announcer"
SKIP_SECTIONS = {"install", "licenses", "license"}
CYAN = (0, 240, 255)


# ---------------------------------------------------------------- release data

def github_release(repo, tag):
    url = "https://api.github.com/repos/%s/releases/%s" % (
        repo, "latest" if tag in ("", "latest") else "tags/" + urllib.parse.quote(tag))
    headers = {"Accept": "application/vnd.github+json", "User-Agent": UA}
    if os.environ.get("GITHUB_TOKEN"):
        headers["Authorization"] = "Bearer " + os.environ["GITHUB_TOKEN"]
    with urllib.request.urlopen(urllib.request.Request(url, headers=headers), timeout=30) as r:
        return json.loads(r.read().decode("utf-8"))


def parse_notes(body):
    """Intro paragraph and the bullet points of the change sections, as (lead, rest) pairs."""
    intro, bullets, section = [], [], None
    for raw in (body or "").splitlines():
        line = raw.strip()
        if line.startswith("#"):
            section = line.lstrip("#").strip().lower()
            continue
        if section is None:
            if line:
                intro.append(line)
            continue
        if section in SKIP_SECTIONS:
            continue
        if line.startswith(("- ", "* ")):
            item = line[2:].strip()
            m = re.match(r"\*\*(.+?)\*\*[:.]?\s*(.*)", item)
            if m:
                bullets.append((m.group(1).rstrip(".:"), m.group(2)))
            else:
                bullets.append((plain(item), ""))
    return " ".join(intro), bullets


def plain(text):
    """Markdown to plain text: no bold, code ticks or links."""
    text = re.sub(r"\*\*(.+?)\*\*", r"\1", text)
    text = re.sub(r"`([^`]*)`", r"\1", text)
    text = re.sub(r"\[([^\]]+)\]\([^)]+\)", r"\1", text)
    return text.strip()


def first_sentence(text):
    text = plain(text)
    m = re.match(r"(.+?[.!?])(\s|$)", text)
    return (m.group(1) if m else text).strip()


def headline(release):
    """'Stage Builder v0.7.12' and 'Melee Unlocked 1.0.66' from the release title."""
    name = release.get("name") or release["tag_name"]
    m = re.match(r"\s*(.+?)\s*\((.+)\)\s*$", name)
    return (m.group(1), m.group(2)) if m else (name, "")


# ---------------------------------------------------------------- texts

def build_texts(release):
    title, base = headline(release)
    url = release["html_url"]
    intro, bullets = parse_notes(release.get("body"))
    leads = [plain(b[0]) for b in bullets] or [first_sentence(intro)]
    base_part = " for %s" % base if base else ""

    # Discord: an embed with each change's lead in bold and its first sentence after it.
    lines = []
    for lead, rest in bullets[:6]:
        detail = first_sentence(rest)
        lines.append("- **%s.**%s" % (plain(lead), (" " + detail) if detail else ""))
    description = (plain(intro) + "\n\n" if intro else "") + "\n".join(lines)
    description += "\n\n[Download and install steps](%s) · [ssbm.win](%s)" % (url, SITE)
    discord = {
        "username": "ssbm.win",
        "content": "**%s is out%s!**" % (title, base_part),
        "embeds": [{
            "title": release.get("name") or title,
            "url": url,
            "description": description[:4000],
            "color": 0x00F0FF,
            "image": {"url": "attachment://card.png"},
            "footer": {"text": "ssbm.win · Melee Unlocked Stage Builder"},
        }],
        "allowed_mentions": {"parse": []},
    }
    role = os.environ.get("DISCORD_PING_ROLE_ID", "").strip()
    if role:
        discord["content"] = "<@&%s> %s" % (role, discord["content"])
        discord["allowed_mentions"] = {"roles": [role]}

    youtube = "%s is out%s!\n\n%s\n\n%s\n\nDownload and install steps: %s\nMore Melee tools: %s" % (
        title, base_part, plain(intro),
        "\n".join("• " + lead for lead in leads[:6]), url, SITE)

    def one_line(limit):
        text = "%s is out%s: %s. Download: %s" % (title, base_part, "; ".join(leads), url)
        while len(text) > limit and len(leads) > 1:
            leads.pop()
            text = "%s is out%s: %s, and more. Download: %s" % (title, base_part, "; ".join(leads), url)
        return text[:limit]

    chat = one_line(480)   # Twitch announcements and Kick messages stop at 500 characters
    return {"discord": discord, "youtube": youtube, "twitch": chat, "kick": chat}


# ---------------------------------------------------------------- card image

def font(size, bold=True):
    from PIL import ImageFont
    names = (["DejaVuSans-Bold.ttf", "LiberationSans-Bold.ttf"] if bold
             else ["DejaVuSans.ttf", "LiberationSans-Regular.ttf"])
    for d in ("/usr/share/fonts/truetype/dejavu", "/usr/share/fonts/truetype/liberation",
              "/usr/share/fonts/dejavu", "/Library/Fonts", "C:/Windows/Fonts"):
        for n in names:
            p = Path(d) / n
            if p.exists():
                return ImageFont.truetype(str(p), size)
    return ImageFont.load_default(size=size)


def build_card(release, out):
    """The ssbm.win card with its tagline covered by a panel that names the release."""
    from PIL import Image, ImageDraw
    title, base = headline(release)
    im = Image.open(CARD_BASE).convert("RGBA")
    layer = Image.new("RGBA", im.size, (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    box = (170, 398, 1030, 548)
    d.rounded_rectangle(box, radius=22, fill=(5, 18, 24, 255), outline=CYAN + (255,), width=3)
    im = Image.alpha_composite(im, layer)
    d = ImageDraw.Draw(im)
    cx = (box[0] + box[2]) // 2
    big = font(54)
    while d.textlength(title, font=big) > (box[2] - box[0] - 60) and big.size > 28:
        big = font(big.size - 2)
    d.text((cx, 452), title, font=big, fill=CYAN + (255,), anchor="mm")
    sub = ("%s · out now" % base) if base else "Out now"
    d.text((cx, 510), sub, font=font(28, bold=False), fill=(170, 190, 205, 255), anchor="mm")
    im.convert("RGB").save(out, optimize=True)


# ---------------------------------------------------------------- senders

def multipart(fields, files):
    boundary = uuid.uuid4().hex
    parts = []
    for name, value in fields.items():
        parts.append(('--%s\r\nContent-Disposition: form-data; name="%s"\r\n'
                      'Content-Type: application/json\r\n\r\n' % (boundary, name)).encode() + value.encode() + b"\r\n")
    for name, (filename, data, ctype) in files.items():
        parts.append(('--%s\r\nContent-Disposition: form-data; name="%s"; filename="%s"\r\n'
                      'Content-Type: %s\r\n\r\n' % (boundary, name, filename, ctype)).encode() + data + b"\r\n")
    parts.append(("--%s--\r\n" % boundary).encode())
    return b"".join(parts), "multipart/form-data; boundary=" + boundary


def send_discord(payload, card):
    hook = os.environ.get("STAGEBUILDER_DISCORD_WEBHOOK", "").strip()
    if not hook:
        raise RuntimeError("STAGEBUILDER_DISCORD_WEBHOOK is not set")
    body, ctype = multipart({"payload_json": json.dumps(payload)},
                            {"files[0]": ("card.png", card.read_bytes(), "image/png")})
    sep = "&" if "?" in hook else "?"
    req = urllib.request.Request(hook + sep + "wait=true", data=body, method="POST",
                                 headers={"Content-Type": ctype, "User-Agent": UA})
    with urllib.request.urlopen(req, timeout=60) as r:
        msg = json.loads(r.read().decode("utf-8"))
    return "Discord message %s" % msg.get("id")


def http_json(url, data=None, headers=None, form=False):
    headers = dict(headers or {}, **{"User-Agent": UA})
    if data is not None:
        if form:
            data = urllib.parse.urlencode(data).encode()
            headers["Content-Type"] = "application/x-www-form-urlencoded"
        else:
            data = json.dumps(data).encode()
            headers["Content-Type"] = "application/json"
    req = urllib.request.Request(url, data=data, headers=headers, method="POST" if data is not None else "GET")
    with urllib.request.urlopen(req, timeout=30) as r:
        raw = r.read().decode("utf-8")
        return json.loads(raw) if raw else {}


def send_twitch(message):
    env = {k: os.environ.get(k, "").strip() for k in
           ("TWITCH_CLIENT_ID", "TWITCH_CLIENT_SECRET", "TWITCH_REFRESH_TOKEN", "TWITCH_BROADCASTER_ID")}
    missing = [k for k, v in env.items() if not v]
    if missing:
        raise RuntimeError("missing " + ", ".join(missing))
    tok = http_json("https://id.twitch.tv/oauth2/token", {
        "grant_type": "refresh_token", "refresh_token": env["TWITCH_REFRESH_TOKEN"],
        "client_id": env["TWITCH_CLIENT_ID"], "client_secret": env["TWITCH_CLIENT_SECRET"]}, form=True)
    q = urllib.parse.urlencode({"broadcaster_id": env["TWITCH_BROADCASTER_ID"],
                                "moderator_id": env["TWITCH_BROADCASTER_ID"]})
    http_json("https://api.twitch.tv/helix/chat/announcements?" + q, {"message": message, "color": "primary"},
              headers={"Authorization": "Bearer " + tok["access_token"], "Client-Id": env["TWITCH_CLIENT_ID"]})
    return "Twitch chat announcement sent"


# ---------------------------------------------------------------- main

def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--tag", default="latest", help="release tag, e.g. v0.7.12 (default: latest release)")
    ap.add_argument("--repo", default=os.environ.get("GITHUB_REPOSITORY", "GHCANX/melee-unlocked-stagebuilder"))
    ap.add_argument("--release-json", help="read the release from this file instead of GitHub")
    ap.add_argument("--out", default="announce-out")
    ap.add_argument("--send", default="", help="comma-separated platforms to post to: discord,twitch")
    args = ap.parse_args()

    release = (json.loads(Path(args.release_json).read_text(encoding="utf-8")) if args.release_json
               else github_release(args.repo, args.tag))
    if not str(release.get("tag_name", "")).startswith("v") or release.get("draft") or release.get("prerelease"):
        print("%s is not a published v<version> release; nothing to announce" % release.get("tag_name"))
        return 0

    out = Path(args.out)
    out.mkdir(parents=True, exist_ok=True)
    texts = build_texts(release)
    card = out / "card.png"
    build_card(release, card)
    (out / "discord.json").write_text(json.dumps(texts["discord"], indent=2), encoding="utf-8")
    for k in ("youtube", "twitch", "kick"):
        (out / ("%s.txt" % k)).write_text(texts[k] + "\n", encoding="utf-8")
    emb = texts["discord"]["embeds"][0]
    preview = ["# Announcement for %s" % release["tag_name"], "",
               "## Discord", "", texts["discord"]["content"], "", "> **%s**" % emb["title"], ">"]
    preview += ["> " + l for l in emb["description"].splitlines()]
    preview += ["", "(card.png shown under the embed)", "",
                "## YouTube community post (with card.png)", "", "```", texts["youtube"], "```", "",
                "## Twitch chat announcement", "", "```", texts["twitch"], "```", "",
                "## Kick chat message", "", "```", texts["kick"], "```", ""]
    (out / "preview.md").write_text("\n".join(preview), encoding="utf-8")
    print("built announcement for %s in %s" % (release["tag_name"], out))

    failed = False
    for platform in [p.strip() for p in args.send.split(",") if p.strip()]:
        try:
            if platform == "discord":
                print(send_discord(texts["discord"], card))
            elif platform == "twitch":
                print(send_twitch(texts["twitch"]))
            else:
                raise RuntimeError("no automatic sender for %s" % platform)
        except (RuntimeError, urllib.error.URLError, KeyError) as e:
            detail = e.read().decode("utf-8", "replace")[:300] if isinstance(e, urllib.error.HTTPError) else ""
            print("::error::%s: %s %s" % (platform, e, detail))
            failed = True
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
