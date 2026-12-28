"""Download Windows 11 retail x64 from Microsoft's public software download page."""
import hashlib
from html.parser import HTMLParser
import http.client
import json
import os
from pathlib import Path
import re
import shutil
import tempfile
from urllib.parse import urlsplit, urlencode
from urllib.request import HTTPRedirectHandler, Request, build_opener
import uuid

PAGE = "https://www.microsoft.com/en-us/software-download/windows11"
API = "https://www.microsoft.com/software-download-connector/api/"
MIRRORS = {"software.download.prss.microsoft.com", "software-download.microsoft.com",
           "software.download.microsoft.com", "download.microsoft.com"}
# Official Microsoft x64 consumer media hashes, retrieved 2026-12-22.
# Refresh from the page for new releases. Retain these for offline verification.
_KNOWN = {
    "ar-SA": ("Arabic", "a75ae3f36cb9ffffedcb2d7ded9cef83ffb710eb1376610d2220684d987cb9a5"),
    "bg-BG": ("Bulgarian", "fe219a43a408534fb79b170925e750289de0d80ca52d297b0977dcf5e71b6d87"),
    "cs-CZ": ("Czech", "9c616600b6845dbd24eb705e35d0eec4311d0f6a88a35cb2b134fa487244796a"),
    "da-DK": ("Danish", "c03816abf43f868381c3aaf9940e8fb33cb54d244a88e182bfbd1f887f1d74c9"),
    "de-DE": ("German", "193bbde65ec84e298a1c798959489c8375ed501cf973c6d37fa52bb22ee8d43b"),
    "el-GR": ("Greek", "40be4f83598455d8606d442b740aa2942740bc9f6104adc5d7320651d61dcbc0"),
    "en-GB": ("English International", "7e3f373bd3c2321b5d5125dfcf718dfbf1a0abc50a267118669951890df98a5d"),
    "en-US": ("English", "bd4307df32bc8af33b39ccecb1174aeb345386630f89a2b86c7a4e36b55ea650"),
    "es-ES": ("Spanish", "9828703784880421e6602504dfd99064e4cb739cc9b20aba22e3934372a14f9a"),
    "es-MX": ("Spanish (Mexico)", "83231bcd4c509cfa51eb9a79056c6f1ca40df09110267832e780a881b9ee8f9e"),
    "et-EE": ("Estonian", "2cd0558801f831d0315897ba5c989b9a8192bc975f4e8d5f0c4e51ea0817196b"),
    "fi-FI": ("Finnish", "32b9d11b13e1a200ed7c08d2e495c4b57c6b38150c8dfc679c5e80bc7a5f8767"),
    "fr-CA": ("French Canadian", "f32e5538ee3f73206294378109501c9e2e2da78dcde66c43f4610b18ceebc0a7"),
    "fr-FR": ("French", "aa515279f02fb2b425eff341f0a1f158d61288c72cca5f9d87b79b5a23f7f918"),
    "he-IL": ("Hebrew", "6458f3c2458790e0d78436574894f39b455924e83937e7c166d656730c441d29"),
    "hr-HR": ("Croatian", "3874fb17b092e6470d5b5f0175bbb69b228619aba5da1612905f6960a2f9eaf6"),
    "hu-HU": ("Hungarian", "614acd776e654b26255f0cfcfac509217e6f98b6fe949fa478ab5514a7697b5f"),
    "it-IT": ("Italian", "4a155cff6748f433b017761ff0b5b6029878ec6ef267674418d65e0fed7d0520"),
    "ja-JP": ("Japanese", "923ec1a2ec46ccbe607fc81beaf9753bfbb6fc62220b7b8bffd56e66f6de3a0c"),
    "ko-KR": ("Korean", "ec4c80aa16c1910562ea8eea82b86ccf2012375e0492b180178bb605de308292"),
    "lt-LT": ("Lithuanian", "c66f9d4a83e334e528180534e13be58cac052e1621408b065bf242e2977a8769"),
    "lv-LV": ("Latvian", "91e8ed6ba3dbfab3cbe9977c5484572759d57ecbe8b25b7a9e208a4f1594ab7e"),
    "nb-NO": ("Norwegian", "1802913b75b2cf54ab7ccc0a01426c6b5c94ba144a4777dbf37a67ceeb071b25"),
    "nl-NL": ("Dutch", "34b3fd033f10560f48366940768aea5ad5198407bec3e2eeb9bd730a80d39f26"),
    "pl-PL": ("Polish", "0eadddd47a6d6d4524df40cbd9b779c32df222f7d2000de2b82a000ca9c5470f"),
    "pt-BR": ("Brazilian Portuguese", "d9ac87c1e9e47e0eb34eed443e5691c31781074e67608a51aee50d7c7039f684"),
    "pt-PT": ("Portuguese", "62c0c3b067c9adac99ddbd8a98eef6c7a51d5ffccc3d97bd02daccf1d6dfedb9"),
    "ro-RO": ("Romanian", "f29eb5d997a7822ad8e7d6af2b9d23c9484ac86bdfd17f61cb287797cda66b13"),
    "ru-RU": ("Russian", "3dd71e8f84bfdc0054e1c4383db2eac921d21952ac03b2231cb6e9610a2f7423"),
    "sk-SK": ("Slovak", "ed796f19c1b2fc0912f4bc3bfe854425c760fb08946d4ee88bc1c3fab1d1862b"),
    "sl-SI": ("Slovenian", "4702a4052a3e2ecff5665f84e766ef4cb4a660c712427a8ba083b121840e6d6a"),
    "sr-Latn-RS": ("Serbian Latin", "aa646f5c7e9d2b78208154f21a8ec2a18e7b72998b6f2c022b5ffbbb305ebfa5"),
    "sv-SE": ("Swedish", "d0e4704500012acf3551b6c394503638d21c4f1e58b410e7f8fa5d8d61bf3b8b"),
    "th-TH": ("Thai", "127dcc66ed7c1a797863fd3573ef5f2f17bdecb72425e74b7aa5186f50fada4a"),
    "tr-TR": ("Turkish", "6be8412702b2c56099a98fd8fd058ffb869dc54035fc54a3bdfce99abb631faf"),
    "uk-UA": ("Ukrainian", "2c2c6889e47273690842f8867539d204d3814820e235c520bf63a6140d7cefe3"),
    "zh-CN": ("Chinese Simplified", "b795b52d598bf8fdea5975844731f4a50c5713876cefc513884354272b023af0"),
    "zh-TW": ("Chinese Traditional", "e951ab4ead95d45e00cdff6c9c05836f9499d3fd2fdeeae0e709549f12f9b5dc"),
}
LANGUAGES = {code: name for code, (name, _) in _KNOWN.items()}
LIMIT = 12 * 1024**3
CHUNK = 4 * 1024**2


