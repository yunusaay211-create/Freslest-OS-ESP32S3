import base64
import io
import json
import tempfile
import unittest
import zipfile
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric import ec

from service import create_app, load_key


def example(name="app-0", version=1, asset=b"hello", extra=None):
    out = io.BytesIO()
    source = dict(id=name, name=name.title(), version=version, developer="Freslest",
                  category=3, description="A card", lines=["Welcome"], asset="data.bin")
    if extra:
        source.update(extra)
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        z.writestr("YAYINLA_TR.md", "Legacy publishing instructions")
        z.writestr("input/" + name + ".json", json.dumps(source))
        z.writestr("input/data.bin", asset)
    return out.getvalue()


class Service(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.app = create_app(self.tmp.name)
        self.client = self.app.test_client()

    def put(self, body, token="", client=None):
        return (client or self.client).post("/api/publish", data={"package": (io.BytesIO(body), "app.zip")},
                                          headers={"Authorization": "Bearer " + token})

    def test_signed_paging_and_legacy_zip(self):
        for i in range(10):
            self.assertEqual(self.put(example("app-" + str(i))).status_code, 201)
        raw = self.client.get("/v1/catalog?page=1").data
        sig, payload = raw.split(b"\n", 1)
        load_key(Path(self.tmp.name)).public_key().verify(base64.b64decode(sig), payload, ec.ECDSA(hashes.SHA256()))
        page = json.loads(payload)
        self.assertEqual((page["page"], page["pages"], len(page["apps"])), (1, 2, 2))
        self.assertEqual(self.client.get("/api/apps?q=app-9").json["total"], 1)
        self.assertEqual(self.client.get("/v1/packages/app-0/1/asset").data, b"hello")
        info = self.client.get("/api/apps/app-0").json
        self.assertGreater(info["zip_bytes"], 0)
        self.assertEqual(info["installed_bytes"], info["size"] + 5)

    def test_device_catalog_mixed_assets(self):
        empty = io.BytesIO()
        with zipfile.ZipFile(empty, "w") as z:
            z.writestr("manifest.json", json.dumps(dict(
                id="text", name="Text", version=1, developer="Freslest",
                category=1, description="A card", lines=["Hello"])))
        self.assertEqual(self.put(empty.getvalue()).status_code, 201)
        self.assertEqual(self.put(example()).status_code, 201)
        self.assertEqual(self.client.get("/api/apps/text").json["asset_size"], 0)
        sig, payload = self.client.get("/v1/catalog").data.split(b"\n", 1)
        load_key(Path(self.tmp.name)).public_key().verify(base64.b64decode(sig), payload, ec.ECDSA(hashes.SHA256()))
        apps = {app["id"]: app for app in json.loads(payload)["apps"]}
        self.assertNotIn("asset_size", apps["text"])
        self.assertEqual(apps["app-0"]["asset_size"], 5)

    def test_ownership_rollback_and_concurrency(self):
        raw = example()
        first = self.put(raw)
        self.assertEqual(first.status_code, 201)
        token = first.json["owner_token"]
        self.assertEqual(self.client.get("/api/apps/app-0/1/zip").data, raw)
        self.assertEqual(self.put(example(version=2), "wrong").status_code, 403)
        def send(_):
            with self.app.test_client() as client:
                return self.put(example(version=2), token, client).status_code
        with ThreadPoolExecutor(max_workers=2) as pool:
            self.assertEqual(sorted(pool.map(send, range(2))), [201, 409])
        self.assertEqual(self.client.get("/v1/packages/app-0/1/asset").data, b"hello")
        self.assertEqual(self.client.delete("/api/apps/app-0").status_code, 403)
        self.assertEqual(self.client.delete("/api/apps/app-0", headers={"Authorization": "Bearer " + token}).status_code, 200)
        self.assertEqual(self.client.get("/api/apps/app-0").status_code, 404)
        self.assertEqual(self.put(example(version=3)).status_code, 403)

    def test_reject_bad_inputs(self):
        self.assertEqual(self.put(b"not a package").status_code, 400)
        self.assertEqual(self.put(example(extra={"targets": ["invalid"]})).status_code, 400)
        self.assertEqual(self.put(example(extra={"entry": "native.bin"})).status_code, 400)
        self.assertEqual(self.put(example(extra={"min_os": "9.0"})).status_code, 201)
        self.assertEqual(self.client.get("/api/apps/app-0").json["min_os"], "9.0")
