# Handoff: Lunar Melee upload API, test evidence

**Date of tests:** 2026-12-19 23:57 UTC (first look) and 2026-12-20 00:04 and 00:06 UTC (full run below).
**Asked:** Do API uploads to Lunar Melee (LunarDB) work, so Melee Unlocked can upload replays itself?
**Short answer:** **No.** The public upload API, `POST https://api.lunarmelee.com/api/uploads`, is switched off
on the server. It turns every upload away before it reads any authentication or file data. The website's own
upload works, but only for a signed-in account that Lunar has approved and that passes a CAPTCHA. That is not
an API a launcher can use.

> **Update, 2026-12-20 later the same day: real uploads are open**, at a different address, with a per-player key.
> `POST https://lunarmelee.com/api/uploads` and `POST https://lunarmelee.com/api/uploads/known` need
> `Authorization: Bearer lunar_up_...`, a key each player makes on their lunarmelee.com Account page (Uploads); see
> https://lunarmelee.com/developers#guide-uploads. Probed without a key: `401 {"code":"key_required"}`; with a wrong
> one: `401 {"code":"bad_key","error":"This upload key is not valid, or it was deleted. ..."}`. The old address now
> answers `503 {"code":"uploads_closed","error":"This test endpoint is switched off. Real uploads are open at
> https://lunarmelee.com/api/uploads with an upload key: ..."}`. The launchers use the new address; the rest of this
> file is the record of the earlier test endpoint.

Related: the feature plan is in `docs/lunar-replay-upload.md` on branch `claude/festive-cerf-8i2yeh`, which is
cut from upstream `Hero88go/melee-unlocked` `main` at 7058e23 (1.0.99).

## Findings

1. **The public API says it is closed.** Every well-formed upload request gets `HTTP 503` with
   `{"code":"uploads_closed"}` and the message *"The upload sandbox is switched off while uploads are being made
   safer. Public uploads are not open yet."*
2. **Authentication is not the cause.** The public API has no keys or tokens. Its only credential is
   `X-Client-Id`, a UUID the client makes for itself. A request with no `X-Client-Id` (B1), or with an extra
   `Authorization: Bearer` header (B3), gets the same `503`. The only thing checked before the closed switch is
   the *format* of an `X-Client-Id` that is present: B2 got `400 invalid_client`.
3. **The file is not the cause.** The server never looks at the body. A request the docs say must fail
   differently still gets the same `503`:
   - An empty body (C1). The docs say `400 invalid_replay`.
   - A multipart form (C2). The docs say `415 unsupported_file`.
   A `.slp` with a real Slippi header (A2), a `.zip` (A3) and `?filename=` (A4) get the same `503` too.
4. **Even reading a batch's status is switched off.** `GET /api/uploads/{batchId}` (D1) also gets `503`
   `uploads_closed`.
5. **When it was open, it was a sandbox.** OpenAPI 1.2.0 (`https://api.lunarmelee.com/openapi.json`) describes
   `POST /api/uploads` as *"Upload replays (sandbox). SANDBOX: nothing is stored."* So even if it opened today,
   nothing would be added to LunarDB until Lunar starts real uploads.
