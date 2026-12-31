#!/usr/bin/env python3
"""
Scryfall Downloader para MTG_SNES.
Respeita rigorosamente as diretrizes da Scryfall API:
  - User-Agent descritivo + Accept: application/json
  - Rate limit <= 10 req/s (120 ms entre chamadas de rede)
  - Cache local persistente em data/cache/json/ e data/cache/art/
"""
import json
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SET_FILE = ROOT / "data" / "sets" / "core_120.json"
CACHE_JSON = ROOT / "data" / "cache" / "json"
CACHE_ART = ROOT / "data" / "cache" / "art"

HEADERS = {
    "User-Agent": "MTGSNESFanProject/0.1 (local SNES homebrew asset pipeline)",
    "Accept": "application/json",
}
DELAY_SEC = 0.125


def http_get(url: str, accept: str = "application/json", retries: int = 3) -> bytes:
    hdrs = dict(HEADERS)
    hdrs["Accept"] = accept
    req = urllib.request.Request(url, headers=hdrs)
    for attempt in range(retries):
        try:
            with urllib.request.urlopen(req, timeout=25) as resp:
                return resp.read()
        except urllib.error.HTTPError as e:
            if e.code in (429, 500, 502, 503, 504) and attempt < retries - 1:
                time.sleep(1.0 * (attempt + 1))
                continue
            raise
        except Exception:
            if attempt < retries - 1:
                time.sleep(1.0 * (attempt + 1))
                continue
            raise
    raise RuntimeError(f"Failed to fetch {url}")


def fetch_card_json(name: str, preferred_set: str) -> dict:
    # Tenta primeiro com o set classico preferido; fallback para versao padrao
    q_exact = urllib.parse.quote(name)
    if preferred_set:
        url = f"https://api.scryfall.com/cards/named?exact={q_exact}&set={urllib.parse.quote(preferred_set)}"
        try:
            raw = http_get(url)
            time.sleep(DELAY_SEC)
            return json.loads(raw.decode("utf-8"))
        except urllib.error.HTTPError as e:
            if e.code != 404:
                raise
            time.sleep(DELAY_SEC)

    url = f"https://api.scryfall.com/cards/named?exact={q_exact}"
    raw = http_get(url)
    time.sleep(DELAY_SEC)
    return json.loads(raw.decode("utf-8"))


def pick_art_url(card: dict) -> str:
    uris = card.get("image_uris")
    if not uris and card.get("card_faces"):
        uris = card["card_faces"][0].get("image_uris")
    if not uris:
        return ""
    for key in ("art_crop", "art", "normal", "small"):
        if key in uris:
            return uris[key]
    return ""


def main():
    CACHE_JSON.mkdir(parents=True, exist_ok=True)
    CACHE_ART.mkdir(parents=True, exist_ok=True)

    spec = json.loads(SET_FILE.read_text(encoding="utf-8"))
    cards = spec["cards"]
    print(f"Processing {len(cards)} cards from {SET_FILE.name}...", flush=True)

    downloaded_json = 0
    downloaded_art = 0
    errors = []

    for idx, entry in enumerate(cards, 1):
        cid = entry["id"]
        name = entry["name"]
        pset = entry.get("set", "")
        json_path = CACHE_JSON / f"{cid}.json"

        try:
            if json_path.exists():
                card = json.loads(json_path.read_text(encoding="utf-8"))
            else:
                card = fetch_card_json(name, pset)
                json_path.write_text(json.dumps(card, indent=2, ensure_ascii=False), encoding="utf-8")
                downloaded_json += 1

            art_url = pick_art_url(card)
            if not art_url:
                raise RuntimeError(f"No art URL for {name}")

            # Detecta extensao real (jpg/webp/png)
            ext = ".jpg"
            lower_url = art_url.lower().split("?")[0]
            if lower_url.endswith(".webp"):
                ext = ".webp"
            elif lower_url.endswith(".png"):
                ext = ".png"

            art_path = CACHE_ART / f"{cid}{ext}"
            # Reusa qualquer arte ja em cache
            existing = list(CACHE_ART.glob(f"{cid}.*"))
            if not existing:
                img_bytes = http_get(art_url, accept="image/*")
                art_path.write_bytes(img_bytes)
                downloaded_art += 1
                time.sleep(DELAY_SEC)

            if idx % 10 == 0 or idx == len(cards):
                print(
                    f"  [{idx:2d}/{len(cards)}] ok (new json={downloaded_json}, new art={downloaded_art})",
                    flush=True,
                )
        except Exception as e:
            print(f"  ERROR [{cid}] {name}: {e}", flush=True)
            errors.append((cid, name, str(e)))

    print(f"Done! Total={len(cards)}, new_json={downloaded_json}, new_art={downloaded_art}, errors={len(errors)}")
    if errors:
        sys.exit(1)


if __name__ == "__main__":
    main()
