-- Roomtone Community: the database for publishing songs, the feed, likes, comments, follows, collaborating on
-- songs (shared projects with versions), remixes and live sessions.
--
-- Invite-only: signing up needs an invite code (the very first account needs none and becomes the admin).
-- Every table has row-level security: the app only ever uses the public "anon" key, and what each person may
-- read or change is decided here, by who they are signed in as. Never put the service_role key in the app.
--
-- Run it once in Supabase: SQL Editor > New query > paste this file > Run. Running it again is safe.

create extension if not exists pgcrypto;

-- ---------------------------------------------------------------- people

create table if not exists public.profiles (
    id           uuid primary key references auth.users (id) on delete cascade,
    username     text not null unique check (username ~ '^[a-z0-9_]{3,24}$'),
    display_name text not null default '' check (length (display_name) <= 60),
    bio          text not null default '' check (length (bio) <= 500),
    avatar_path  text,
    is_admin     boolean not null default false,
    invited_by   uuid references public.profiles (id) on delete set null,
    created_at   timestamptz not null default now ()
);

create table if not exists public.invites (
    code       text primary key,
    created_by uuid references public.profiles (id) on delete cascade,
    note       text not null default '' check (length (note) <= 100),   -- who it's for (only its maker sees it)
    max_uses   int not null default 1 check (max_uses between 1 and 50),
    uses       int not null default 0,
    expires_at timestamptz not null default now () + interval '30 days',
    created_at timestamptz not null default now ()
);

-- a new account: checks the invite code and makes the profile. Runs inside Supabase's sign-up, so a bad
-- code means no account at all.
create or replace function public.handle_new_user () returns trigger
language plpgsql security definer set search_path = public as $$
declare
    code_in  text := lower (trim (coalesce (new.raw_user_meta_data ->> 'invite_code', '')));
    uname    text := lower (trim (coalesce (new.raw_user_meta_data ->> 'username', '')));
    inviter  uuid;
    first_one boolean := not exists (select 1 from public.profiles);
begin
    if uname !~ '^[a-z0-9_]{3,24}$' then
        raise exception 'Choose a username of 3-24 letters, numbers or _';
    end if;
    if exists (select 1 from public.profiles where username = uname) then
        raise exception 'That username is taken';
    end if;
    if not first_one then
        update public.invites set uses = uses + 1
         where code = code_in and uses < max_uses and expires_at > now ()
        returning created_by into inviter;
        if not found then
            raise exception 'That invite code is not valid (used up, expired or mistyped)';
        end if;
    end if;
    insert into public.profiles (id, username, display_name, is_admin, invited_by)
    values (new.id, uname, coalesce (new.raw_user_meta_data ->> 'display_name', uname), first_one, inviter);
    return new;
end $$;

drop trigger if exists on_auth_user_created on auth.users;
create trigger on_auth_user_created after insert on auth.users for each row execute function public.handle_new_user ();

-- members make invite codes for friends (up to 10 unused at a time; the admin as many as they like)
create or replace function public.create_invite (for_whom text default '', n_uses int default 1) returns text
language plpgsql security definer set search_path = public as $$
declare
    me   public.profiles;
    code text;
begin
    select * into me from public.profiles where id = auth.uid ();
    if me.id is null then raise exception 'Sign in first'; end if;
    if not me.is_admin and (select count (*) from public.invites
                             where created_by = me.id and uses < max_uses and expires_at > now ()) >= 10 then
        raise exception 'You have 10 unused invites already';
    end if;
    code := lower (substr (encode (gen_random_bytes (6), 'hex'), 1, 4) || '-' || substr (encode (gen_random_bytes (6), 'hex'), 1, 4));
    insert into public.invites (code, created_by, note, max_uses)
    values (code, me.id, left (coalesce (for_whom, ''), 100), case when me.is_admin then greatest (1, least (n_uses, 50)) else 1 end);
    return code;
end $$;

create table if not exists public.follows (
    follower   uuid references public.profiles (id) on delete cascade,
    followee   uuid references public.profiles (id) on delete cascade,
    created_at timestamptz not null default now (),
    primary key (follower, followee),
    check (follower <> followee)
);

create table if not exists public.blocks (
    blocker uuid references public.profiles (id) on delete cascade,
    blocked uuid references public.profiles (id) on delete cascade,
    primary key (blocker, blocked),
    check (blocker <> blocked)
);

-- ---------------------------------------------------------------- songs, likes, comments

create table if not exists public.songs (
    id           uuid primary key default gen_random_uuid (),
    owner        uuid not null references public.profiles (id) on delete cascade,
    title        text not null check (length (title) between 1 and 100),
    description  text not null default '' check (length (description) <= 2000),
    tags         text[] not null default '{}' check (cardinality (tags) <= 10),
    audio_path   text not null,                  -- in the "songs" bucket: <owner>/<file>.ogg
    duration_s   real not null default 0,
    bpm          real,
    song_key     text,
    allow_remix  boolean not null default false,
    project_path text,                           -- the whole song (its tracks), for remixes: <owner>/<file>.roomtonepack
    remix_of     uuid references public.songs (id) on delete set null,
    plays        int not null default 0,
    hidden       boolean not null default false, -- hidden by the admin after a report
    created_at   timestamptz not null default now (),
    check (not allow_remix or project_path is not null)
);
alter table public.songs add column if not exists cover_path text;   -- the album cover, in the "songs" bucket: <owner>/<id>-cover.jpg
create index if not exists songs_owner_idx on public.songs (owner, created_at desc);
create index if not exists songs_created_idx on public.songs (created_at desc);

