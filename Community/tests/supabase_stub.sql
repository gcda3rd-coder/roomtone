-- the parts of Supabase the schema relies on, for testing it on plain Postgres
do $$ begin
  if not exists (select 1 from pg_roles where rolname = 'anon') then create role anon nologin; end if;
  if not exists (select 1 from pg_roles where rolname = 'authenticated') then create role authenticated nologin; end if;
end $$;
create schema if not exists auth;
create schema if not exists storage;
create schema if not exists realtime;
create table if not exists auth.users (id uuid primary key default gen_random_uuid (), email text, raw_user_meta_data jsonb default '{}');
create or replace function auth.uid () returns uuid language sql stable as $$ select nullif (current_setting ('request.jwt.claim.sub', true), '')::uuid $$;
create table if not exists storage.buckets (id text primary key, name text, public boolean, file_size_limit bigint, allowed_mime_types text[]);
create table if not exists storage.objects (id uuid primary key default gen_random_uuid (), bucket_id text, name text, owner uuid);
create or replace function storage.foldername (name text) returns text[] language sql immutable as $$ select (string_to_array (name, '/'))[1:array_length (string_to_array (name, '/'), 1) - 1] $$;
alter table storage.objects enable row level security;
create table if not exists realtime.messages (id serial primary key, topic text, payload jsonb);
alter table realtime.messages enable row level security;   -- as on Supabase
create or replace function realtime.topic () returns text language sql stable as $$ select current_setting ('realtime.topic', true) $$;
grant usage on schema auth, storage, realtime, public to anon, authenticated;
grant execute on function auth.uid () to anon, authenticated;
grant select, insert, delete on storage.objects to authenticated;
grant select, insert on realtime.messages to authenticated;
grant usage on all sequences in schema realtime to authenticated;
