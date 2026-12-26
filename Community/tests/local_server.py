"""A local stand-in for a Supabase project, for testing Roomtone's community code end to end:
the real database rules (schema.sql) on Postgres, the real PostgREST for /rest/v1, and small versions of
Supabase's sign-in (/auth/v1) and file storage (/storage/v1) that go through the same database rules.

    python3 local_server.py            # serves http://127.0.0.1:8790 until stopped
"""
import base64, hashlib, hmac, json, os, shutil, subprocess, sys, tempfile, threading, time, urllib.request, uuid
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
PG = "/usr/lib/postgresql/16/bin"
PGRST = os.environ.get("POSTGREST", "/home/claude/pgrst/postgrest")
SECRET = "roomtone-local-test-secret-at-least-32-chars"
PORT = int(os.environ.get("PORT", "8790"))
ANON_KEY = None


def b64(b):
    return base64.urlsafe_b64encode(b).rstrip(b"=").decode()


def jwt(claims):
    h = b64(json.dumps({"alg": "HS256", "typ": "JWT"}).encode())
    p = b64(json.dumps(claims).encode())
    s = b64(hmac.new(SECRET.encode(), f"{h}.{p}".encode(), hashlib.sha256).digest())
    return f"{h}.{p}.{s}"


def claims_of(token):
    try:
        h, p, s = token.split(".")
        if b64(hmac.new(SECRET.encode(), f"{h}.{p}".encode(), hashlib.sha256).digest()) != s:
            return None
        return json.loads(base64.urlsafe_b64decode(p + "=" * (-len(p) % 4)))
    except Exception:
        return None


class DB:
    def __init__(self):
        import psycopg2
        self.dir = tempfile.mkdtemp()
        subprocess.run([f"{PG}/initdb", "-D", self.dir, "-U", "postgres", "-A", "trust"], check=True, capture_output=True)
        subprocess.run([f"{PG}/pg_ctl", "-D", self.dir, "-o", f"-k {self.dir} -p 55433 -c listen_addresses=''", "-l",
                        f"{self.dir}/log", "-w", "start"], check=True, capture_output=True)
        self.c = psycopg2.connect(host=self.dir, port=55433, user="postgres", dbname="postgres")
        self.c.autocommit = True
        cur = self.c.cursor()
        cur.execute(open(os.path.join(HERE, "supabase_stub.sql")).read())
        cur.execute("""create or replace function auth.uid () returns uuid language sql stable as $$
            select nullif (coalesce (current_setting ('request.jwt.claim.sub', true),
                                     (nullif (current_setting ('request.jwt.claims', true), '')::json) ->> 'sub'), '')::uuid $$""")
        cur.execute(open(os.path.join(HERE, "..", "supabase", "schema.sql")).read())
        cur.execute("do $$ begin if not exists (select 1 from pg_roles where rolname='authenticator') then "
                    "create role authenticator login noinherit; end if; end $$; grant anon, authenticated to authenticator;")
        self.lock = threading.Lock()

    def as_user(self, uid, sql, args=()):
        """run as a signed-in member, with the database's rules (like Supabase's storage service does)"""
        import psycopg2
        with self.lock:
            cur = self.c.cursor()
            try:
                cur.execute("begin")
                cur.execute("set local role authenticated")
                cur.execute("select set_config('request.jwt.claim.sub', %s, true)", (uid,))
                cur.execute(sql, args)
                rows = cur.fetchall() if cur.description else cur.rowcount
                cur.execute("commit")
                return rows, None
            except psycopg2.Error as e:
                cur.execute("rollback")
                return None, str(e).splitlines()[0]

    def admin(self, sql, args=()):
        import psycopg2
        with self.lock:
            cur = self.c.cursor()
            try:
                cur.execute(sql, args)
                return (cur.fetchall() if cur.description else cur.rowcount), None
            except psycopg2.Error as e:
                return None, str(e).splitlines()[0]

    def stop(self):
        subprocess.run([f"{PG}/pg_ctl", "-D", self.dir, "-m", "immediate", "stop"], capture_output=True)


USERS = {}       # email -> (id, password)
REFRESH = {}     # refresh token -> user id
FILES = tempfile.mkdtemp()


def session(uid, email):
    rt = uuid.uuid4().hex
    REFRESH[rt] = (uid, email)
    return {"access_token": jwt({"sub": uid, "role": "authenticated", "exp": int(time.time()) + 3600}),
            "refresh_token": rt, "expires_in": 3600, "token_type": "bearer", "user": {"id": uid, "email": email}}


