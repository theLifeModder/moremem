# MoreMem — 0.1.0-devonly
Experimental x86_64 UEFI GRUB module to inspect conventional firmware RAM and expand the GRUB heap. Not a guaranteed fix for Linux initrd allocation failures. Requires a matching GRUB ABI (build target 2.14).

## Commands in recovered implementation
- `avail`: show total firmware conventional memory in bytes.
- `lspockets [--chunksize 4|8|16]`: list contiguous pockets largest first, with IDs and inclusive physical addresses.
- `pockets`: refresh the registry silently.
- `allocpocket ID`: revalidate and claim a selected pocket, adding it to GRUB heap.
- `allocavail`: attempt to claim all listed conventional memory. May starve firmware or loaders; avoid on hardware until VM-tested.

## Workflow
Run `insmod moremem`, then `avail`, then `lspockets`. Prefer a small selected pocket using `allocpocket ID`; run `avail` again. Reboot to reset volatile state. No disk writes are intended. Do not unload after heap expansion.

## Design gaps
The earlier design specified a 256 MiB reserve, `--all`, arbitrary positive chunk sizes, largest-pocket reporting and stable non-reused IDs. The recovered source does not yet implement those features. IDs are regenerated on refresh. Do not use old IDs after refreshing. This archive preserves the recovered source, not a validated binary.

## GitHub Actions
Upload all files including hidden `.github`. Run Initial developer release manually from Actions. Continuous tests runs on pushes, pull requests and daily at 12:17 UTC. Increment version and release manually bumps the patch version, commits it and publishes a prerelease. Run release workflows from the default branch; branch protection may block the version commit. GitHub token requires contents write. Existing release tags are not overwritten.

Enable Actions email notifications in GitHub settings; for explicit success/failure email configure repository Actions secrets SMTP_HOST, SMTP_USER, SMTP_PASSWORD, REPORT_TO (SSL port 465). Logs are attached to the email and available in Actions artifacts and summaries. GitHub native notifications depend on account settings and event eligibility.

## Tests and limitations
Source checks and a real GRUB build are required by CI. These are preliminary checks, not runtime coverage. UEFI VM allocation tests and physical PC tests remain outstanding. The build has not been verified here because network access to GNU sources is unavailable. Do not load the module into an incompatible GRUB build. GNU GRUB source is fetched by the build script; MoreMem source is GPL-3.0-or-later.
