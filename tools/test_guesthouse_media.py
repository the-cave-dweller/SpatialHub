"""Offline fixtures for language selection, download and Microsoft hash checks."""
import hashlib
import io
import json
from pathlib import Path
import tempfile
import unittest
from unittest.mock import patch
import guesthouse_media as media

CONTENT = b"Windows 11 consumer image fixture"
SHA = hashlib.sha256(CONTENT).hexdigest()
LINK = "https://software.download.prss.microsoft.com/db/Win11_Spanish_Mexico_x64.iso?token=SECRET"
PAGE = f"""<select><option value="1729">Windows 11 (multi-edition ISO for x64 devices)</option>
<option value="888">Windows 11 (multi-edition ISO for Arm64)</option></select>
<table><tr><td>Spanish (Mexico) 64-bit</td><td><p>{SHA.upper()}</p></td></tr></table>"""


class Response(io.BytesIO):
    status = 200
    headers = {"Content-Length": str(len(CONTENT))}


class Downloads(unittest.TestCase):
    def setUp(self):
        tmp = tempfile.TemporaryDirectory()
        self.addCleanup(tmp.cleanup)
        self.out = Path(tmp.name) / "store" / "Windows.iso"
        self.log, self.requests = [], []
        self.stream = Response(CONTENT)
        request = patch.object(media, "get", side_effect=self.get)
        self.addCleanup(request.stop)
        request.start()

    def get(self, url, iso=False):
        self.requests.append(url)
        if iso:
            self.assertEqual(url, LINK)
            return self.stream
        if url == media.PAGE:
            return Response(PAGE.encode())
        if "getskuinformationbyproductedition" in url:
            self.assertIn("productEditionId=1729", url)
            return Response(json.dumps({"Skus": [{"Id": 6, "Language": "Spanish"},
                                                  {"Id": 7, "Language": "Spanish (Mexico)"}]}).encode())
        self.assertIn("SKU=7", url)
        return Response(json.dumps({"ProductDownloadOptions": [
            {"Uri": "https://download.microsoft.com/arm64.iso"}, {"Uri": LINK}]}).encode())

    def fetch(self, source=""):
        return media.obtain("es-MX", source, self.out, self.log.append)

    def test_full_product_selection(self):
        self.assertEqual(self.fetch().read_bytes(), CONTENT)
        self.assertEqual(len(self.requests), 4)
        self.assertNotIn("SECRET", str(self.log))
        self.assertEqual(len(media.LANGUAGES), 38)
        self.assertEqual(self.fetch(), self.out)
        self.assertEqual(self.requests.count(LINK), 1)

    def test_direct_link(self):
        self.assertEqual(self.fetch(LINK).read_bytes(), CONTENT)
        self.assertEqual(self.requests, [media.PAGE, LINK])

    def test_language_mismatch(self):
        self.out.parent.mkdir()
        self.out.write_bytes(CONTENT)
        with self.assertRaises(ValueError):
            media.obtain("es-ES", str(self.out), self.out, self.log.append)
        self.assertEqual(self.out.read_bytes(), CONTENT)

    def test_hash_failure_cleanup(self):
        self.stream = Response(b"a" * len(CONTENT))
        with self.assertRaisesRegex(ValueError, "SHA-256"):
            self.fetch()
        self.assertEqual(list(self.out.parent.iterdir()), [])

    def test_truncated(self):
        self.stream = Response(CONTENT[:-1])
        with self.assertRaisesRegex(ValueError, "Incomplete"):
            self.fetch()
        self.assertEqual(list(self.out.parent.iterdir()), [])

    def test_bad_redirects_and_urls(self):
        for url in ("http://download.microsoft.com/a.iso", "https://download.microsoft.com.example.org/a.iso",
                    "https://user@download.microsoft.com/a.iso", "https://127.0.0.1/a.iso",
                    "https://download.microsoft.com:444/a.iso", "https://download.microsoft.com/a.exe"):
            with self.assertRaises(ValueError):
                self.fetch(url)
        self.assertFalse(self.requests)

    def test_no_overwrite(self):
        self.out.parent.mkdir()
        self.out.write_bytes(b"personal file")
        with self.assertRaises(ValueError):
            self.fetch(LINK)
        self.assertEqual(self.out.read_bytes(), b"personal file")

    def test_blocked(self):
        with patch.object(media, "metadata", return_value="Please confirm"):
            with self.assertRaisesRegex(RuntimeError, "Microsoft link"):
                self.fetch()
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()
