"""Public Fres3Party catalog, release ownership and signed distribution."""
import base64
import hashlib
import hmac
import json
import os
import secrets
import shutil
import sqlite3
import tempfile
import time
import zipfile
import zlib
from contextlib import closing
from pathlib import Path

from cryptography.hazmat.primitives import serialization
from flask import Flask, abort, jsonify, request, send_from_directory
from werkzeug.exceptions import HTTPException
from PIL import Image, UnidentifiedImageError

from packages import APP_ID, MAX_ZIP, InvalidPackage, load_key, prepare, signed, with_edits


def create_app(data_dir):
    root = Path(data_dir).resolve()
    root.mkdir(mode=0o700, parents=True, exist_ok=True)
    objects = root / "objects"
    objects.mkdir(exist_ok=True)
    key = load_key(root)
    web = Path(__file__).with_name("web")
    app = Flask(__name__, static_folder=None)
    app.config["MAX_CONTENT_LENGTH"] = MAX_ZIP + 262144
    app.config["MAX_FORM_PARTS"] = 20
    @app.errorhandler(HTTPException)
    def api_error(error):
        return jsonify(error=error.description), error.code

    def connect():
        db = sqlite3.connect(root / "catalog.db", timeout=10)
        db.row_factory = sqlite3.Row
        return db
    with closing(connect()) as db:
        db.executescript("""
            PRAGMA journal_mode=WAL;
            CREATE TABLE IF NOT EXISTS apps (id TEXT PRIMARY KEY, owner TEXT NOT NULL,
                latest INTEGER NOT NULL, hidden INTEGER NOT NULL DEFAULT 0, downloads INTEGER NOT NULL DEFAULT 0);
            CREATE TABLE IF NOT EXISTS releases (id TEXT, version INTEGER, folder TEXT UNIQUE, info TEXT,
                created INTEGER, bytes INTEGER NOT NULL, PRIMARY KEY(id,version));
            CREATE TABLE IF NOT EXISTS attempts (client TEXT, hour INTEGER, n INTEGER, PRIMARY KEY(client,hour));
        """)
    def authorize(owner):
        received = request.headers.get("Authorization", "").removeprefix("Bearer ")
        return bool(received) and hmac.compare_digest(owner, hashlib.sha256(received.encode()).hexdigest())
    def release(ident, version=None):
        with closing(connect()) as db:
            row = db.execute("""SELECT r.*, a.downloads FROM apps a JOIN releases r ON r.id=a.id
                      WHERE a.id=? AND a.hidden=0 AND r.version=coalesce(?,a.latest)""",
                             (ident, version)).fetchone()
        if row is None:
            abort(404)
        return row
    def public(row):
        return dict(**json.loads(row["info"]), updated=row["created"], downloads=row["downloads"])
    def listing():
        try:
            page = int(request.args.get("page", 0))
            cat = int(request.args.get("category", 0))
            if not 0 <= page <= 100000 or not 0 <= cat <= 4:
                raise ValueError
        except ValueError:
            abort(400, "Invalid catalog page or category.")
        term = request.args.get("q", "")[:64].lower()
        order = {"popular": "a.downloads DESC,a.id", "new": "r.created DESC,a.id"}.get(request.args.get("sort"), "a.id")
        where = """ FROM apps a JOIN releases r ON r.id=a.id AND r.version=a.latest
            WHERE a.hidden=0 AND (?=0 OR json_extract(r.info,'$.category')=?)
            AND instr(lower(json_extract(r.info,'$.name') || ' ' || a.id),?)>0"""
        with closing(connect()) as db:
            db.execute("BEGIN")
            count = db.execute("SELECT count(*)" + where, (cat, cat, term)).fetchone()[0]
            rows = db.execute("SELECT r.*,a.downloads" + where + " ORDER BY " + order +
                              " LIMIT 8 OFFSET ?", (cat, cat, term, 8 * page)).fetchall()
        return dict(page=page, pages=(count+7)//8, total=count, items=[public(row) for row in rows])
    def file(row, name, as_zip=False):
        return send_from_directory(objects / row["folder"], name, conditional=True,
                 mimetype="application/zip" if as_zip else "application/octet-stream",
                 as_attachment=as_zip, download_name=f"{row['id']}-{row['version']}.zip" if as_zip else None)
    def download_count(ident):
        with closing(connect()) as db, db:
            db.execute("UPDATE apps SET downloads=downloads+1 WHERE id=?", (ident,))

    @app.after_request
    def headers(response):
        response.headers["X-Content-Type-Options"] = "nosniff"
        response.headers["Referrer-Policy"] = "no-referrer"
        response.headers["Content-Security-Policy"] = ("default-src 'self'; object-src 'none'; "
                   "base-uri 'none'; frame-ancestors 'none'; form-action 'self'")
        if request.path in ("/v1/catalog", "/api/apps", "/api/publish"):
            response.headers["Cache-Control"] = "no-store"
        return response

    @app.get("/")
    def home():
        return send_from_directory(web, "index.html")

    @app.get("/web/<path:name>")
    def static(name):
        return send_from_directory(web, name)

    @app.get("/api/apps")
    def catalog():
        return jsonify(listing())

    @app.get("/v1/catalog")
    def device_catalog():
        page = listing()
        fields = ("id","name","developer","description","version","size","category","sha256",
                  "dependencies","asset_size","min_os","target_mask")
        offers = [{k: info[k] for k in fields} for info in page["items"]]
        # The ABI 1 device parser accepts an omitted asset size or a positive one.
        for offer in offers:
            if offer["asset_size"] == 0:
                del offer["asset_size"]
        return app.response_class(signed(key, dict(format="frestore-catalog-1", target="esp32s3", abi=1,
                page=page["page"], pages=page["pages"], apps=offers)), mimetype="application/octet-stream")

    @app.get("/v1/publisher.pub")
    def publisher():
        public_der = key.public_key().public_bytes(serialization.Encoding.DER,
                serialization.PublicFormat.SubjectPublicKeyInfo)
        return app.response_class(base64.b64encode(public_der), mimetype="text/plain")

    @app.get("/api/apps/<ident>")
    def details(ident):
        return jsonify(public(release(ident)))

    @app.get("/api/apps/<ident>/<int:version>/zip")
    def archive(ident, version):
        row = release(ident, version)
        download_count(ident)
        return file(row, "package.zip", True)

    @app.get("/api/apps/<ident>/<int:version>/media/<role>")
    def media(ident, version, role):
        if role not in ("icon","screen-0","screen-1","screen-2","screen-3"):
            abort(404)
        row = release(ident, version)
        return send_from_directory(objects / row["folder"], role, mimetype="image/png")

    @app.get("/v1/packages/<ident>/<int:version>")
    def card(ident, version):
        row = release(ident, version)
        download_count(ident)
        return file(row, "card")

    @app.get("/v1/packages/<ident>/<int:version>/asset")
    def asset(ident, version):
        return file(release(ident, version), "asset")

    @app.post("/api/preview")
    @app.post("/api/publish")
    def publish():
        hour = int(time.time()) // 3600
        who = request.remote_addr or ""
        with closing(connect()) as db, db:
            db.execute("DELETE FROM attempts WHERE hour < ?", (hour,))
            db.execute("INSERT INTO attempts VALUES(?,?,1) ON CONFLICT(client,hour) DO UPDATE SET n=n+1", (who,hour))
            limit = db.execute("SELECT n FROM attempts WHERE client=? AND hour=?", (who,hour)).fetchone()[0]
        if limit > 60:
            abort(429, "Publication limit reached. Try again next hour.")
        upload = request.files.get("package")
        if not upload:
            abort(400, "Choose an application ZIP.")
        folder = Path(tempfile.mkdtemp(dir=objects, prefix="release-"))
        kept = False
        try:
            try:
                if request.path == "/api/preview":
                    info = prepare(upload,folder,key)
                    return jsonify(info)
                if request.form or any(k in request.files for k in ("icon","screens")):
                    edited = with_edits(upload,request.form,request.files,folder)
                    try:
                        info = prepare(edited,folder,key)
                    finally:
                        edited.close()
                    shutil.rmtree(folder/"original")
                else:
                    info = prepare(upload, folder, key)
            except (InvalidPackage, zipfile.BadZipFile, UnicodeError, json.JSONDecodeError, zlib.error,
                    UnidentifiedImageError, Image.DecompressionBombError, EOFError, SyntaxError) as error:
                abort(400, str(error))
            ident, version = info["id"], info["version"]
            new_token = None
            used = sum(p.stat().st_size for p in folder.iterdir())
            with closing(connect()) as db, db:
                db.execute("BEGIN IMMEDIATE")
                current = db.execute("SELECT * FROM apps WHERE id=?", (ident,)).fetchone()
                if current:
                    if not authorize(current["owner"]):
                        abort(403, "The application owner token is required.")
                    if version <= current["latest"]:
                        abort(409, "Publish a higher version.")
                quota = int(os.environ.get("F3_QUOTA_BYTES", str(1024**3)))
                if db.execute("SELECT coalesce(sum(bytes),0) FROM releases").fetchone()[0]+used > quota:
                    abort(503, "Repository quota reached.")
                if current is None:
                    new_token = secrets.token_urlsafe(32)
                    db.execute("INSERT INTO apps(id,owner,latest) VALUES(?,?,?)",
                               (ident, hashlib.sha256(new_token.encode()).hexdigest(), version))
                else:
                    db.execute("UPDATE apps SET latest=?, hidden=0 WHERE id=?", (version, ident))
                db.execute("INSERT INTO releases VALUES(?,?,?,?,?,?)",
                           (ident, version, folder.name, json.dumps(info), int(time.time()), used))
            kept = True
            return jsonify(id=ident, version=version, owner_token=new_token), 201
        finally:
            if not kept:
                shutil.rmtree(folder, ignore_errors=True)

    @app.delete("/api/apps/<ident>")
    def remove(ident):
        with closing(connect()) as db, db:
            db.execute("BEGIN IMMEDIATE")
            row = db.execute("SELECT owner FROM apps WHERE id=?", (ident,)).fetchone()
            if row is None or not authorize(row["owner"]):
                abort(403, "The application owner token is required.")
            db.execute("UPDATE apps SET hidden=1 WHERE id=?", (ident,))
        return jsonify(removed=True)

    return app
