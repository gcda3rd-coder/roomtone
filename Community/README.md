# Roomtone Community: setting up the server (once, free)

Roomtone's community (publishing songs, the feed, likes, comments, follows, remixes and making songs together)
runs on a free [Supabase](https://supabase.com) project. Only the community's admin (you) does this, once.
Everyone else just signs up in Roomtone with an invite code.

## 1. Make the project

1. Make a free account at supabase.com and click **New project**. Any name (e.g. `roomtone`), a strong database
   password (keep it in your password manager; Roomtone never needs it), the region nearest you, the **Free** plan.
2. When it's ready: **SQL Editor > New query**, paste all of `supabase/schema.sql`, click **Run**. It should say
   "Success". (Running it again later, after an update, is safe.)
3. **Authentication > Sign In / Providers > Email**: keep Email on. "Confirm email" is your choice: on means new
   members click a link in an email before they can sign in (safer); off lets them in straight away.

## 2. Connect Roomtone

**Project Settings > API** (or **Connect**) shows two things:

- **Project URL** (`https://xxxx.supabase.co`)
- **anon public** key (a long text). This key is meant to be public: everything is protected by the rules in
  `schema.sql`. **Never** use the `service_role` key anywhere in Roomtone.

Put them in either place:

- **Just your copy:** Roomtone > Community > Server settings.
- **Built into every download (easiest for friends):** GitHub > the roomtone repository > Settings > Secrets and
  variables > Actions > **Variables** tab > add `ROOMTONE_COMMUNITY_URL` and `ROOMTONE_COMMUNITY_KEY`. Builds made
  after that come with your server already set.

## 3. Be the first member

The first account made becomes the **admin** and needs no invite code: open Roomtone > Community > "New here?
Create an account". After that, every new member needs an invite code (Community > Invites makes them; each
member can have 10 unused at a time).

## 4. Keep it awake

Free projects pause after a week with no activity. The GitHub workflow `community-keepalive.yml` visits the
server every 3 days so that doesn't happen; it uses the two variables from step 2.

## What the free plan holds

About 1 GB of files: published songs are compressed (about 1 MB a minute), songs shared for making together or
remixing carry their tracks (recordings as lossless FLAC, about half their WAV size). 50 MB per file at most.
5 GB of downloads a month. Settings > Usage in Supabase shows how much is used.

## Moderation

Members can report songs and block people. As admin you see reports in Community > Profile, and can hide a song
or dismiss the report. Hidden songs disappear for everyone but their owner.

## Testing (developers)

`tests/test_schema.py` checks every rule on a local Postgres; `tests/local_server.py` runs a local stand-in for
Supabase (the real PostgREST plus small sign-in and storage services) for `roomtone_community_check`.