create table if not exists public.likes (
    song_id    uuid references public.songs (id) on delete cascade,
    user_id    uuid references public.profiles (id) on delete cascade,
    created_at timestamptz not null default now (),
    primary key (song_id, user_id)
);

create table if not exists public.comments (
    id         uuid primary key default gen_random_uuid (),
    song_id    uuid not null references public.songs (id) on delete cascade,
    user_id    uuid not null references public.profiles (id) on delete cascade,
    body       text not null check (length (trim (body)) between 1 and 1000),
    at_seconds real check (at_seconds >= 0),     -- a comment on a moment in the song
    created_at timestamptz not null default now ()
);
create index if not exists comments_song_idx on public.comments (song_id, created_at);

create table if not exists public.reports (
    id         uuid primary key default gen_random_uuid (),
    reporter   uuid not null references public.profiles (id) on delete cascade,
    song_id    uuid references public.songs (id) on delete cascade,
    comment_id uuid references public.comments (id) on delete cascade,
    user_id    uuid references public.profiles (id) on delete cascade,
    reason     text not null check (length (reason) between 1 and 500),
    resolved   boolean not null default false,
    created_at timestamptz not null default now ()
);

create or replace function public.count_play (song uuid) returns void
language sql security definer set search_path = public as $$
    update public.songs set plays = plays + 1 where id = song and not hidden;
$$;

-- is there a block between two people (either way)? Each person only sees their own blocks, so this looks for them.
create or replace function public.blocked_between (a uuid, b uuid) returns boolean
language sql stable security definer set search_path = public as $$
    select exists (select 1 from public.blocks where (blocker = a and blocked = b) or (blocker = b and blocked = a));
$$;

-- you can comment on a song you can see whose owner hasn't blocked you (or you them)
create or replace function public.can_comment (song uuid) returns boolean
language sql stable security definer set search_path = public as $$
    select exists (select 1 from public.songs s where s.id = song and not s.hidden and not public.blocked_between (s.owner, auth.uid ()));
$$;

-- the feed: newest songs, everyone's or only from people you follow, without anyone you blocked (or who blocked you)
drop function if exists public.feed (boolean, timestamptz, int);
create or replace function public.feed (following_only boolean default false, before timestamptz default null, n int default 30,
                                        only_user uuid default null)
returns table (id uuid, owner uuid, username text, display_name text, title text, description text, tags text[],
               audio_path text, duration_s real, bpm real, song_key text, allow_remix boolean, project_path text,
               remix_of uuid, remix_of_title text, remix_of_username text, plays int, created_at timestamptz,
               likes bigint, comments bigint, liked boolean)
language sql stable security invoker set search_path = public as $$
    select s.id, s.owner, p.username, p.display_name, s.title, s.description, s.tags, s.audio_path, s.duration_s, s.bpm,
           s.song_key, s.allow_remix, s.project_path, s.remix_of, o.title, op.username, s.plays, s.created_at,
           (select count (*) from public.likes l where l.song_id = s.id),
           (select count (*) from public.comments c where c.song_id = s.id),
           exists (select 1 from public.likes l where l.song_id = s.id and l.user_id = auth.uid ())
      from public.songs s
      join public.profiles p on p.id = s.owner
      left join public.songs o on o.id = s.remix_of
      left join public.profiles op on op.id = o.owner
     where not s.hidden
       and (before is null or s.created_at < before)
       and (only_user is null or s.owner = only_user)
       and (not following_only or s.owner = auth.uid ()
            or exists (select 1 from public.follows f where f.follower = auth.uid () and f.followee = s.owner))
       and not public.blocked_between (auth.uid (), s.owner)
     order by s.created_at desc
     limit least (greatest (n, 1), 100);
$$;

-- ---------------------------------------------------------------- collaborating on a song

create table if not exists public.projects (
    id         uuid primary key default gen_random_uuid (),
    owner      uuid not null references public.profiles (id) on delete cascade,
    title      text not null check (length (title) between 1 and 100),
    bpm        real,
    song_key   text,
    created_at timestamptz not null default now (),
    updated_at timestamptz not null default now ()
);

create table if not exists public.project_members (
    project_id uuid references public.projects (id) on delete cascade,
    user_id    uuid references public.profiles (id) on delete cascade,
    role       text not null default 'editor' check (role in ('owner', 'editor', 'viewer')),
    added_at   timestamptz not null default now (),
    primary key (project_id, user_id)
);

