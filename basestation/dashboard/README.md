# SilverGuard caregiver dashboard: putting it online

The dashboard works straight away with **sample data**. With `FIRESTORE_PROJECT` set it reads the live Firestore data that the ingest service (`streaming/server/`) writes.

**Live link:** https://silverguard-dashboard-ukbjbszfja-as.a.run.app (password: `gcloud secrets versions access latest --secret=silverguard-dashboard-password`)

```
WATCH ── events over HTTPS ──► ingest (Cloud Run) ──► Firestore ◄── dashboard (Cloud Run)
```

## 0. Run it locally
```
.venv\Scripts\streamlit run basestation/dashboard/app.py
```
Open http://localhost:8501. The sidebar (») has demo switches for the "base station offline" and "watch disconnected" states.

To see live data locally, log in once with `gcloud auth application-default login`, then start it with `$env:FIRESTORE_PROJECT="silverguard-3cde2"` set (or put `FIRESTORE_PROJECT = "silverguard-3cde2"` in `.streamlit/secrets.toml`).

## 1. Put it online: Google Cloud Run
From `basestation/dashboard`, in PowerShell:
```
.\deploy.ps1 -Project silverguard-3cde2
```
It makes a password the first time (printed once, kept in Secret Manager), gives the service Firestore access, uploads only the dashboard files and prints the link. Run it again after any change to redeploy. `-NewPassword` replaces the password.

## 2. Alerts: Telegram bot (free)
Follow the steps at the top of `basestation/alerts/telegram.py`. In short: create a bot with @BotFather, put the token in `.env`, message the bot, run `--find-chat-id`, put the id in `.env`, then run `--test`.

## 3. Old option: Streamlit Community Cloud (not used now)
1. Push the project to a **private** GitHub repo. `.gitignore` already keeps out `.env`, `secrets.toml`, recordings and the big datasets. Check `git status` before the first commit anyway.
2. Go to share.streamlit.io → **Create app** → choose the repo, branch `main`, main file `basestation/dashboard/app.py`.
3. **Advanced settings → Secrets**: paste your `secrets.toml` contents, including a `dashboard_password`.
4. After deploying, make the app **private** (only invited viewers) and paste its link into `config.yaml` → `dashboard.url`, so Telegram alerts link to it.

Free-tier notes: the app **sleeps after ~12 h with no visitors** (the first visit then takes ~30 s), so open it before a demo. Alerts don't depend on it, because they go straight from the laptop to Telegram.

## Where each secret lives
| Secret | Laptop `.env` | Dashboard secrets |
|---|---|---|
| Claude API key | yes | **never** |
| Supabase URL + secret key | yes | yes |
| Telegram token + chat id | yes | no |
| Dashboard password, elder's phone | no | yes |

## Privacy
Only text goes online (events, transcripts, status). Audio never leaves the laptop. Use placeholder names in demos. Row-level security is on, so the public key can't read anything.