def trusted(url, iso):
    parts = urlsplit(url)
    hosts = MIRRORS if iso else {"www.microsoft.com"}
    if (parts.scheme != "https" or parts.hostname not in hosts or parts.username is not None
            or parts.password is not None or parts.port not in (None, 443) or parts.fragment
            or any(ord(c) < 33 or c == "\\" for c in url)
            or (iso and not parts.path.lower().endswith(".iso"))):
        raise ValueError("Use an HTTPS Windows ISO download link from Microsoft.")
    return url


class Redirects(HTTPRedirectHandler):
    def redirect_request(self, req, fp, code, msg, headers, newurl):
        trusted(newurl, urlsplit(req.full_url).hostname in MIRRORS)
        return super().redirect_request(req, fp, code, msg, headers, newurl)


def get(url, iso=False):
    opener = build_opener(Redirects())
    req = Request(trusted(url, iso), headers={"User-Agent": "SpatialHub/1.0", "Accept-Language": "en-US",
                                           "Accept-Encoding": "identity", "Referer": PAGE})
    return opener.open(req, timeout=45 if iso else 15)


def metadata(url):
    with get(url) as response:
        body = response.read(4 * 1024**2 + 1)
        if len(body) > 4 * 1024**2:
            raise ValueError("Unexpected Microsoft response.")
        return body.decode("utf-8-sig")


def clean(text):
    return " ".join(text.split())


class Catalog(HTMLParser):
    def __init__(self):
        super().__init__()
        self.edition = None
        self.hashes = {}
        self.tag = self.key = ""
        self.cells = []

    def handle_starttag(self, tag, attrs):
        if tag == "tr":
            self.cells = []
        if tag in ("td", "th", "option"):
            self.tag, self.buf = tag, ""
            self.key = dict(attrs).get("value", "")

    def handle_data(self, data):
        if self.tag:
            self.buf += data

    def handle_endtag(self, tag):
        if tag == self.tag:
            name = clean(self.buf)
            if tag == "option":
                title = name.lower()
                if ("windows 11" in title and "multi-edition" in title and "arm" not in title
                        and "x64" in title and self.key and self.key.isdigit()):
                    self.edition = self.key
            else:
                self.cells.append(name)
            self.tag = ""
        if tag == "tr" and len(self.cells) == 2:
            item, sha = self.cells
            if item.endswith(" 64-bit") and re.fullmatch(r"[0-9a-fA-F]{64}", sha):
                self.hashes[item[:-7].strip()] = sha.lower()


def catalog():
    result = Catalog()
    result.feed(metadata(PAGE))
    return result


