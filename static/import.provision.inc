<?php
/**
 * @file
 * Import of a static copy into the panel: the copy's own task registers it,
 * and an import reads it the same way.
 */

/**
 * Implements drush_hook_COMMAND_validate().
 */
function drush_provision_static_provision_import_validate() {
  if (!_provision_static_guard()) {
    return FALSE;
  }
}

/**
 * Implements drush_hook_provision_import().
 */
function drush_provision_static_provision_import() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type === 'site') {
    if (!is_dir(d()->site_path . '/record') || !is_dir(d()->site_path . '/html')) {
      return drush_set_error('PROVISION_STATIC_SITE_MISSING', dt('No static copy at @path.', array('@path' => d()->site_path)));
    }
    drush_set_option('installed', TRUE, 'site');
  }
}

/**
 * Implements drush_hook_post_provision_import().
 */
function drush_provision_static_post_provision_import() {
  if (!provision_platform_is_static(d())) {
    return;
  }
  if (d()->type === 'site') {
    d()->profile = drush_set_option('profile', 'static');
    d()->language = drush_set_option('language', drush_get_option('language', 'en', 'site'));
    d()->write_alias();
    provision_save_site_data();
    drush_set_option('provision_save_config', FALSE);
    provision_backend_invoke(d()->name, 'provision-verify');
    provision_reload_config('site');
  }
}