class Handler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        if os.environ.get("VERBOSE"): super().log_message(*a)

    def reply(self, code, obj=None, raw=None, ctype="application/json"):
        body = raw if raw is not None else (json.dumps(obj).encode() if obj is not None else b"")
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def body(self):
        n = int(self.headers.get("Content-Length") or 0)
        return self.rfile.read(n) if n else b""

    def user(self):
        a = self.headers.get("Authorization", "")
        c = claims_of(a[7:]) if a.startswith("Bearer ") else None
        return c.get("sub") if c and c.get("role") == "authenticated" else None

    def handle_any(self, method):
        if self.headers.get("apikey") != ANON_KEY:
            return self.reply(401, {"message": "Invalid API key"})
        path = self.path
        if path.startswith("/auth/v1/"):
            return self.auth(path[8:], json.loads(self.body() or b"{}"))
        if path.startswith("/rest/v1/"):
            return self.rest(method, path[8:])
        if path.startswith("/storage/v1/object/"):
            return self.storage(method, path[len("/storage/v1/object/"):])
        self.reply(404, {"message": "not found"})

    def auth(self, path, j):
        if path == "/signup":
            email, pw = j.get("email", "").lower(), j.get("password", "")
            if email in USERS: return self.reply(422, {"msg": "User already registered"})
            if len(pw) < 6: return self.reply(422, {"msg": "Password should be at least 6 characters"})
            uid = str(uuid.uuid4())
            _, err = DBI.admin("insert into auth.users (id, email, raw_user_meta_data) values (%s, %s, %s)",
                               (uid, email, json.dumps(j.get("data", {}))))
            if err: return self.reply(500, {"msg": "Database error saving new user", "detail": err})
            USERS[email] = (uid, pw)
            return self.reply(200, session(uid, email))
        if path.startswith("/token?grant_type=password"):
            u = USERS.get(j.get("email", "").lower())
            if not u or u[1] != j.get("password"): return self.reply(400, {"error_description": "Invalid login credentials"})
            return self.reply(200, session(u[0], j["email"].lower()))
        if path.startswith("/token?grant_type=refresh_token"):
            u = REFRESH.pop(j.get("refresh_token", ""), None)
            if not u: return self.reply(400, {"error_description": "Invalid Refresh Token"})
            return self.reply(200, session(*u))
        self.reply(404, {})

    def rest(self, method, path):
        data = self.body() if method in ("POST", "PATCH") else None
        req = urllib.request.Request(f"http://127.0.0.1:{PORT + 1}{path}", data=data, method=method)
        for h in ("Authorization", "Content-Type", "Prefer", "Accept"):
            if self.headers.get(h): req.add_header(h, self.headers[h])
        if not self.user(): req.add_header("Authorization", "Bearer " + ANON_KEY)
        try:
            with urllib.request.urlopen(req) as r:
                return self.reply(r.status, raw=r.read(), ctype=r.headers.get("Content-Type", "application/json"))
        except urllib.error.HTTPError as e:
            return self.reply(e.code, raw=e.read())

    def storage(self, method, rest):
        uid = self.user()
        if not uid: return self.reply(403, {"error": "Unauthorized", "message": "sign in"})
        if method == "POST":
            bucket, name = rest.split("/", 1)
            data = self.body()
            if len(data) > 50 * 1024 * 1024: return self.reply(413, {"error": "Payload too large"})
            _, err = DBI.as_user(uid, "insert into storage.objects (bucket_id, name, owner) values (%s, %s, %s)", (bucket, name, uid))
            if err: return self.reply(403, {"error": "Unauthorized", "message": "new row violates row-level security policy"})
            p = os.path.join(FILES, bucket, name)
            os.makedirs(os.path.dirname(p), exist_ok=True)
            open(p, "wb").write(data)
            return self.reply(200, {"Key": f"{bucket}/{name}"})
        if method == "GET" and rest.startswith("authenticated/"):
            bucket, name = rest[len("authenticated/"):].split("/", 1)
            rows, err = DBI.as_user(uid, "select 1 from storage.objects where bucket_id = %s and name = %s", (bucket, name))
            p = os.path.join(FILES, bucket, name)
            if err or not rows or not os.path.exists(p): return self.reply(400, {"error": "not_found", "message": "Object not found"})
            return self.reply(200, raw=open(p, "rb").read(), ctype="application/octet-stream")
        self.reply(404, {})

    def do_GET(self): self.handle_any("GET")
    def do_POST(self): self.handle_any("POST")
    def do_PATCH(self): self.handle_any("PATCH")
    def do_DELETE(self): self.handle_any("DELETE")


def main():
    global DBI, ANON_KEY
    DBI = DB()
    ANON_KEY = jwt({"role": "anon", "iss": "local"})
    conf = os.path.join(DBI.dir, "pgrst.conf")
    open(conf, "w").write(f'db-uri = "postgres://authenticator@/postgres?host={DBI.dir}&port=55433"\n'
                          f'db-schemas = "public"\ndb-anon-role = "anon"\njwt-secret = "{SECRET}"\nserver-port = {PORT + 1}\n'
                          f'server-host = "127.0.0.1"\n')
    pg = subprocess.Popen([PGRST, conf], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    open(os.path.join(HERE, "local_server.key"), "w").write(ANON_KEY)
    srv = ThreadingHTTPServer(("127.0.0.1", PORT), Handler)
    print(f"ready http://127.0.0.1:{PORT}", flush=True)
    try:
        srv.serve_forever()
    finally:
        pg.terminate()
        DBI.stop()
        shutil.rmtree(FILES, ignore_errors=True)


if __name__ == "__main__":
    main()