create table if not exists public.project_versions (
    id         uuid primary key default gen_random_uuid (),
    project_id uuid not null references public.projects (id) on delete cascade,
    n          int not null,                      -- 1, 2, 3 ...
    base       int,                               -- the version this one was made from
    author     uuid not null references public.profiles (id) on delete cascade,
    note       text not null default '' check (length (note) <= 500),
    pack_path  text not null,                     -- in the "projects" bucket: <project>/<n>.roomtonepack
    size_bytes bigint not null default 0,
    created_at timestamptz not null default now (),
    unique (project_id, n)
);

create or replace function public.is_member (p uuid, editing boolean default false) returns boolean
language sql stable security definer set search_path = public as $$
    select exists (select 1 from public.project_members m
                    where m.project_id = p and m.user_id = auth.uid () and (not editing or m.role in ('owner', 'editor')));
$$;

create or replace function public.project_owner_member () returns trigger
language plpgsql security definer set search_path = public as $$
begin
    insert into public.project_members (project_id, user_id, role) values (new.id, new.owner, 'owner') on conflict do nothing;
    return new;
end $$;
drop trigger if exists on_project_created on public.projects;
create trigger on_project_created after insert on public.projects for each row execute function public.project_owner_member ();

-- invite someone (by username) into a project you own
create or replace function public.add_member (p uuid, who text, as_role text default 'editor') returns void
language plpgsql security definer set search_path = public as $$
declare target uuid;
begin
    if not exists (select 1 from public.projects where id = p and owner = auth.uid ()) then
        raise exception 'Only the song''s owner can add people';
    end if;
    if as_role not in ('editor', 'viewer') then raise exception 'Role must be editor or viewer'; end if;
    select id into target from public.profiles where username = lower (trim (who));
    if target is null then raise exception 'No member called %', who; end if;
    if public.blocked_between (target, auth.uid ()) then
        raise exception 'No member called %', who;
    end if;
    insert into public.project_members (project_id, user_id, role) values (p, target, as_role)
    on conflict (project_id, user_id) do update set role = excluded.role;
end $$;

-- a new version: numbered here so two people sending at once can't both be "version 5"
create or replace function public.add_version (p uuid, pack text, size_bytes bigint, note text default '', base int default null)
returns int
language plpgsql security definer set search_path = public as $$
declare next_n int;
begin
    if not public.is_member (p, true) then raise exception 'You can''t change this song'; end if;
    if pack not like p::text || '/%' then raise exception 'The file must be in this song''s folder'; end if;
    perform 1 from public.projects where id = p for update;   -- one at a time
    select coalesce (max (n), 0) + 1 into next_n from public.project_versions where project_id = p;
    insert into public.project_versions (project_id, n, base, author, note, pack_path, size_bytes)
    values (p, next_n, base, auth.uid (), left (coalesce (note, ''), 500), pack, size_bytes);
    update public.projects set updated_at = now () where id = p;
    return next_n;
end $$;

-- ---------------------------------------------------------------- row-level security

alter table public.profiles enable row level security;
alter table public.invites enable row level security;
alter table public.follows enable row level security;
alter table public.blocks enable row level security;
alter table public.songs enable row level security;
alter table public.likes enable row level security;
alter table public.comments enable row level security;
alter table public.reports enable row level security;
alter table public.projects enable row level security;
alter table public.project_members enable row level security;
alter table public.project_versions enable row level security;

create or replace function public.am_admin () returns boolean
language sql stable security definer set search_path = public as $$
    select coalesce ((select is_admin from public.profiles where id = auth.uid ()), false);
$$;

do $$ declare t text; p record;
begin   -- start clean, so running this file again replaces the policies
    for p in select policyname, tablename from pg_policies where schemaname = 'public' loop
        execute format ('drop policy if exists %I on public.%I', p.policyname, p.tablename);
    end loop;
end $$;

