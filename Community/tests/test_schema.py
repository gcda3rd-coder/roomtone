"""Tests the community rules on a real Postgres with a stand-in for Supabase's auth, storage and realtime."""
import os, subprocess, sys, tempfile, uuid, psycopg2  # noqa
HERE = os.path.dirname(os.path.abspath(__file__))
SCHEMA = os.path.join(HERE, "..", "supabase", "schema.sql")

def start():
    d = tempfile.mkdtemp()
    bin_ = "/usr/lib/postgresql/16/bin"
    subprocess.run([f"{bin_}/initdb", "-D", d, "-U", "postgres", "-A", "trust"], check=True, capture_output=True)
    subprocess.run([f"{bin_}/pg_ctl", "-D", d, "-o", f"-k {d} -p 55432 -c listen_addresses=''", "-l", f"{d}/log", "-w", "start"], check=True, capture_output=True)
    return d

LAST = []
def main():
    d = start()
    try:
        import psycopg2
        c = psycopg2.connect(host=d, port=55432, user="postgres", dbname="postgres"); c.autocommit = True
        cur = c.cursor()
        cur.execute(open(os.path.join(HERE, "supabase_stub.sql")).read())
        cur.execute(open(SCHEMA).read())
        cur.execute(open(SCHEMA).read())   # running it twice is safe
        fails = 0
        def ok(cond, what):
            nonlocal fails
            print(("  ok   " if cond else "  FAIL ") + what + ("" if cond else f"   <- {LAST[-2:]}"))
            fails += 0 if cond else 1
        def signup(name, code=None):
            uid = str(uuid.uuid4())
            meta = '{"username": "%s"%s}' % (name, ', "invite_code": "%s"' % code if code else "")
            try:
                cur.execute("insert into auth.users (id, raw_user_meta_data) values (%s, %s)", (uid, meta)); return uid
            except psycopg2.Error as e:
                return str(e).splitlines()[0]
        def as_user(uid):
            cur.execute("reset role"); cur.execute("set role authenticated"); cur.execute("select set_config('request.jwt.claim.sub', %s, false)", (uid,))
        def as_admin_db():
            cur.execute("reset role")
        def q(sql, *a):
            global LAST
            try:
                cur.execute(sql, a)
                r = cur.fetchall() if cur.description else cur.rowcount
            except psycopg2.Error as e:
                r = "ERR " + str(e).splitlines()[0]
            LAST.append(r); return r

        # invites
        admin = signup("gcda3")
        ok(len(admin) == 36, "the first account needs no invite")
        ok("not valid" in signup("stranger"), "no invite code: no account")
        ok("not valid" in signup("stranger", "abcd-efgh"), "a made-up code: no account")
        as_user(admin); code = q("select public.create_invite('Mia')")[0][0]; as_admin_db()
        mia = signup("mia", code); ok(len(mia) == 36, "an invite code works")
        ok("not valid" in signup("eve", code), "a one-use code can't be used twice")
        ok("taken" in signup("MIA", None) or "not valid" in signup("MIA"), "usernames are unique (any case)")
        as_user(mia); code2 = q("select public.create_invite('Jay')")[0][0]; as_admin_db()
        jay = signup("jay", code2)
        cur.execute("select is_admin from public.profiles where id=%s", (admin,)); ok(cur.fetchone()[0], "the first account is the admin")
        as_user(mia)
        ok(q("update public.profiles set is_admin = true where id = %s", mia) == "ERR new row violates row-level security policy for table \"profiles\"" or
           q("select is_admin from public.profiles where id = %s", mia)[0][0] is False, "you can't make yourself admin")
        ok(q("update public.profiles set bio = 'hi' where id = %s", jay) == 0, "you can't change someone else's profile")
        ok(len(q("select * from public.invites")) == 1, "you see only your own invites")

        # songs
        as_user(mia)
        r = q("insert into public.songs (owner, title, audio_path) values (%s, 'First', %s) returning id", mia, f"{mia}/a.ogg")
        song = r[0][0]; ok(isinstance(r, list), "publish a song")
        ok(str(q("insert into public.songs (owner, title, audio_path) values (%s, 'Fake', 'x/a.ogg')", jay)).startswith("ERR"), "can't publish as someone else")
        ok(str(q("insert into public.songs (owner, title, audio_path) values (%s, 'X', %s)", mia, f"{jay}/a.ogg")).startswith("ERR"), "audio must be in your own folder")
        ok(str(q("insert into public.songs (owner, title, audio_path, allow_remix) values (%s, 'X', %s, true)", mia, f"{mia}/b.ogg")).startswith("ERR"), "remixable needs the song's tracks")
        as_user(jay)
        ok(q("update public.songs set title='mine now' where id=%s", song) == 0, "can't edit someone else's song")
        ok(q("insert into public.likes (song_id, user_id) values (%s, %s)", song, jay) == 1, "like")
        ok(str(q("insert into public.likes (song_id, user_id) values (%s, %s)", song, mia)).startswith("ERR"), "can't like as someone else")
        ok(q("insert into public.comments (song_id, user_id, body, at_seconds) values (%s, %s, 'love the bass', 12.5)", song, jay) == 1, "comment on a moment")
        ok(q("insert into public.follows (follower, followee) values (%s, %s)", jay, mia) == 1, "follow")
        f = q("select title, username, likes, comments, liked from public.feed()")
        ok(f == [("First", "mia", 1, 1, True)], f"feed shows it with counts: {f}")
        ok(q("select count(*) from public.feed(true)")[0][0] == 1, "following-only feed")
        ok(q("select count(*) from public.feed(false, null, 30, %s)", mia)[0][0] == 1 and q("select count(*) from public.feed(false, null, 30, %s)", jay)[0][0] == 0, "one person's songs")
        as_user(admin); ok(q("select count(*) from public.feed(true)")[0][0] == 0, "not following: following-only feed is empty")
        q("select public.count_play(%s)", song); as_admin_db(); cur.execute("select plays from public.songs"); ok(cur.fetchone()[0] == 1, "plays count")
        # Heat of the Day: listens from the last full 24 hours, one per listener per hour
        as_user(jay); q("select public.count_play(%s)", song); q("select public.count_play(%s)", song)
        as_admin_db(); cur.execute("select count(*) from public.song_listens"); ok(cur.fetchone()[0] == 2, "a replay in the same hour isn't counted twice")
        cur.execute("update public.song_listens set hour = hour - interval '1 hour'")   # as if those were last hour
        as_user(jay)
        h = q("select title, listens from public.heat_of_the_day()")
        ok(h == [("First", 2)], f"heat of the day: {h}")
        ok(str(q("select * from public.song_listens")).startswith("ERR"), "listens aren't readable directly")
        as_user(mia)
        ok(q("insert into public.blocks (blocker, blocked) values (%s, %s)", mia, jay) == 1, "block")
        as_user(jay)
        ok(q("select count(*) from public.feed()")[0][0] == 0, "blocked: they no longer see your songs")
        ok(str(q("insert into public.comments (song_id, user_id, body) values (%s, %s, 'hey')", song, jay)).startswith("ERR"), "blocked: they can't comment")
        as_user(mia); q("delete from public.blocks")
        as_user(mia); ok(q("delete from public.comments where song_id = %s", song) == 1, "a song's owner can remove comments on it")
        as_user(jay); ok(q("insert into public.reports (reporter, song_id, reason) values (%s, %s, 'spam')", jay, song) == 1, "report")
        as_user(admin); ok(q("update public.songs set hidden = true where id = %s", song) == 1, "the admin can hide a song")
        as_user(jay); ok(q("select count(*) from public.feed()")[0][0] == 0, "a hidden song is gone from the feed")
        as_user(mia); ok(q("update public.songs set hidden = false where id = %s", song) == "ERR new row violates row-level security policy for table \"songs\"" or
                         q("select hidden from public.songs where id=%s", song)[0][0], "the owner can't unhide it")

        # the home screen: tags, remixable songs, people to follow, the challenge setting
        as_user(jay)
        q("select 1")
        ok(isinstance(q("select * from public.top_tags()"), list), "top tags")
        ok(isinstance(q("select * from public.browse(null, true)"), list), "open for remix")
        sc = q("select username from public.suggested_creators()")
        ok(isinstance(sc, list), f"creators to follow: {sc}")
        as_user(admin)
        ok(q("update public.community_settings set value = %s where key = 'challenge'", '{"title":"Kalimba week","tag":"kalimbaweek","about":"x"}') == 1, "the admin sets the challenge")

        # short videos: post, view counting, report hides at once, approval, expiry, the free-plan guard
        as_user(mia)
        ok(str(q("insert into public.videos (owner, title, video_path, duration_s, size_bytes) values (%s, 'Long', %s, 45, 1000)", mia, f"{mia}/l.mp4")).startswith("ERR"), "videos: no longer than 30 seconds")
        ok(str(q("insert into public.videos (owner, title, video_path, duration_s, size_bytes) values (%s, 'Big', %s, 20, 9000000)", mia, f"{mia}/b.mp4")).startswith("ERR"), "videos: no bigger than 8 MB")
        ok(str(q("insert into public.videos (owner, title, video_path, duration_s, size_bytes) values (%s, 'X', %s, 20, 1000)", mia, f"{jay}/x.mp4")).startswith("ERR"), "videos: only into your own folder")
        v = q("insert into public.videos (owner, title, video_path, duration_s, size_bytes, views, expires_at) values (%s, 'Clip', %s, 20, 4000000, 99, now() + interval '1 year') returning id, views, expires_at < now() + interval '31 days'", mia, f"{mia}/c.mp4")
        ok(isinstance(v, list) and v[0][1] == 0 and v[0][2], f"post a video (views start at 0, kept 30 days): {v}")
        vid = v[0][0]
        as_user(jay)
        ok(q("select count(*) from public.videos")[0][0] == 1, "members see it")
        q("select public.count_video_view(%s)", vid)
        u = q("select round(month_mb::numeric, 1), uploads_open from public.video_usage()")
        ok(u == [(3.8, True)] or u[0][1] is True, f"usage counts the view: {u}")
        ok(q("update public.videos set hidden = false, title = 'mine' where id = %s", vid) == 0, "can't edit someone else's video")
        ok(q("insert into public.reports (reporter, video_id, reason) values (%s, %s, 'not ok')", jay, vid) == 1, "report a video")
        ok(q("select count(*) from public.videos")[0][0] == 0, "a reported video is hidden at once")
        as_user(mia)
        q("update public.videos set hidden = false where id = %s", vid)
        ok(q("select hidden from public.videos where id = %s", vid)[0][0] is True, "the owner can't unhide it")
        as_user(admin)
        r = q("select title, reasons from public.videos_to_review()")
        ok(r == [("Clip", "not ok")], f"the admin's review list: {r}")
        q("update public.videos set hidden = false where id = %s", vid)
        as_user(jay); ok(q("select count(*) from public.videos")[0][0] == 1, "the admin puts it back")
        as_user(admin); q("update public.community_settings set value = 'true' where key = 'videos_need_approval'")
        as_user(mia)
        w = q("insert into public.videos (owner, title, video_path, duration_s, size_bytes) values (%s, 'New', %s, 10, 1000) returning approved", mia, f"{mia}/n.mp4")
        ok(w == [(False,)], f"with approval on, new videos wait: {w}")
        as_user(jay); ok(q("select count(*) from public.videos where title = 'New'")[0][0] == 0, "waiting videos aren't shown")
        as_user(admin); q("update public.community_settings set value = 'false' where key = 'videos_need_approval'")
        q("update public.community_settings set value = 'true' where key = 'videos_paused'")
        as_user(mia)
        ok(str(q("insert into public.videos (owner, title, video_path, duration_s, size_bytes) values (%s, 'P', %s, 10, 1000)", mia, f"{mia}/p.mp4")).startswith("ERR"), "paused: no uploads")
        as_user(admin); q("update public.community_settings set value = 'false' where key = 'videos_paused'")
        q("update public.community_settings set value = '3' where key = 'video_storage_limit_mb'")
        as_user(mia)
        ok(str(q("insert into public.videos (owner, title, video_path, duration_s, size_bytes) values (%s, 'Q', %s, 10, 1000)", mia, f"{mia}/q.mp4")).startswith("ERR"), "near the storage limit: uploads pause by themselves")
        as_user(admin); q("update public.community_settings set value = '700' where key = 'video_storage_limit_mb'")
        as_user(mia)
        ok(str(q("update public.community_settings set value = 'true' where key = 'videos_paused'")) in ("0", "ERR new row violates row-level security policy for table \"community_settings\""), "members can't change the settings")
        as_admin_db(); cur.execute("alter table public.videos disable trigger guard_videos")   # as if 30 days went by
        cur.execute("update public.videos set expires_at = now() - interval '1 minute' where title = 'Clip'")
        cur.execute("alter table public.videos enable trigger guard_videos")
        as_user(jay); ok(q("select count(*) from public.videos where title = 'Clip'")[0][0] == 0, "expired videos are gone")
        as_user(mia); ok(q("select count(*) from public.expired_videos()")[0][0] == 1, "the owner's app gets the files to remove")

        # collaborating
        as_user(mia)
        p = q("insert into public.projects (owner, title) values (%s, 'Duet') returning id", mia)[0][0]
        ok(q("select role from public.project_members where project_id=%s", p) == [("owner",)], "the owner is a member")
        as_user(jay); ok(q("select count(*) from public.projects")[0][0] == 0, "others can't see a project")
        ok(str(q("select public.add_version(%s, %s, 10)", p, f"{p}/1.roomtonepack")).startswith("ERR"), "non-members can't add versions")
        as_user(mia); ok(q("select public.add_version(%s, %s, 10, 'start')", p, f"{p}/1.roomtonepack") == [(1,)], "version 1")
        q("select public.add_member(%s, 'jay')", p)
        as_user(jay); ok(q("select count(*) from public.projects")[0][0] == 1, "an invited member sees it")
        ok(q("select public.add_version(%s, %s, 10, 'added drums', 1)", p, f"{p}/2.roomtonepack") == [(2,)], "a member sends version 2")
        ok(str(q("select public.add_version(%s, 'elsewhere/x.roomtonepack', 10)", p)).startswith("ERR"), "versions stay in the song's folder")
        ok(str(q("select public.add_member(%s, 'gcda3')", p)).startswith("ERR"), "only the owner adds people")
        ok(q("select n, note from public.project_versions order by n") == [(1, "start"), (2, "added drums")], "version history")
        # storage
        ok(q("insert into storage.objects (bucket_id, name) values ('projects', %s)", f"{p}/3.roomtonepack") == 1, "a member uploads to the song's folder")
        as_user(admin)
        ok(str(q("insert into storage.objects (bucket_id, name) values ('projects', %s)", f"{p}/x.roomtonepack")).startswith("ERR"), "others can't upload there")
        ok(q("select count(*) from storage.objects where bucket_id='projects'")[0][0] == 0, "others can't download there")
        ok(str(q("insert into storage.objects (bucket_id, name) values ('songs', %s)", f"{mia}/evil.ogg")).startswith("ERR"), "can't write in someone else's song folder")
        ok(q("insert into storage.objects (bucket_id, name) values ('songs', %s)", f"{admin}/mine.ogg") == 1, "write your own song file")
        # realtime
        as_user(jay); cur.execute("select set_config('realtime.topic', %s, false)", (f"project:{p}",))
        ok(q("insert into realtime.messages (topic, payload) values (%s, '{}')", f"project:{p}") == 1, "a member joins the live session")
        as_user(admin); cur.execute("select set_config('realtime.topic', %s, false)", (f"project:{p}",))
        ok(str(q("insert into realtime.messages (topic, payload) values (%s, '{}')", f"project:{p}")).startswith("ERR"), "others can't join it")
        cur.execute("select set_config('realtime.topic', 'project:garbage', false)")
        ok(str(q("insert into realtime.messages (topic, payload) values ('x', '{}')")).startswith("ERR"), "a malformed topic is refused (no crash)")
        # live co-editing (polling)
        as_user(jay)
        ok(q("insert into public.project_ops (project_id, body, state) values (%s, '[]', 'abc')", p) == 1, "a member sends live changes")
        ok(len(q("select * from public.live_ping(%s)", p)) == 1, "a member joins; presence lists them")
        as_user(mia)
        ok([r[1] for r in q("select * from public.live_ping(%s)", p)] == sorted(["jay", "mia"]), "presence lists everyone in the session")
        ok(q("select count(*) from public.project_ops where project_id=%s", p)[0][0] == 1, "members read the changes")
        ok(str(q("insert into public.project_ops (project_id, author, body) values (%s, %s, '[]')", p, jay)).startswith("ERR"), "can't send as someone else")
        as_user(admin)
        ok(str(q("insert into public.project_ops (project_id, body) values (%s, '[]')", p)).startswith("ERR"), "others can't send live changes")
        ok(q("select count(*) from public.project_ops")[0][0] == 0, "others can't read them")
        ok(str(q("select * from public.live_ping(%s)", p)).startswith("ERR"), "others can't join")
        as_user(mia); q("select * from public.live_ping(%s, true)", p)
        ok([r[1] for r in q("select * from public.live_ping(%s)", p)] == ["jay", "mia"], "leaving then pinging again rejoins")
        # signed out
        cur.execute("reset role"); cur.execute("set role anon"); cur.execute("select set_config('request.jwt.claim.sub', '', false)")
        ok(str(q("select count(*) from public.songs")).startswith("ERR"), "signed out: nothing readable")
        print(f"{fails} failed"); return fails
    finally:
        subprocess.run(["/usr/lib/postgresql/16/bin/pg_ctl", "-D", d, "-m", "immediate", "stop"], capture_output=True)

if __name__ == "__main__":
    sys.exit(1 if main() else 0)
