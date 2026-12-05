# deploy.ps1: puts the caregiver dashboard (app.py) on Google Cloud Run. Windows PowerShell.
#
# WHAT THIS FILE DOES
#   1. stores a dashboard password in Secret Manager (made once; -NewPassword makes a fresh one)
#   2. lets Cloud Run read that secret and read/write Firestore
#   3. copies ONLY the dashboard files to a temp folder (not the whole repo with its datasets),
#      builds the container from the Dockerfile there and deploys it
#   At the end it prints the dashboard's link.
#
# The ingest service (streaming/server/deploy.ps1) must have run once first: it turns on the
# Google services and creates the Firestore database this dashboard reads.
#
# Usage (from basestation/dashboard):
#   .\deploy.ps1 -Project silverguard-3cde2
#   .\deploy.ps1 -Project silverguard-3cde2 -NewPassword   # old password stops working
param(
    [Parameter(Mandatory = $true)][string]$Project,
    [string]$Region = "asia-southeast1",
    [string]$Service = "silverguard-dashboard",
    [switch]$NewPassword
)
# gcloud prints progress on the ERROR stream; judge each call by its exit code (Step) instead.
$ErrorActionPreference = "Continue"
Set-Location $PSScriptRoot

# Use gcloud.cmd, not the gcloud.ps1 wrapper (the wrapper turns progress messages into errors).
$G = (Get-Command gcloud.cmd -ErrorAction SilentlyContinue).Source
if (-not $G) { $G = "$env:LOCALAPPDATA\Google\Cloud SDK\google-cloud-sdk\bin\gcloud.cmd" }
if (-not (Test-Path $G)) {
    Write-Host "gcloud not found. Install the Google Cloud CLI, then reopen VS Code." -ForegroundColor Red
    exit 1
}

function Step([string]$what) {
    if ($LASTEXITCODE -ne 0) {
        Write-Host "FAILED: $what (gcloud exit code $LASTEXITCODE). Read the message above." -ForegroundColor Red
        exit 1
    }
}

& $G config set project $Project; Step "set project"

Write-Host "== 1. Dashboard password in Secret Manager"
$secret = "silverguard-dashboard-password"
$found = & $G secrets list --filter="name~/$secret`$" --format="value(name)"; Step "list secrets"
$exists = [bool]$found
if (-not $exists -or $NewPassword) {
    $bytes = New-Object byte[] 12
    [System.Security.Cryptography.RandomNumberGenerator]::Create().GetBytes($bytes)
    $pw = [Convert]::ToBase64String($bytes).Replace("+", "-").Replace("/", "_").TrimEnd("=")
    $tmp = New-TemporaryFile
    Set-Content -Path $tmp -Value $pw -NoNewline -Encoding ascii
    if ($exists) { & $G secrets versions add $secret --data-file=$tmp }
    else         { & $G secrets create  $secret --data-file=$tmp }
    $code = $LASTEXITCODE
    Remove-Item $tmp
    $global:LASTEXITCODE = $code; Step "store dashboard password"
    Write-Host "   NEW DASHBOARD PASSWORD: $pw" -ForegroundColor Yellow
    Write-Host "   Read it again later with: gcloud secrets versions access latest --secret=$secret"
} else { Write-Host "   already exists, kept (use -NewPassword to replace)" }

Write-Host "== 2. Let Cloud Run read the secret and use Firestore"
$num = & $G projects describe $Project --format="value(projectNumber)"; Step "read project number"
$sa = "serviceAccount:$num-compute@developer.gserviceaccount.com"
& $G secrets add-iam-policy-binding $secret --member=$sa --role="roles/secretmanager.secretAccessor" `
    --condition=None | Out-Null;                                     Step "give Cloud Run the secret"
& $G projects add-iam-policy-binding $Project --member=$sa --role="roles/datastore.user" `
    --condition=None | Out-Null;                                     Step "give Cloud Run Firestore access"

Write-Host "== 3. Copy the dashboard files to a build folder"
$root = (Resolve-Path "$PSScriptRoot\..\..").Path
$build = Join-Path ([System.IO.Path]::GetTempPath()) "silverguard-dashboard-build"
if (Test-Path $build) { Remove-Item -Recurse -Force $build }
New-Item -ItemType Directory -Force "$build\basestation\dashboard" | Out-Null
Copy-Item "$root\basestation\__init__.py", "$root\basestation\config.yaml" "$build\basestation\"
Get-ChildItem "$root\basestation\dashboard" -File |
    Where-Object { $_.Extension -in ".py", ".css", ".txt" } |
    Copy-Item -Destination "$build\basestation\dashboard\"
Copy-Item "$PSScriptRoot\Dockerfile" "$build\Dockerfile"

Write-Host "== 4. Build + deploy (a few minutes the first time)"
# session affinity: Streamlit keeps each browser's state on one instance.
# max 1 instance keeps it inside the free tier.
& $G run deploy $Service --source $build --region $Region --allow-unauthenticated `
    --session-affinity --max-instances 1 --memory 1Gi `
    --set-env-vars "FIRESTORE_PROJECT=$Project" `
    --set-secrets "DASHBOARD_PASSWORD=${secret}:latest" --quiet; Step "deploy to Cloud Run"
Remove-Item -Recurse -Force $build

$url = & $G run services describe $Service --region $Region --format="value(status.url)"
Write-Host ""
Write-Host "Done. Dashboard: $url" -ForegroundColor Green
Write-Host "Put this link in basestation/config.yaml -> dashboard.url (Telegram alerts link to it)."