-- members see each other; you change only your own profile (and can't make yourself admin)
create policy "profiles read" on public.profiles for select to authenticated using (true);
create policy "profiles update own" on public.profiles for update to authenticated
    using (id = auth.uid ()) with check (id = auth.uid ());

create policy "invites mine" on public.invites for select to authenticated using (created_by = auth.uid () or public.am_admin ());
create policy "invites delete mine" on public.invites for delete to authenticated using (created_by = auth.uid ());

create policy "follows read" on public.follows for select to authenticated using (true);
create policy "follows add" on public.follows for insert to authenticated with check (follower = auth.uid ());
create policy "follows remove" on public.follows for delete to authenticated using (follower = auth.uid ());

create policy "blocks mine" on public.blocks for select to authenticated using (blocker = auth.uid ());
create policy "blocks add" on public.blocks for insert to authenticated with check (blocker = auth.uid ());
create policy "blocks remove" on public.blocks for delete to authenticated using (blocker = auth.uid ());

create policy "songs read" on public.songs for select to authenticated
    using ((not hidden or owner = auth.uid () or public.am_admin ()) and not public.blocked_between (owner, auth.uid ()));
create policy "songs publish" on public.songs for insert to authenticated
    with check (owner = auth.uid () and not hidden and plays = 0 and audio_path like auth.uid ()::text || '/%'
                and (project_path is null or project_path like auth.uid ()::text || '/%'));
create policy "songs edit own" on public.songs for update to authenticated
    using (owner = auth.uid () or public.am_admin ()) with check (owner = auth.uid () or public.am_admin ());
create policy "songs delete own" on public.songs for delete to authenticated using (owner = auth.uid () or public.am_admin ());

create policy "likes read" on public.likes for select to authenticated using (true);
create policy "likes add" on public.likes for insert to authenticated with check (user_id = auth.uid ());
create policy "likes remove" on public.likes for delete to authenticated using (user_id = auth.uid ());

create policy "comments read" on public.comments for select to authenticated using (true);
create policy "comments add" on public.comments for insert to authenticated
    with check (user_id = auth.uid () and public.can_comment (song_id));
create policy "comments remove" on public.comments for delete to authenticated
    using (user_id = auth.uid () or public.am_admin ()
           or exists (select 1 from public.songs s where s.id = song_id and s.owner = auth.uid ()));

create policy "reports add" on public.reports for insert to authenticated with check (reporter = auth.uid ());
create policy "reports admin" on public.reports for select to authenticated using (public.am_admin () or reporter = auth.uid ());
create policy "reports resolve" on public.reports for update to authenticated using (public.am_admin ());

create policy "projects read" on public.projects for select to authenticated using (owner = auth.uid () or public.is_member (id));
create policy "projects create" on public.projects for insert to authenticated with check (owner = auth.uid ());
create policy "projects edit" on public.projects for update to authenticated using (owner = auth.uid ()) with check (owner = auth.uid ());
create policy "projects delete" on public.projects for delete to authenticated using (owner = auth.uid ());

create policy "members read" on public.project_members for select to authenticated using (public.is_member (project_id));
create policy "members remove" on public.project_members for delete to authenticated
    using (role <> 'owner' and (user_id = auth.uid ()   -- leave
           or exists (select 1 from public.projects p where p.id = project_id and p.owner = auth.uid ())));

create policy "versions read" on public.project_versions for select to authenticated using (public.is_member (project_id));

-- what members may not change themselves: who's admin, who invited whom; a song's owner, plays and hidden flag
-- (only the admin hides; plays only through count_play)
create or replace function public.guard_columns () returns trigger
language plpgsql set search_path = public as $$   -- runs as the person (not definer), so current_user tells who
begin
    if current_user <> 'authenticated' then return new; end if;   -- our own functions (count_play) may
    if tg_table_name = 'profiles' then
        new.is_admin := old.is_admin; new.invited_by := old.invited_by; new.id := old.id;
    elsif tg_table_name = 'songs' then
        new.owner := old.owner; new.plays := old.plays; new.created_at := old.created_at;
        if not public.am_admin () then new.hidden := old.hidden; end if;
    end if;
    return new;
end $$;
drop trigger if exists guard_profiles on public.profiles;
create trigger guard_profiles before update on public.profiles for each row execute function public.guard_columns ();
drop trigger if exists guard_songs on public.songs;
create trigger guard_songs before update on public.songs for each row execute function public.guard_columns ();

-- nothing for "anon": signed-out visitors can't read anything
revoke all on all tables in schema public from anon;
grant select, insert, update, delete on all tables in schema public to authenticated;
revoke execute on all functions in schema public from public, anon;
grant execute on function public.create_invite (text, int), public.count_play (uuid),
      public.feed (boolean, timestamptz, int, uuid), public.add_member (uuid, text, text),
      public.add_version (uuid, text, bigint, text, int), public.is_member (uuid, boolean), public.am_admin (),
      public.blocked_between (uuid, uuid), public.can_comment (uuid) to authenticated;

-- ---------------------------------------------------------------- files (Storage)
-- songs/<user>/...       finished songs (compressed) and remixable song files: members read, you write your own
-- projects/<project>/... collab versions: only the song's members
-- avatars/<user>/...     profile pictures

insert into storage.buckets (id, name, public, file_size_limit)
values ('songs', 'songs', false, 52428800), ('projects', 'projects', false, 52428800), ('avatars', 'avatars', false, 2097152)
on conflict (id) do update set public = false, file_size_limit = excluded.file_size_limit;

do $$ declare p record;
begin
    for p in select policyname from pg_policies where schemaname = 'storage' and tablename = 'objects' and policyname like 'roomtone %' loop
        execute format ('drop policy if exists %I on storage.objects', p.policyname);
    end loop;
end $$;

create policy "roomtone read songs" on storage.objects for select to authenticated using (bucket_id in ('songs', 'avatars'));
create policy "roomtone write own songs" on storage.objects for insert to authenticated
    with check (bucket_id in ('songs', 'avatars') and (storage.foldername (name))[1] = auth.uid ()::text);
create policy "roomtone delete own songs" on storage.objects for delete to authenticated
    using (bucket_id in ('songs', 'avatars') and (storage.foldername (name))[1] = auth.uid ()::text);

create policy "roomtone read projects" on storage.objects for select to authenticated
    using (bucket_id = 'projects' and public.is_member (((storage.foldername (name))[1])::uuid));
create policy "roomtone write projects" on storage.objects for insert to authenticated
    with check (bucket_id = 'projects' and public.is_member (((storage.foldername (name))[1])::uuid, true));

-- ---------------------------------------------------------------- live sessions (Realtime)
-- Live co-editing uses a private Realtime channel per song, "project:<id>": only its members may join.
create or replace function public.is_member_topic (topic text, editing boolean default false) returns boolean
language plpgsql stable security definer set search_path = public as $$
begin
    if topic !~ '^project:[0-9a-f-]{36}$' then return false; end if;
    return public.is_member (substr (topic, 9)::uuid, editing);
end $$;
grant execute on function public.is_member_topic (text, boolean) to authenticated;
-- (Supabase keeps row-level security on realtime.messages already; on projects where this role may not change it, the
-- live session still works: it uses the polling tables below.)
do $$ begin
    if exists (select 1 from information_schema.tables where table_schema = 'realtime' and table_name = 'messages') then
        begin
            execute 'drop policy if exists "roomtone live members" on realtime.messages';
            execute $p$create policy "roomtone live members" on realtime.messages for all to authenticated
                       using (public.is_member_topic (realtime.topic ()))
                       with check (public.is_member_topic (realtime.topic (), true))$p$;
        exception when insufficient_privilege then
            raise notice 'realtime.messages: no permission to add the policy (not needed: live sessions use project_ops)';
        end;
    end if;
end $$;

-- ---------------------------------------------------------------- live co-editing (polling: works on any plan)
-- Everyone in a song's live session sends their changes here about once a second and reads the others'.
-- kind: 'ops' (a batch of changes), 'need_snapshot' (my copy is out of step), 'snapshot' (a whole copy: body is
-- its storage path). state is the sender's song fingerprint after its changes. Rows older than a day are cleared.
create table if not exists public.project_ops (
    id         bigserial primary key,
    project_id uuid not null references public.projects (id) on delete cascade,
    author     uuid not null default auth.uid () references auth.users (id) on delete cascade,
    kind       text not null default 'ops' check (kind in ('ops', 'need_snapshot', 'snapshot')),
    body       text not null default '' check (length (body) <= 1048576),
    state      text not null default '' check (length (state) <= 64),
    client     text not null default '' check (length (client) <= 40),   -- which open copy sent it (you may be live on two devices)
    created_at timestamptz not null default now ()
);
alter table public.project_ops add column if not exists client text not null default '' check (length (client) <= 40);
create index if not exists project_ops_by_project on public.project_ops (project_id, id);
alter table public.project_ops enable row level security;
drop policy if exists "live read" on public.project_ops;
drop policy if exists "live send" on public.project_ops;
create policy "live read" on public.project_ops for select to authenticated using (public.is_member (project_id));
create policy "live send" on public.project_ops for insert to authenticated
    with check (author = auth.uid () and public.is_member (project_id, kind <> 'need_snapshot'));

-- who is in the session: each member pings every few seconds; answers who was seen in the last 20 seconds
create table if not exists public.project_presence (
    project_id uuid not null references public.projects (id) on delete cascade,
    user_id    uuid not null references auth.users (id) on delete cascade,
    seen_at    timestamptz not null default now (),
    primary key (project_id, user_id)
);
alter table public.project_presence enable row level security;
drop policy if exists "presence read" on public.project_presence;
create policy "presence read" on public.project_presence for select to authenticated using (public.is_member (project_id));

drop function if exists public.live_ping (uuid, boolean);
create or replace function public.live_ping (p uuid, leaving boolean default false)
returns table (member uuid, name text, last_seen timestamptz)
language plpgsql security definer set search_path = public as $$
begin
    if not public.is_member (p) then raise exception 'not a member of this song'; end if;
    if leaving then
        delete from public.project_presence pp where pp.project_id = p and pp.user_id = auth.uid ();
    else
        insert into public.project_presence (project_id, user_id, seen_at) values (p, auth.uid (), now ())
        on conflict on constraint project_presence_pkey do update set seen_at = now ();
    end if;
    delete from public.project_ops o where o.project_id = p and o.created_at < now () - interval '1 day';
    return query select pp.user_id, pr.username, pp.seen_at from public.project_presence pp
                 join public.profiles pr on pr.id = pp.user_id
                 where pp.project_id = p and pp.seen_at > now () - interval '20 seconds'
                 order by pr.username;
end $$;
grant execute on function public.live_ping (uuid, boolean) to authenticated;
grant select, insert on public.project_ops to authenticated;
grant usage, select on sequence public.project_ops_id_seq to authenticated;
grant select on public.project_presence to authenticated;

-- ---------------------------------------------------------------- Heat of the Day
-- the songs most listened to over the last 24 hours, counted by the hour: each listener counts once per song per
-- hour (replaying doesn't pump it up), and the ranking moves on at the top of every hour. Rows older than two days
-- are cleared as plays come in, so this stays tiny.
create table if not exists public.song_listens (
    song_id uuid not null references public.songs (id) on delete cascade,
    user_id uuid not null references public.profiles (id) on delete cascade,
    hour    timestamptz not null,
    primary key (song_id, user_id, hour)
);
create index if not exists song_listens_hour_idx on public.song_listens (hour);
alter table public.song_listens enable row level security;   -- no policies: only the functions below touch it
revoke all on public.song_listens from authenticated;

create or replace function public.count_play (song uuid) returns void
language plpgsql security definer set search_path = public as $$
begin
    update public.songs set plays = plays + 1 where id = song and not hidden;
    if auth.uid () is not null and found then
        insert into public.song_listens (song_id, user_id, hour) values (song, auth.uid (), date_trunc ('hour', now ()))
        on conflict do nothing;
        delete from public.song_listens where hour < now () - interval '2 days';
    end if;
end $$;

drop function if exists public.heat_of_the_day (int);
create or replace function public.heat_of_the_day (n int default 5)
returns table (id uuid, owner uuid, username text, display_name text, title text, description text, tags text[],
               audio_path text, duration_s real, bpm real, song_key text, allow_remix boolean, project_path text,
               remix_of uuid, remix_of_title text, remix_of_username text, plays int, created_at timestamptz,
               likes bigint, comments bigint, liked boolean, listens bigint, since timestamptz, until timestamptz)
language sql stable security definer set search_path = public as $$
    with w as (select date_trunc ('hour', now ()) as until),
    heat as (
        select l.song_id, count (*) as listens
          from public.song_listens l, w
         where l.hour >= w.until - interval '24 hours' and l.hour < w.until
         group by l.song_id
    )
    select s.id, s.owner, p.username, p.display_name, s.title, s.description, s.tags, s.audio_path, s.duration_s, s.bpm,
           s.song_key, s.allow_remix, s.project_path, s.remix_of, o.title, op.username, s.plays, s.created_at,
           (select count (*) from public.likes l where l.song_id = s.id),
           (select count (*) from public.comments c where c.song_id = s.id),
           exists (select 1 from public.likes l where l.song_id = s.id and l.user_id = auth.uid ()),
           h.listens, w.until - interval '24 hours', w.until
      from heat h
      join public.songs s on s.id = h.song_id
      join public.profiles p on p.id = s.owner
      left join public.songs o on o.id = s.remix_of
      left join public.profiles op on op.id = o.owner
      cross join w
     where not s.hidden and not public.blocked_between (auth.uid (), s.owner)
     order by h.listens desc, s.plays desc, s.created_at desc
     limit least (greatest (n, 1), 20);
$$;
grant execute on function public.heat_of_the_day (int) to authenticated;
grant execute on function public.count_play (uuid) to authenticated;

-- ---------------------------------------------------------------- short videos
-- Up to 30 seconds and 8 MB each (the app compresses them first), kept for 30 days. A report hides a video at once
-- until the admin looks at it. To stay inside the free plan, uploads pause by themselves when the videos' storage
-- or this month's estimated streaming gets near the limits (the admin can also pause them, or make new members'
-- videos wait for approval).
create table if not exists public.community_settings (
    key   text primary key,
    value jsonb not null
);
insert into public.community_settings (key, value) values
    ('videos_paused', 'false'), ('videos_need_approval', 'false'),
    ('video_storage_limit_mb', '700'), ('video_month_limit_mb', '3500')
on conflict (key) do nothing;
alter table public.community_settings enable row level security;
drop policy if exists "settings read" on public.community_settings;
drop policy if exists "settings admin" on public.community_settings;
create policy "settings read" on public.community_settings for select to authenticated using (true);
create policy "settings admin" on public.community_settings for update to authenticated using (public.am_admin ()) with check (public.am_admin ());
grant select, update on public.community_settings to authenticated;

create table if not exists public.videos (
    id          uuid primary key default gen_random_uuid (),
    owner       uuid not null references public.profiles (id) on delete cascade,
    title       text not null check (length (title) between 1 and 100),
    description text not null default '' check (length (description) <= 500),
    video_path  text not null,                 -- in the "videos" bucket: <owner>/<file>.mp4
    duration_s  real not null check (duration_s > 0 and duration_s <= 31),
    size_bytes  int not null check (size_bytes > 0 and size_bytes <= 8388608),
    song_id     uuid references public.songs (id) on delete set null,   -- the song it's for, if any
    approved    boolean not null default true,
    hidden      boolean not null default false,  -- reported (hidden until the admin decides) or hidden by the admin
    views       int not null default 0,
    created_at  timestamptz not null default now (),
    expires_at  timestamptz not null default now () + interval '30 days'
);
create index if not exists videos_created_idx on public.videos (created_at desc);
alter table public.videos enable row level security;

create table if not exists public.video_views (   -- for the month's streaming estimate: one row per view
    video_id uuid references public.videos (id) on delete cascade,
    bytes    int not null,
    at       timestamptz not null default now ()
);
create index if not exists video_views_at_idx on public.video_views (at);
alter table public.video_views enable row level security;   -- only the functions below touch it
revoke all on public.video_views from authenticated;

alter table public.reports add column if not exists video_id uuid references public.videos (id) on delete cascade;

-- how much the videos use: storage now, and streaming this month (each view counts the video's size once; the app
-- keeps a watched video on the device, so replays aren't counted)
create or replace function public.video_usage ()
returns table (storage_mb real, month_mb real, storage_limit_mb real, month_limit_mb real, paused boolean, uploads_open boolean)
language sql stable security definer set search_path = public as $$
    with s as (select coalesce (sum (size_bytes), 0) / 1048576.0 as st from public.videos),
         m as (select coalesce (sum (bytes), 0) / 1048576.0 as mo from public.video_views where at >= date_trunc ('month', now ())),
         c as (select (select (value #>> '{}')::real from public.community_settings where key = 'video_storage_limit_mb') as sl,
                      (select (value #>> '{}')::real from public.community_settings where key = 'video_month_limit_mb') as ml,
                      (select (value #>> '{}')::boolean from public.community_settings where key = 'videos_paused') as p)
    select s.st::real, m.mo::real, c.sl, c.ml, c.p, (not c.p and s.st < c.sl and m.mo < c.ml) from s, m, c;
$$;

create or replace function public.videos_open () returns boolean
language sql stable security definer set search_path = public as $$
    select uploads_open from public.video_usage ();
$$;

-- new members' videos wait for the admin when that's switched on (members invited by the admin count as known)
create or replace function public.video_defaults () returns trigger
language plpgsql security definer set search_path = public as $$
begin
    new.views := 0; new.hidden := false; new.created_at := now (); new.expires_at := now () + interval '30 days';
    new.approved := not coalesce ((select (value #>> '{}')::boolean from public.community_settings where key = 'videos_need_approval'), false)
                    or public.am_admin ();
    return new;
end $$;
drop trigger if exists video_defaults on public.videos;
create trigger video_defaults before insert on public.videos for each row execute function public.video_defaults ();

-- a report on a video hides it straight away
create or replace function public.report_hides_video () returns trigger
language plpgsql security definer set search_path = public as $$
begin
    if new.video_id is not null then
        perform set_config ('roomtone.reporting', '1', true);
        update public.videos set hidden = true where id = new.video_id;
        perform set_config ('roomtone.reporting', '', true);
    end if;
    return new;
end $$;
drop trigger if exists report_hides_video on public.reports;
create trigger report_hides_video after insert on public.reports for each row execute function public.report_hides_video ();

-- the owner may change the words only; the admin decides about hidden / approved
create or replace function public.guard_videos () returns trigger
language plpgsql security definer set search_path = public as $$
begin
    if auth.uid () is null then return new; end if;                                       -- maintenance, not a member
    if coalesce (current_setting ('roomtone.reporting', true), '') = '1' then return new; end if;   -- a report hiding it
    if not public.am_admin () then
        new.hidden := old.hidden; new.approved := old.approved;
    end if;
    new.owner := old.owner; new.video_path := old.video_path; new.size_bytes := old.size_bytes; new.duration_s := old.duration_s;
    new.views := old.views; new.created_at := old.created_at; new.expires_at := old.expires_at;
    return new;
end $$;
drop trigger if exists guard_videos on public.videos;
create trigger guard_videos before update on public.videos for each row execute function public.guard_videos ();

drop policy if exists "videos read" on public.videos;
drop policy if exists "videos post" on public.videos;
drop policy if exists "videos edit" on public.videos;
drop policy if exists "videos delete" on public.videos;
create policy "videos read" on public.videos for select to authenticated
    using (owner = auth.uid () or public.am_admin ()
           or (approved and not hidden and expires_at > now () and not public.blocked_between (owner, auth.uid ())));
create policy "videos post" on public.videos for insert to authenticated
    with check (owner = auth.uid () and video_path like auth.uid ()::text || '/%' and public.videos_open ());
create policy "videos edit" on public.videos for update to authenticated
    using (owner = auth.uid () or public.am_admin ()) with check (owner = auth.uid () or public.am_admin ());
create policy "videos delete" on public.videos for delete to authenticated using (owner = auth.uid () or public.am_admin ());
grant select, insert, update, delete on public.videos to authenticated;

create or replace function public.count_video_view (video uuid) returns void
language plpgsql security definer set search_path = public as $$
declare sz int;
begin
    update public.videos set views = views + 1 where id = video and approved and not hidden returning size_bytes into sz;
    if sz is not null then insert into public.video_views (video_id, bytes) values (video, sz); end if;
    delete from public.video_views where at < date_trunc ('month', now ()) - interval '1 month';
end $$;

-- expired videos (and their files, which the app removes from storage): the owner's or, for the admin, everyone's
create or replace function public.expired_videos ()
returns table (id uuid, video_path text)
language sql stable security definer set search_path = public as $$
    select v.id, v.video_path from public.videos v
     where v.expires_at <= now () and (v.owner = auth.uid () or public.am_admin ());
$$;

-- the admin's list: reported or waiting videos
create or replace function public.videos_to_review ()
returns table (id uuid, owner uuid, username text, title text, video_path text, hidden boolean, approved boolean,
               reasons text, created_at timestamptz)
language sql stable security definer set search_path = public as $$
    select v.id, v.owner, p.username, v.title, v.video_path, v.hidden, v.approved,
           (select string_agg (r.reason, ' | ') from public.reports r where r.video_id = v.id and not r.resolved), v.created_at
      from public.videos v join public.profiles p on p.id = v.owner
     where public.am_admin () and (v.hidden or not v.approved) and v.expires_at > now ()
     order by v.created_at;
$$;

grant execute on function public.video_usage (), public.videos_open (), public.count_video_view (uuid),
      public.expired_videos (), public.videos_to_review () to authenticated;

insert into storage.buckets (id, name, public, file_size_limit, allowed_mime_types)
values ('videos', 'videos', false, 8388608, array['video/mp4'])
on conflict (id) do update set public = false, file_size_limit = excluded.file_size_limit, allowed_mime_types = excluded.allowed_mime_types;

drop policy if exists "roomtone read videos" on storage.objects;
drop policy if exists "roomtone write own videos" on storage.objects;
drop policy if exists "roomtone delete videos" on storage.objects;
create policy "roomtone read videos" on storage.objects for select to authenticated using (bucket_id = 'videos');
create policy "roomtone write own videos" on storage.objects for insert to authenticated
    with check (bucket_id = 'videos' and (storage.foldername (name))[1] = auth.uid ()::text and public.videos_open ());
create policy "roomtone delete videos" on storage.objects for delete to authenticated
    using (bucket_id = 'videos' and ((storage.foldername (name))[1] = auth.uid ()::text or public.am_admin ()));

-- ---------------------------------------------------------------- the home screen
-- the weekly challenge (the admin sets it: a title, a few words, and the tag entries use)
insert into public.community_settings (key, value) values ('challenge', 'null') on conflict (key) do nothing;

-- songs with a tag, or the ones open for remix (newest first), like the feed
drop function if exists public.browse (text, boolean, int);
create or replace function public.browse (tag text default null, remixable boolean default false, n int default 10)
returns table (id uuid, owner uuid, username text, display_name text, title text, description text, tags text[],
               audio_path text, duration_s real, bpm real, song_key text, allow_remix boolean, project_path text,
               remix_of uuid, remix_of_title text, remix_of_username text, plays int, created_at timestamptz,
               likes bigint, comments bigint, liked boolean)
language sql stable security invoker set search_path = public as $$
    select s.id, s.owner, p.username, p.display_name, s.title, s.description, s.tags, s.audio_path, s.duration_s, s.bpm,
           s.song_key, s.allow_remix, s.project_path, s.remix_of, o.title, op.username, s.plays, s.created_at,
           (select count (*) from public.likes l where l.song_id = s.id),
           (select count (*) from public.comments c where c.song_id = s.id),
           exists (select 1 from public.likes l where l.song_id = s.id and l.user_id = auth.uid ())
      from public.songs s
      join public.profiles p on p.id = s.owner
      left join public.songs o on o.id = s.remix_of
      left join public.profiles op on op.id = o.owner
     where not s.hidden
       and (tag is null or lower (tag) = any (select lower (t) from unnest (s.tags) t))
       and (not remixable or s.allow_remix)
       and not public.blocked_between (auth.uid (), s.owner)
     order by s.created_at desc
     limit least (greatest (n, 1), 50);
$$;

-- the tags people use most (last 60 days): the genre chips
create or replace function public.top_tags (n int default 12)
returns table (tag text, songs bigint)
language sql stable security definer set search_path = public as $$
    select lower (t), count (*) from public.songs s, unnest (s.tags) t
     where not s.hidden and s.created_at > now () - interval '60 days'
     group by lower (t) order by count (*) desc, lower (t) limit least (greatest (n, 1), 30);
$$;

-- people to follow: members who've published lately that you don't follow yet
create or replace function public.suggested_creators (n int default 6)
returns table (id uuid, username text, display_name text, songs bigint, followers bigint)
language sql stable security definer set search_path = public as $$
    select p.id, p.username, p.display_name,
           (select count (*) from public.songs s where s.owner = p.id and not s.hidden),
           (select count (*) from public.follows f where f.followee = p.id)
      from public.profiles p
     where p.id <> auth.uid ()
       and not exists (select 1 from public.follows f where f.follower = auth.uid () and f.followee = p.id)
       and not public.blocked_between (auth.uid (), p.id)
       and exists (select 1 from public.songs s where s.owner = p.id and not s.hidden and s.created_at > now () - interval '90 days')
     order by (select max (s.created_at) from public.songs s where s.owner = p.id) desc
     limit least (greatest (n, 1), 20);
$$;
grant execute on function public.browse (text, boolean, int), public.top_tags (int), public.suggested_creators (int) to authenticated;
