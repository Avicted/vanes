# Release pipeline and the local runner

`.github/workflows/release.yml` builds `vanes-windows.zip` (vanes.exe + Hollowdeep + README) with mingw-w64.
It runs when a `v*` tag is pushed or by hand (Actions -> release -> Run workflow).
A first job picks the runner: the self-hosted one on the maintainer's PC (label `vanes-local`) when it is
online, else a GitHub-hosted `ubuntu-latest`. There is deliberately no `pull_request` trigger.

Locally: `make dist-windows` (needs `mingw-w64`, `cc65`, `zip`, `xxd`; `wine build/win/vanes.exe` to try it).

## Release

    make new-version VERSION=v0.1.0   # runs the tests, tags and pushes

Send friends the Releases page link; they download `vanes-windows.zip`, extract it and run `vanes.exe`.
Downloads work without a GitHub login only while the repo is public.

## One-time setup on the PC

1. Settings -> Actions -> Runners -> New self-hosted runner (Linux x64); follow its download steps in `~/actions-runner`.
2. Configure with the label the workflow looks for:
   `./config.sh --url https://github.com/Avicted/vanes --labels vanes-local --token <token from that page>`
3. Install as a service: `sudo ./svc.sh install $USER && sudo ./svc.sh start`.
   The service needs `ca65`/`ld65` on its PATH (`~/toolchains/cc65-src/bin` is not on a service's PATH by default):
   put `PATH=...` in `~/actions-runner/.env`.
4. Create a fine-grained personal access token for this repo with *Administration: read* and save it as the
   repo secret `RUNNER_STATUS_TOKEN`. (`GITHUB_TOKEN` cannot list runners.) Without it the workflow
   always uses the GitHub-hosted runner.
5. Settings -> Actions -> General -> "Require approval for all external contributors".
