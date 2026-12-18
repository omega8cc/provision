<?php
/**
 * @file
 * Enable of a static copy: its own vhost renders again.
 */

/**
 * Implements drush_hook_provision_enable_validate().
 */
function drush_provision_static_provision_enable_validate() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (!_provision_static_guard()) {
    return FALSE;
  }
  if (d()->type == 'site') {
    d()->site_enabled = TRUE;
  }
}

/**
 * Implements drush_hook_post_provision_enable().
 */
function drush_provision_static_post_provision_enable() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type == 'site') {
    d()->write_alias();
  }
}
