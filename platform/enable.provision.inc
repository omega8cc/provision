<?php

/**
 * Provision enable command
 *
 * Enable a site that has been disabled
 */
function drush_provision_drupal_provision_enable_validate() {
  if (provision_platform_is_backdrop(d())) {
    return;
  }
  if (provision_platform_is_foreign_cms(d())) {
    return;
  }
  if (d()->type == 'site') {
    d()->site_enabled = true;
    if (drush_drupal_major_version() >= 8) {
      // Lock Site-Local Drush if Unlocked
      provision_check_codebase_status();
      if (provision_drush_local_lock_needed()) {
        drush_log(dt('ENABLE/LOCAL/DRUSH/LOCK with provision_lock_drush_local_vnd'), 'info');
        provision_lock_drush_local_vnd();
      }
    }
    drush_bootstrap(DRUSH_BOOTSTRAP_DRUPAL_SITE);
  }
}

function drush_provision_drupal_post_provision_enable() {
  if (provision_platform_is_backdrop(d())) {
    return;
  }
  if (provision_platform_is_foreign_cms(d())) {
    return;
  }
  if (d()->type == 'site') {
    d()->write_alias();
    // Drupal 6's settings file carries no CA.
    if (drush_drupal_major_version() >= 7 && function_exists('provision_db_tls_settings_follow')) {
      provision_db_tls_settings_follow('_provision_drupal_create_settings_file');
    }
    // Not refused: Enable is how the owner of a disabled site gets to its
    // Migrate, and a Migrate is what such a site needs.
    $old_core = _provision_drupal_core_too_old_for_db();
    if ($old_core !== '') {
      drush_log(dt("Drupal @core does not work with this server's database, so this site shows an error page for now. Run Migrate next, to a current platform of the same Drupal version.", array('@core' => $old_core)), 'warning');
    }
  }
}
