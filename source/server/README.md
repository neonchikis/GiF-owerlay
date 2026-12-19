# GIF preset API deployment

Live endpoint: `https://one-bit.bond/api/overlay_presets.php`

## API

- `GET ?action=list[&q=...]`: public preset metadata (up to 100 results).
- `GET ?action=download&id=N`: streams a public GIF and increments its download count.
- `POST ?action=publish`: multipart form fields `name`, `description`, `bar_color`, `border_color`, `bar_scale`, `gif_scale`, and `gif`; requires `Authorization: Bearer <API token>`.
- Publishing requires the narrowly scoped `presets.write` API permission. Public browsing and downloads do not require a token.
- Upload validation checks the GIF signature and image metadata; the file is limited to 8 MiB and a frame to 2048 × 2048 pixels (maximum 4,194,304 pixels).

## Deployment dependencies

The endpoint is an integration module for the existing One-BiT PHP service, not a standalone server. It uses `api/v1/_core.php` for the configured database connection and API-token authentication, and expects the service's existing `users` and `api_tokens` tables.

1. Apply `migration.sql` to a new service database (`ht_c_ru` on the current host). If upgrading an existing 1.0.x database, apply `upgrade_1.1.0.sql` to retain two decimal places in shared scale presets.
2. Install `overlay_presets.php` as `api/overlay_presets.php` beside the existing `api/v1/` directory.
3. If reproducing the integration on an unmodified One-BiT checkout, apply `patches/presets-write-scope.patch` from the site root. It adds `presets.write` to token creation, the token-creation UI, and the API-scope FAQ. The production host already has these changes.
4. Ensure the PHP/web-server account can write to `/srv/htc/shared/gif_overlay_presets` (outside the web root). The API creates/uses this directory on the current host.
5. Serve the endpoint over HTTPS; the desktop application connects to `one-bit.bond`.

The patch contains only the One-BiT integration changes required to issue the publishing scope. Do not overwrite the host's shared API core or database configuration with this package.