6. **The website's upload is on, but it is not usable from an app.**
   - `GET https://lunarmelee.com/api/upload-info` answers `{"enabled":true,"open":true,"signedIn":false,"allowed":false}` (E1).
   - `POST /api/upload` (E2) and `POST /api/upload-known` (E3) answer `403 Forbidden` without a signed-in session.
   - The `/upload` page's own JavaScript, read from the site's public chunks, shows what that session needs:
     - a NextAuth session cookie (sign-in with an account);
     - `allowed: true` for that account (Lunar's approval);
     - a CAPTCHA check through `POST /api/upload-human` with a widget token (`action:"upload"`).
     It then posts raw bytes to `/api/upload` with an `x-filename` header, and checks which hashes Lunar already
     has through `/api/upload-known` (`{"files":[{"h":<sha256>,"fp":<fingerprint>}]}` → `{"known":[...]}`).
   - Using this from the launcher would mean copying a browser session and getting around the CAPTCHA. We are
     not doing that.
7. **Control: the network path is fine.** The public read API answers normally (F1: `200`). So the `503` comes
   from Lunar's upload switch, not from our network, Cloudflare or a block.

## What was sent

Nothing that could be stored: junk text, an empty body, or a 39-byte stub `.slp`. The stub has the Slippi
UBJSON container (`{"raw":[$U#l ...], "metadata":{}}`) around an Event Payloads stub, and no real game in it. No
real player's replay, connect code or account was sent. Each run used a new random UUID v4 as `X-Client-Id`.
The User-Agent was `replay-upload-probe/0.1`.

| File | Bytes | SHA-256 |
|---|---|---|
| `min.slp` | 39 | `4b6148ae07eda0d004aa83ac946d38f798bb57c57bf8a58107992c9eb7682b89` |
| `min.zip` (stores `min.slp`) | 151 | `f29b859811e58678aa68ae71079349a7ed643e71273857d76a221d18d1d73149` |

`min.slp`, hex:
```
7b 55 03 72 61 77 5b 24 55 23 6c 00 00 00 0b 35
04 36 01 a0 37 40 38 02 39 40 55 08 6d 65 74 61
64 61 74 61 7b 7d 7d
```

## Results at a glance (2026-12-20 00:06 UTC)

| # | Request | Docs say (when open) | Got |
|---|---|---|---|
| A1 | Junk body, valid `X-Client-Id` | `400 invalid_replay` | `503 uploads_closed` |
| A2 | Stub `.slp`, valid header | `202` (file `rejected`, `no_game_settings`) | `503 uploads_closed` |
| A3 | `.zip` of the stub | `202` | `503 uploads_closed` |
| A4 | `?filename=` instead of `X-Filename` | `202` | `503 uploads_closed` |
| B1 | No `X-Client-Id` | `400 invalid_client` | `503 uploads_closed` |
| B2 | `X-Client-Id: nope` | `400 invalid_client` | `400 invalid_client` |
| B3 | Plus `Authorization: Bearer test` | as A2 | `503 uploads_closed` |
| C1 | Empty body | `400 invalid_replay` | `503 uploads_closed` |
| C2 | Multipart form | `415 unsupported_file` | `503 uploads_closed` |
| D1 | `GET /api/uploads/{made-up id}` | `404` | `503 uploads_closed` |
| E1 | Site `GET /api/upload-info` | – | `200 {"enabled":true,"open":true,"signedIn":false,"allowed":false}` |
| E2 | Site `POST /api/upload`, not signed in | – | `403 Forbidden` |
| E3 | Site `POST /api/upload-known`, not signed in | – | `403 Forbidden` |
| F1 | `GET /api/replays?p1ConnectCode=TEST%23123&limit=1` (control) | `200` | `200` |

"Docs say" comes from `https://lunarmelee.com/llms-full.txt` and OpenAPI 1.2.0. The `503` answers carry no
`Retry-After` header, which fits "closed" rather than "busy" (the docs give `storage_busy`/`maintenance` a
`Retry-After`).

## How to run it again

`curl` and `python3` are needed. Uploads are open again when **A1 answers `400 invalid_replay`** instead of
`503 uploads_closed`.

Quick check:
```bash
curl -sS -X POST https://api.lunarmelee.com/api/uploads -H "X-Client-Id: $(python3 -c 'import uuid;print(uuid.uuid4())')" -H "Content-Type: application/octet-stream" -H "X-Filename: probe.slp" --data-binary "notareplay" -w "\nHTTP %{http_code}\n"
```

Make the stub files (run in an empty folder):
```bash
python3 -c "import struct,zipfile;raw=bytes([0x35,4,0x36,0x01,0xA0,0x37,0x40,0x38,0x02,0x39,0x40]);open('min.slp','wb').write(b'{U\x03raw[\$U#l'+struct.pack('>I',len(raw))+raw+b'U\x08metadata{}}');z=zipfile.ZipFile('min.zip','w');z.write('min.slp');z.close()"
```

The full probe (`probe.sh`, in the same folder):
```bash
#!/usr/bin/env bash
# Lunar Melee upload API probe. Sends only junk or a stub .slp; nothing can be stored.
set -u
U=https://api.lunarmelee.com/api/uploads; A="replay-upload-probe/0.1"
CID=$(python3 -c "import uuid;print(uuid.uuid4())")
run(){ local name=$1; shift
  echo "### $name"; echo "UTC: $(date -u +%FT%TZ)"
  curl -sS -D - -o body.txt -A "$A" "$@" | grep -iE '^(HTTP/|date:|content-type:|cf-ray:|ratelimit-|retry-after:|x-lunar)' | tr -d '\r'
  echo "body: $(cat body.txt)"; echo; }
run "A1 baseline junk body, valid X-Client-Id"     -X POST $U -H "X-Client-Id: $CID" -H "Content-Type: application/octet-stream" -H "X-Filename: probe.slp" --data-binary "notareplay"
run "A2 stub .slp with real Slippi header"         -X POST $U -H "X-Client-Id: $CID" -H "Content-Type: application/octet-stream" -H "X-Filename: min.slp" --data-binary @min.slp
run "A3 .zip containing the stub .slp"             -X POST $U -H "X-Client-Id: $CID" -H "Content-Type: application/octet-stream" -H "X-Filename: min.zip" --data-binary @min.zip
run "A4 ?filename= instead of X-Filename"          -X POST "$U?filename=min.slp" -H "X-Client-Id: $CID" -H "Content-Type: application/octet-stream" --data-binary @min.slp
run "B1 no X-Client-Id"                            -X POST $U -H "Content-Type: application/octet-stream" -H "X-Filename: a.slp" --data-binary "x"
run "B2 malformed X-Client-Id"                     -X POST $U -H "X-Client-Id: nope" -H "Content-Type: application/octet-stream" -H "X-Filename: a.slp" --data-binary "x"
run "B3 extra Authorization: Bearer"               -X POST $U -H "Authorization: Bearer test" -H "X-Client-Id: $CID" -H "Content-Type: application/octet-stream" -H "X-Filename: min.slp" --data-binary @min.slp
run "C1 empty body (docs: 400 invalid_replay)"     -X POST $U -H "X-Client-Id: $CID" -H "Content-Type: application/octet-stream" -H "X-Filename: a.slp" --data-binary ""
run "C2 multipart form (docs: 415 unsupported_file)" -X POST $U -H "X-Client-Id: $CID" -F "file=@min.slp"
run "D1 GET batch status, made-up id"              "$U/00000000-0000-4000-8000-000000000000" -H "X-Client-Id: $CID"
run "E1 website GET /api/upload-info"              https://lunarmelee.com/api/upload-info
run "E2 website POST /api/upload, not signed in"   -X POST https://lunarmelee.com/api/upload -H "x-filename: probe.slp" --data-binary "notareplay"
run "E3 website POST /api/upload-known, not signed in" -X POST https://lunarmelee.com/api/upload-known -H "Content-Type: application/json" --data '{"files":[{"h":"0000000000000000000000000000000000000000000000000000000000000000"}]}'
run "F1 control: public read API works"            "https://api.lunarmelee.com/api/replays?p1ConnectCode=TEST%23123&limit=1"
```

## Raw output (2026-12-20 00:06 UTC)

The headers are filtered down to the status line, `date`, `content-type`, `cf-ray`, `ratelimit-*`,
`retry-after` and `x-lunar*`. `HTTP/1.1 200 Connection Established` is the test machine's outbound proxy
opening the tunnel, not Lunar's answer. Lunar's answer is the `HTTP/2` line after it. The `cf-ray` ids can be
given to Lunar's operators so they can find these requests in their logs.

```
### A1 baseline junk body, valid X-Client-Id
UTC: 2026-12-20T00:06:23Z
HTTP/1.1 200 Connection Established
HTTP/2 503 
date: Sun, 20 Dec 2026 00:06:24 GMT
content-type: application/json; charset=utf-8
ratelimit-limit: 100
ratelimit-policy: 100;w=60
ratelimit-remaining: 99
ratelimit-reset: 60
cf-ray: a6ca66a11ddad90d-IAD
body: {"error":"The upload sandbox is switched off while uploads are being made safer. Public uploads are not open yet.","code":"uploads_closed"}

### A2 stub .slp with real Slippi header
UTC: 2026-12-20T00:06:24Z
HTTP/1.1 200 Connection Established
HTTP/2 503 
date: Sun, 20 Dec 2026 00:06:25 GMT
content-type: application/json; charset=utf-8
ratelimit-limit: 100
ratelimit-policy: 100;w=60
ratelimit-remaining: 99
ratelimit-reset: 60
cf-ray: a6ca66a588cb73f7-IAD
body: {"error":"The upload sandbox is switched off while uploads are being made safer. Public uploads are not open yet.","code":"uploads_closed"}

### A3 .zip containing the stub .slp
UTC: 2026-12-20T00:06:25Z
HTTP/1.1 200 Connection Established
HTTP/2 503 
date: Sun, 20 Dec 2026 00:06:25 GMT
content-type: application/json; charset=utf-8
ratelimit-limit: 100
ratelimit-policy: 100;w=60
ratelimit-remaining: 99
ratelimit-reset: 60
cf-ray: a6ca66a83e532984-IAD
body: {"error":"The upload sandbox is switched off while uploads are being made safer. Public uploads are not open yet.","code":"uploads_closed"}

### A4 ?filename= instead of X-Filename
UTC: 2026-12-20T00:06:25Z
HTTP/1.1 200 Connection Established
HTTP/2 503 
date: Sun, 20 Dec 2026 00:06:26 GMT
content-type: application/json; charset=utf-8
ratelimit-limit: 100
ratelimit-policy: 100;w=60
ratelimit-remaining: 99
ratelimit-reset: 60
cf-ray: a6ca66aaf89e1d4c-IAD
body: {"error":"The upload sandbox is switched off while uploads are being made safer. Public uploads are not open yet.","code":"uploads_closed"}

### B1 no X-Client-Id
UTC: 2026-12-20T00:06:26Z
HTTP/1.1 200 Connection Established
HTTP/2 503 
date: Sun, 20 Dec 2026 00:06:26 GMT
content-type: application/json; charset=utf-8
ratelimit-limit: 100
ratelimit-policy: 100;w=60
ratelimit-remaining: 99
ratelimit-reset: 60
cf-ray: a6ca66ad4ebb3e97-IAD
body: {"error":"The upload sandbox is switched off while uploads are being made safer. Public uploads are not open yet.","code":"uploads_closed"}

### B2 malformed X-Client-Id
UTC: 2026-12-20T00:06:26Z
HTTP/1.1 200 Connection Established
HTTP/2 400 
date: Sun, 20 Dec 2026 00:06:26 GMT
content-type: application/json; charset=utf-8
cf-ray: a6ca66afbb693481-IAD
body: {"error":"Invalid X-Client-Id format (must be UUID)","code":"invalid_client"}

### B3 extra Authorization: Bearer
UTC: 2026-12-20T00:06:26Z
HTTP/1.1 200 Connection Established
HTTP/2 503 
date: Sun, 20 Dec 2026 00:06:27 GMT
content-type: application/json; charset=utf-8
ratelimit-limit: 100
ratelimit-policy: 100;w=60
ratelimit-remaining: 98
ratelimit-reset: 60
cf-ray: a6ca66b21cab57fc-IAD
body: {"error":"The upload sandbox is switched off while uploads are being made safer. Public uploads are not open yet.","code":"uploads_closed"}

### C1 empty body (docs: 400 invalid_replay)
UTC: 2026-12-20T00:06:27Z
HTTP/1.1 200 Connection Established
HTTP/2 503 
date: Sun, 20 Dec 2026 00:06:27 GMT
content-type: application/json; charset=utf-8
ratelimit-limit: 100
ratelimit-policy: 100;w=60
ratelimit-remaining: 99
ratelimit-reset: 60
cf-ray: a6ca66b4ff8ba407-IAD
body: {"error":"The upload sandbox is switched off while uploads are being made safer. Public uploads are not open yet.","code":"uploads_closed"}

### C2 multipart form (docs: 415 unsupported_file)
UTC: 2026-12-20T00:06:27Z
HTTP/1.1 200 Connection Established
HTTP/2 503 
date: Sun, 20 Dec 2026 00:06:27 GMT
content-type: application/json; charset=utf-8
ratelimit-limit: 100
ratelimit-policy: 100;w=60
ratelimit-remaining: 97
ratelimit-reset: 59
cf-ray: a6ca66b688063c2f-IAD
body: {"error":"The upload sandbox is switched off while uploads are being made safer. Public uploads are not open yet.","code":"uploads_closed"}

### D1 GET batch status, made-up id
UTC: 2026-12-20T00:06:27Z
HTTP/1.1 200 Connection Established
HTTP/2 503 
date: Sun, 20 Dec 2026 00:06:28 GMT
content-type: application/json; charset=utf-8
ratelimit-limit: 100
ratelimit-policy: 100;w=60
ratelimit-remaining: 99
ratelimit-reset: 60
cf-ray: a6ca66b91c781c75-IAD
body: {"error":"The upload sandbox is switched off while uploads are being made safer. Public uploads are not open yet.","code":"uploads_closed"}

### E1 website GET /api/upload-info
UTC: 2026-12-20T00:06:28Z
HTTP/1.1 200 Connection Established
HTTP/2 200 
date: Sun, 20 Dec 2026 00:06:28 GMT
content-type: application/json; charset=utf-8
cf-ray: a6ca66bbcee46973-IAD
body: {"enabled":true,"open":true,"signedIn":false,"allowed":false}

### E2 website POST /api/upload, not signed in
UTC: 2026-12-20T00:06:28Z
HTTP/1.1 200 Connection Established
HTTP/2 403 
date: Sun, 20 Dec 2026 00:06:29 GMT
content-type: application/json; charset=utf-8
cf-ray: a6ca66be1f61d701-IAD
body: {"error":"Forbidden"}

### E3 website POST /api/upload-known, not signed in
UTC: 2026-12-20T00:06:29Z
HTTP/1.1 200 Connection Established
HTTP/2 403 
date: Sun, 20 Dec 2026 00:06:29 GMT
content-type: application/json; charset=utf-8
cf-ray: a6ca66c0488826bd-IAD
body: {"error":"Forbidden"}

### F1 control: public read API works
UTC: 2026-12-20T00:06:29Z
HTTP/1.1 200 Connection Established
HTTP/2 200 
date: Sun, 20 Dec 2026 00:06:29 GMT
content-type: application/json; charset=utf-8
ratelimit-limit: 30
ratelimit-policy: 30;w=60
ratelimit-remaining: 29
ratelimit-reset: 60
cf-ray: a6ca66c29e845a0a-IAD
body: {"replays":[],"pagination":{"page":1,"limit":1,"total":0,"pages":0,"totalCapped":false}}

```

## Next steps

1. **Ask Lunar for upload access** on the Discord named in `llms-full.txt`. Ask when public API uploads open,
   whether they will store replays (not only the sandbox), and whether an app such as Melee Unlocked can upload
   games with other players in them. This handoff can be linked as the evidence.
2. **Build against the public API in the meantime.** Its request and answer formats are documented. The
   launcher queues replays and pauses on `503 uploads_closed`, then sends them once A1 stops answering `503`.
   The design is in `docs/lunar-replay-upload.md`: zips of up to 100 replays, 8 requests a minute, a record of
   what was sent, kept by SHA-256.
3. **Do not use the website endpoints** (`/api/upload`, `/api/upload-known`) from the launcher. They need a
   browser session and a CAPTCHA.
