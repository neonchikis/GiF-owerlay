-- Preserve the app's 0.01 scale precision for shared presets.
ALTER TABLE gif_overlay_presets
  MODIFY bar_scale DECIMAL(4,2) NOT NULL DEFAULT 1.00,
  MODIFY gif_scale DECIMAL(4,2) NOT NULL DEFAULT 1.00;