def resolve(page, language):
    # Use the regular public product selector. If the website requests
    # interaction, defer to the visible Microsoft page instead of retrying.
    if not page.edition:
        raise ValueError("No public x64 product was listed.")
    session = str(uuid.uuid4())

    def request(action, edition="undefined", sku="undefined"):
        query = urlencode(dict(profile="606624d44113", productEditionId=edition, SKU=sku,
                               friendlyFileName="undefined", Locale="en-US", sessionID=session))
        response = json.loads(metadata(API + action + "?" + query))
        if not isinstance(response, dict) or response.get("Errors"):
            raise ValueError("Microsoft requires confirmation.")
        return response

    offered = request("getskuinformationbyproductedition", edition=page.edition)
    for option in offered.get("Skus") or []:
        if language not in (option.get("Language"), option.get("LocalizedLanguage")):
            continue
        sku = str(option.get("Id"))
        if not sku.isdigit():
            continue
        data = request("GetProductDownloadLinksBySku", sku=sku)
        for item in data.get("ProductDownloadOptions") or []:
            url = item.get("Uri", "")
            path = urlsplit(url).path.lower()
            if "x64" in path and "arm" not in path:
                return trusted(url, True)
    raise ValueError("Microsoft did not offer this language for x64.")


def hashes(page, code):
    name, pinned = _KNOWN[code]
    return {pinned, page.hashes.get(name, pinned)}


def transfer(stream, output, length, progress):
    digest = hashlib.sha256()
    count, last = 0, -1
    while True:
        data = stream.read(CHUNK)
        if not data:
            break
        count += len(data)
        if count > LIMIT or (length and count > length):
            raise ValueError("Unexpected Windows image size.")
        digest.update(data)
        if output is not None:
            output.write(data)
        percent = count * 100 // length if length else count // (100 * 1024**2)
        if percent != last:
            last = percent
            stage = "Download" if output else "Verify"
            progress(f"{stage}   {percent}%" if length else f"{stage}   {count / 1024**3:.1f} GiB")
    if not count or (length and count != length):
        raise ValueError("Incomplete ISO. Start the download again.")
    return digest.hexdigest()


def obtain(locale, source, destination, progress):
    if locale not in LANGUAGES:
        raise ValueError("Select a Windows product language.")
    destination = Path(destination)
    if not source and destination.exists():
        source = str(destination)
    if source and not source.lower().startswith("https://"):
        path = Path(source).expanduser()
        if path.suffix.lower() != ".iso" or not path.is_absolute() or path.is_symlink() or not path.is_file():
            raise ValueError("Choose a regular local ISO file.")
        with path.open("rb") as stream:
            digest = transfer(stream, None, os.fstat(stream.fileno()).st_size, progress)
        if digest != _KNOWN[locale][1]:
            progress("Checking the current Microsoft hash for this language…")
            try:
                if digest not in hashes(catalog(), locale):
                    raise ValueError()
            except (OSError, ValueError, http.client.HTTPException):
                raise ValueError("No verified Microsoft match for this image and language. Check the file and internet connection.") from None
        progress("Microsoft SHA-256 verified.")
        return path.resolve()
    if source:
        trusted(source, True)
    if not destination.is_absolute() or os.path.lexists(destination):
        raise ValueError("Select a new ISO path. Existing files will be kept.")
    progress("Requesting Windows 11 x64 from Microsoft…")
    try:
        page = catalog()
        url = source or resolve(page, LANGUAGES[locale])
    except (OSError, ValueError, TypeError, AttributeError, http.client.HTTPException):
        if not source:
            raise RuntimeError("Microsoft could not issue a direct link. Open its download page and use the Microsoft link option.") from None
        page, url = Catalog(), source
    destination.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    try:
        with get(url, True) as response:
            length = int(response.headers.get("Content-Length", 0))
            if response.status != 200 or length < 0 or length > LIMIT or "text/" in response.headers.get("Content-Type", ""):
                raise ValueError("Microsoft did not return the requested ISO.")
            if length and shutil.disk_usage(destination.parent).free < length:
                raise ValueError("Not enough space for the ISO in this folder.")
            with tempfile.NamedTemporaryFile(dir=destination.parent, suffix=".part") as output:
                digest = transfer(response, output, length, progress)
                if digest not in hashes(page, locale):
                    raise ValueError("SHA-256 mismatch. The download was discarded. Check the selected language.")
                output.flush()
                os.fsync(output.fileno())
                os.link(output.name, destination)
    except (OSError, http.client.HTTPException):
        raise RuntimeError("Download failed. Check space, connectivity and the Microsoft link. No existing ISO was replaced.") from None
    progress("Microsoft SHA-256 verified.")
    return destination.resolve()
